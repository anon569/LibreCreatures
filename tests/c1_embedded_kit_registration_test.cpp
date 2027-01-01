// A kit that registers itself while the game runs (register_embedded_kit_tool,
// CAOS `tool`): the record it gets, and the kits' items of the Tools menu.
// PopulateEmbeddedKitMenuAndToolbarFromRegistry @004440e0, which the game
// calls again, only adds items, so the original then lists every kit twice;
// the native build (-DLC_NATIVE_MODE) checks that.

#include "application/embedded_kits.hpp"
#include "common/compat.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace app = creatures1::application;

namespace {

using Items = std::vector<std::uint32_t>;

class Kits final : public app::EmbeddedKitRegistrationApi {
public:
    std::vector<std::string> records;
    std::size_t count = 0;
    std::string available;
    // The menu starts with Creature's View and a separator.
    Items menu = {0x8003, 0};

    bool read_tool_count(std::size_t& value) const override {
        value = count;
        return true;
    }
    bool tool_name_exists(std::string_view name) const override {
        return std::find(records.begin(), records.end(), name) !=
               records.end();
    }
    void write_tool_record(
        std::size_t slot,
        const app::EmbeddedKitToolRegistration& registration) override {
        assert(slot == records.size());
        records.emplace_back(registration.registry_name);
    }
    void write_tool_count(std::size_t value) override { count = value; }
    void remove_tool_menu_item(std::uint32_t command_id) override {
        const auto found = std::find(menu.begin(), menu.end(), command_id);
        if (found != menu.end()) {
            menu.erase(found);
        }
    }
    void rebuild_tool_menu_and_toolbar() override {
        assert(count == records.size());
        for (std::uint32_t slot = 0; slot < count; ++slot) {
            menu.push_back(0x8086 + slot);
        }
    }
    void set_tool_available(std::string_view name, bool is_available) override {
        assert(is_available);
        available = name;
    }
};

bool add(Kits& kits, const std::string& name) {
    app::EmbeddedKitToolRegistration registration;
    registration.registry_name = name;
    registration.display_name = "Added Kit";
    registration.launch_command = "One more kit";
    registration.raw_type_code = 1;
    return app::register_embedded_kit_tool(kits, registration);
}

} // namespace

int main() {
    Kits kits;
    kits.records = {"Hatchery.OLE", "Owner.OLE"};
    kits.count = 2;
    kits.rebuild_tool_menu_and_toolbar();  // as at the game's start
    assert((kits.menu == Items{0x8003, 0, 0x8086, 0x8087}));

    assert(add(kits, "Added.OLE"));
    assert(kits.available == "Added.OLE");
    const Items expected =
        LC_FIX(119) ? Items{0x8003, 0, 0x8086, 0x8087, 0x8088}
                    : Items{0x8003, 0, 0x8086, 0x8087, 0x8086, 0x8087, 0x8088};
    assert(kits.menu == expected);

    // A kit that is registered already changes nothing.
    assert(!add(kits, "Owner.OLE"));
    assert(kits.available == "Owner.OLE");
    assert(kits.count == 3 && kits.menu == expected);

    // All twenty slots, and one kit too many.
    for (int number = 4; number <= 20; ++number) {
        assert(add(kits, "Kit" + std::to_string(number) + ".OLE"));
    }
    const Items full = kits.menu;
    if (LC_FIX(119)) {
        assert(full.size() == 2 + 20);
        for (std::uint32_t slot = 0; slot < 20; ++slot) {
            assert(full[2 + slot] == 0x8086 + slot);
        }
    }
    assert(!add(kits, "Kit21.OLE"));
    assert(kits.records.size() == 20 && kits.menu == full);

    std::puts("ok");
    return 0;
}
