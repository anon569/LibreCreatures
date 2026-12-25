// The kits' toolbar buttons (populate_embedded_kit_menu_and_toolbar): their
// order and commands, and which picture each one shows.  A kit's own bitmap
// comes first, then the shared bitmap's picture with its program's icon for
// an enlarged toolbar, and without such an icon that picture alone.

#include "application/embedded_kits.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace app = creatures1::application;

namespace {

class Kits final : public app::EmbeddedKitMenuApi {
public:
    struct Button {
        std::uint32_t command;
        int image;
    };
    std::map<std::size_t, std::string> registry;
    std::map<std::string, int> bitmaps;
    std::map<std::string, int> icons;
    std::vector<std::string> asked_for_icon;
    std::vector<Button> buttons;

    bool tools_menu_exists() const override { return true; }
    bool read_tool_registry_value(std::size_t slot,
                                  std::string& value) const override {
        const auto found = registry.find(slot);
        if (found == registry.end()) {
            return false;
        }
        value = found->second;
        return true;
    }
    void publish_tool_definition(std::size_t,
                                 const app::EmbeddedKitToolDefinition&,
                                 std::uint8_t) override {}
    int add_toolbar_bitmap(std::string_view prog_id) override {
        const auto found = bitmaps.find(std::string(prog_id));
        return found == bitmaps.end() ? -1 : found->second;
    }
    int add_program_icon(std::string_view prog_id, int image_index) override {
        asked_for_icon.push_back(std::string(prog_id) + " " +
                                 std::to_string(image_index));
        const auto found = icons.find(std::string(prog_id));
        return found == icons.end() ? image_index : found->second;
    }
    void set_toolbar_button(std::size_t position, std::uint32_t command_id,
                            int image_index) override {
        assert(position == buttons.size());
        buttons.push_back({command_id, image_index});
    }
    void append_tool_menu_item(std::uint32_t, std::string_view) override {}
    void invalidate_toolbar_and_menu() override {}
};

} // namespace

int main() {
    Kits kits;
    kits.registry = {
        {0, "Hatchery.OLE|The Hatchery|Hatch a new norn|0"},
        {1, "BiochemKit.OLE|Biochemistry Kit|Chemicals|1"},
        {2, "Owner.OLE|Owner's kit|Norn details|2"},
        {9, "Funeral.OLE|Funeral Kit|Memorial|9"},
    };
    kits.bitmaps = {{"BiochemKit.OLE", 32}};
    kits.icons = {{"Owner.OLE", 33}};
    app::populate_embedded_kit_menu_and_toolbar(kits);

    // The 1996 order, whatever the slot.  A picture of the shared bitmap is
    // the sixth after the kit's type code.
    const std::vector<std::pair<std::uint32_t, int>> expected = {
        {0x8086, 6}, {0x8088, 33}, {0x8087, 32}, {0x808f, 15}};
    assert(kits.buttons.size() == expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        assert(kits.buttons[i].command == expected[i].first);
        assert(kits.buttons[i].image == expected[i].second);
    }
    // A kit with a bitmap of its own keeps to that.
    assert((kits.asked_for_icon ==
            std::vector<std::string>{"Hatchery.OLE 6", "Owner.OLE 8",
                                     "Funeral.OLE 15"}));

    std::puts("ok");
    return 0;
}
