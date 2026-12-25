#include "embedded_kits.hpp"
#include "../common/compat.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <string>
#include <string_view>
#include <vector>

#include "../common/lab_trace.hpp"

namespace creatures1::application {

namespace {

constexpr std::size_t kFuneralKitIndex = 9;

using creatures1::common::LabTrace;
using creatures1::common::lab_trace;

const char* control_state_name(std::uint8_t state_code) {
    switch (state_code) {
    case 6: return "selected";
    case 7: return "name";
    case 8: return "close";
    case 9: return "pause";
    default: return "?";
    }
}

} // namespace

void notify_funeral_kit_of_creature_death(EmbeddedKitGateway& gateway,
                                          GenomeFilenameId genome_filename) {
    if (!gateway.embedded_kit_is_connected(kFuneralKitIndex)) {
        gateway.execute_embedded_kit_tool(kFuneralKitIndex);
    }

    if (gateway.embedded_kit_is_connected(kFuneralKitIndex)) {
        gateway.send_kit_message(
            kFuneralKitIndex,
            {embedded_kit_message_header(EmbeddedKitMessageKind::data,
                                         kEmbeddedKitDataCode),
             genome_filename});
    }
}

bool send_your_id_is_message(EmbeddedKitMessageApi& api,
                             std::size_t tool_index) {
    // The slot number travels in the header's aux field, not the payload: the
    // recovered senders both build (tool_index << 16) | 0x0301 and pass zero.
    return api.send_kit_message(
        tool_index,
        {embedded_kit_message_header(
             EmbeddedKitMessageKind::data, kEmbeddedKitIdentityCode,
             static_cast<std::uint16_t>(tool_index)),
         0});
}

namespace {

bool decode_tool_definition(std::string_view encoded,
                            EmbeddedKitToolDefinition& definition) {
    std::array<std::string_view, 4> fields{};
    std::size_t field_count = 0;
    std::size_t field_start = 0;
    for (std::size_t index = 0; index <= encoded.size(); ++index) {
        if (index != encoded.size() && encoded[index] != '|') {
            continue;
        }
        if (field_count == fields.size()) {
            return false;
        }
        fields[field_count++] = encoded.substr(field_start, index - field_start);
        field_start = index + 1;
    }
    if (field_count != fields.size() || fields[0].size() >= 0x20 ||
        fields[1].size() >= 0x20 || fields[2].size() >= 100 ||
        fields[3].empty()) {
        return false;
    }

    definition.prog_id = fields[0];
    definition.display_name = fields[1];
    definition.launch_command = fields[2];
    definition.adjusted_type_code =
        static_cast<std::uint8_t>(fields[3].front() + 6);
    return true;
}

} // namespace

namespace {

// LibreCreatures deviation: the kits are shown in the order of the 1996
// game's kits, with the Community Edition's Biochemistry Kit after the
// Observation Kit, not in slot order (which put it second).  Only the
// position on the toolbar and in the Tools menu changes; each kit keeps
// its slot, command and registration, which the game and the kits rely on
// (YOUR_ID_IS, the Funeral Kit's slot 9, the event bar's slot 2).  Kits not
// named here follow, in slot order.
constexpr std::array<std::string_view, 10> kKitDisplayOrder = {
    "Hatchery.OLE", "Owner.OLE",     "Health.OLE",         "Science.OLE",
    "Sex.OLE",      "Overview.OLE",  "BiochemKit.OLE",     "ObjectInjector.OLE",
    "Score.OLE",    "Funeral.OLE"};

// The command of the kit in slot 0; the other slots' follow.
constexpr std::uint32_t kFirstToolCommand = 0x8086;

std::size_t display_rank(std::string_view prog_id) {
    for (std::size_t rank = 0; rank < kKitDisplayOrder.size(); ++rank) {
        if (prog_id.size() == kKitDisplayOrder[rank].size() &&
            std::equal(prog_id.begin(), prog_id.end(), kKitDisplayOrder[rank].begin(),
                       [](char a, char b) {
                           return std::tolower(static_cast<unsigned char>(a)) ==
                                  std::tolower(static_cast<unsigned char>(b));
                       })) {
            return rank;
        }
    }
    return kKitDisplayOrder.size();
}

} // namespace

void populate_embedded_kit_menu_and_toolbar(EmbeddedKitMenuApi& api) {
    if (!api.tools_menu_exists()) {
        return;
    }

    struct Loaded {
        std::size_t tool_index;
        EmbeddedKitToolDefinition definition;
    };
    std::vector<Loaded> loaded;
    for (std::size_t tool_index = 0;
         tool_index < kEmbeddedKitSlotCount;
         ++tool_index) {
        std::string encoded_definition;
        if (!api.read_tool_registry_value(tool_index, encoded_definition)) {
            continue;
        }

        EmbeddedKitToolDefinition definition;
        if (!decode_tool_definition(encoded_definition, definition)) {
            continue;
        }

        api.publish_tool_definition(tool_index, definition,
                                    definition.adjusted_type_code);
        loaded.push_back({tool_index, definition});
    }
    std::stable_sort(loaded.begin(), loaded.end(),
                     [](const Loaded& a, const Loaded& b) {
                         return display_rank(a.definition.prog_id) <
                                display_rank(b.definition.prog_id);
                     });

    std::size_t position = 0;
    for (const Loaded& kit : loaded) {
        int image_index = api.add_toolbar_bitmap(kit.definition.prog_id);
        if (image_index < 0) {
            image_index = api.add_program_icon(
                kit.definition.prog_id,
                static_cast<int>(kit.definition.adjusted_type_code) - 0x30);
        }
        const std::uint32_t command_id =
            kFirstToolCommand + static_cast<std::uint32_t>(kit.tool_index);
        api.set_toolbar_button(position++, command_id, image_index);
        api.append_tool_menu_item(command_id, kit.definition.display_name);
    }
    api.invalidate_toolbar_and_menu();
}

bool register_embedded_kit_tool(
    EmbeddedKitRegistrationApi& api,
    const EmbeddedKitToolRegistration& registration) {
    // Native RegQueryValueExA failure falls through with an empty tool count;
    // the first registration therefore uses slot zero rather than aborting.
    std::size_t tool_count = 0;
    api.read_tool_count(tool_count);

    // Both rejection paths still publish the requested name as available in
    // the native branch.  The registry/COM adapter owns the exact record
    // lookup and availability storage.
    if (tool_count >= kEmbeddedKitSlotCount ||
        api.tool_name_exists(registration.registry_name)) {
        api.set_tool_available(registration.registry_name, true);
        return false;
    }

    api.write_tool_record(tool_count, registration);
    api.write_tool_count(tool_count + 1);
    if (LC_FIX(119)) {
        // LibreCreatures deviation (original-bugs.md row 119): the Tools menu
        // lists the kits already, and the rebuild only adds to it.
        for (std::uint32_t slot = 0; slot < kEmbeddedKitSlotCount; ++slot) {
            api.remove_tool_menu_item(kFirstToolCommand + slot);
        }
    }
    api.rebuild_tool_menu_and_toolbar();
    api.set_tool_available(registration.registry_name, true);
    return true;
}

bool execute_embedded_kit_tool(EmbeddedKitExecutionApi& api,
                               std::size_t tool_index) {
    const bool launched = api.running_under_wine()
                              ? api.launch_via_wine_proxy(tool_index)
                              : api.launch_via_native_com(tool_index);
    lab_trace(LabTrace::kits, "launch slot=%u -> %s",
              static_cast<unsigned>(tool_index), launched ? "ok" : "failed");
    if (launched) {
        // Fix from Creatures 1 Community Edition 10.4 by lisdude
        // (https://lisdude.com/Creatures/Community/C1/), ported here: "Kits
        // now properly appear above the game window instead of behind it in
        // modern versions of Windows."  10.4's ExecuteEmbeddedKitTool
        // (@00444af0) ends by raising the kit's window (@004449b0); 10.3
        // (@004444e0) left it to Windows, which often opens it behind the game.
        if (LC_FIX(75)) {  // original-bugs.md row 75
            api.bring_kit_window_to_front(tool_index);
        }
    }
    return launched;
}

void broadcast_embedded_control_state(EmbeddedKitControlApi& api,
                                      std::uint8_t state_code) {
    if (creatures1::common::lab_trace_enabled(LabTrace::kits)) {
        std::string listeners;
        for (std::size_t tool_index = 0; tool_index < kEmbeddedKitSlotCount;
             ++tool_index) {
            if (api.has_dispatch(tool_index)) {
                listeners += (listeners.empty() ? "" : ",") +
                             std::to_string(tool_index);
            }
        }
        lab_trace(LabTrace::kits, "broadcast state=%u (%s) slots=[%s]",
                  static_cast<unsigned>(state_code),
                  control_state_name(state_code), listeners.c_str());
    }
    for (std::size_t tool_index = 0;
         tool_index < kEmbeddedKitSlotCount;
         ++tool_index) {
        if (api.has_dispatch(tool_index)) {
            api.send_kit_message(
                tool_index,
                {embedded_kit_message_header(
                     EmbeddedKitMessageKind::control_state, state_code),
                 0});
        }
    }
}

bool shutdown_embedded_kit_tool(EmbeddedKitShutdownApi& api,
                                std::size_t tool_index,
                                int& active_tool_count) {
    lab_trace(LabTrace::kits, "shutdown slot=%u connected=%d",
              static_cast<unsigned>(tool_index),
              api.has_dispatch(tool_index) ? 1 : 0);
    if (api.has_dispatch(tool_index)) {
        api.release_dispatch(tool_index);
        --active_tool_count;
        if (api.diagnostics_enabled()) {
            api.log_dispatch_release(tool_index, active_tool_count);
        }
    }

    const EmbeddedKitProcessHandle process =
        api.take_process_handle(tool_index);
    if (process != 0) {
        std::uint32_t exit_code = 0;
        if (api.query_process_exit_code(process, exit_code) &&
            exit_code == 0x103u) { // Win32 STILL_ACTIVE.
            if (api.diagnostics_enabled()) {
                api.log_process_termination(tool_index);
            }
            api.terminate_process(process);
        }
        api.close_process_handle(process);
    }

    api.invalidate_toolbar();
    return true;
}

void set_embedded_kit_tool_availability_by_name(
    EmbeddedKitAvailabilityRecord* records,
    std::size_t record_count,
    std::string_view tool_name,
    bool is_available) {
    for (std::size_t index = 0; index < record_count; ++index) {
        if (records[index].registry_tool_name == tool_name) {
            records[index].is_available = is_available;
            return;
        }
    }
}

} // namespace creatures1::application
