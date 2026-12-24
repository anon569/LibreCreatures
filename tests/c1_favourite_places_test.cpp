// The Camera menu's favourite places (our-bugs L81, L82, L83).
//
// SFCDoc's message map sends 0x8053..0x8058 to six handlers, one per slot
// (@00432320, 00435320, 00435360, 004353a0, 004353e0, 00435420), and 0x8067,
// the Home key's accelerator, to the first of them.  Each puts the view in
// manual navigation and requests the slot's stored origin; none looks at the
// number of places.  Removing a place (@00435200) moves the later ones down
// and empties the free slots' names, but not their coordinates; an added
// place whose menu entry cannot be made (@00434f30) loses its name only.
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "application/document.hpp"
#include "world/places.hpp"

namespace app = creatures1::application;

namespace {

struct ConstructionHost final : app::DocumentConstructionHost {
    void initialize_framework_document(app::Document&) override {}
    void enable_automation(app::Document&) override {}
    void lock_ole_application() override {}
    std::uint32_t current_time_ms() const override { return 0; }
    bool read_boolean_setting(std::string_view, bool&) const override {
        return false;
    }
    void write_boolean_setting(std::string_view, bool) override {}
    void set_active_document(app::Document&) override {}
    void set_caos_language_version(std::uint32_t) override {}
};

struct ViewportHost final : app::DocumentViewportHost {
    void set_viewport_navigation_mode(std::uint32_t mode) override {
        calls.push_back("mode " + std::to_string(mode));
    }
    void request_viewport_origin(std::uint32_t x, std::uint32_t y) override {
        calls.push_back("origin " + std::to_string(x) + " " +
                        std::to_string(y));
    }
    std::vector<std::string> calls;
};

struct AddHost final : app::DocumentFavouritePlaceHost {
    bool prompt_for_favourite_place_name(std::string& name) override {
        name = "New";
        return true;
    }
    std::int16_t current_viewport_origin_x() const override { return 700; }
    std::int16_t current_viewport_origin_y() const override { return 70; }
    bool append_favourite_place_menu(std::uint32_t id,
                                     const std::string&) override {
        last_id = id;
        return menu_works;
    }
    bool menu_works = true;
    std::uint32_t last_id = 0;
};

struct RemovalHost final : app::FavouritePlaceRemovalHost {
    explicit RemovalHost(app::Document& document) : document_(document) {}
    std::size_t favourite_place_count() const override {
        return document_.favourite_place_count;
    }
    app::FavouritePlace& favourite_place_at(std::size_t index) override {
        return document_.favourite_places.at(index);
    }
    void set_favourite_place_count(std::size_t count) override {
        document_.favourite_place_count = count;
    }
    void modify_favourite_place_menu(std::uint32_t id,
                                     std::string_view name) override {
        menu.push_back(std::to_string(id) + "=" + std::string(name));
    }
    void remove_favourite_place_menu(std::uint32_t id) override {
        menu.push_back("-" + std::to_string(id));
    }
    std::vector<std::string> menu;

private:
    app::Document& document_;
};

std::unique_ptr<app::Document> four_places() {
    ConstructionHost host;
    auto document = app::Document::create(host);
    const char* names[] = {"A", "B", "C", "D", "", ""};
    for (int i = 0; i < 6; ++i) {
        document->favourite_places[i].name = names[i];
        document->favourite_places[i].viewport_origin_x =
            static_cast<std::int16_t>(100 * (i + 1));
        document->favourite_places[i].viewport_origin_y =
            static_cast<std::int16_t>(10 * (i + 1));
    }
    document->favourite_place_count = 4;
    return document;
}

void test_commands() {
    for (std::uint32_t id = 0x8040; id <= 0x8070; ++id) {
        std::optional<std::size_t> expected;
        if (id >= 0x8053 && id <= 0x8058) {
            expected = id - 0x8053;
        } else if (id == 0x8067) {
            expected = 0;
        }
        assert(app::favourite_place_for_command(id) == expected);
    }
    assert(!app::favourite_place_for_command(0));
    assert(!app::favourite_place_for_command(0xffffffff));
}

void test_go_to() {
    const auto document = four_places();
    // Four places: the fifth and sixth slot are reached all the same.
    for (std::size_t slot = 0; slot < 6; ++slot) {
        ViewportHost host;
        document->go_to_favourite_place(host, slot);
        const std::vector<std::string> expected = {
            "mode 1", "origin " + std::to_string(100 * (slot + 1)) + " " +
                          std::to_string(10 * (slot + 1))};
        assert(host.calls == expected);
    }
    ViewportHost outside;
    document->go_to_favourite_place(outside, 6);
    assert(outside.calls.empty());

    // The stored words are read unsigned.
    document->favourite_places[5].viewport_origin_x = -1;
    document->favourite_places[5].viewport_origin_y = -32768;
    ViewportHost negative;
    document->go_to_favourite_place(negative, 5);
    assert(negative.calls.back() == "origin 65535 32768");
}

void test_remove() {
    const auto document = four_places();
    RemovalHost host(*document);
    app::remove_favourite_place_at_index(host, 1);
    const std::vector<std::string> menu = {"32852=C", "32853=D", "-32854"};
    assert(host.menu == menu);
    assert(document->favourite_place_count == 3);
    const std::pair<const char*, int> expected[] = {
        {"A", 100}, {"C", 300}, {"D", 400}, {"", 400}, {"", 500}, {"", 600}};
    for (int i = 0; i < 6; ++i) {
        const app::FavouritePlace& place = document->favourite_places[i];
        assert(place.name == expected[i].first);
        assert(place.viewport_origin_x == expected[i].second);
        assert(place.viewport_origin_y == expected[i].second / 10);
    }

    // The last place: nothing moves down.
    RemovalHost last(*document);
    app::remove_favourite_place_at_index(last, 2);
    assert(last.menu == std::vector<std::string>{"-32853"});
    assert(document->favourite_places[2].name.empty());
    assert(document->favourite_places[2].viewport_origin_x == 400);
}

void test_add() {
    const auto document = four_places();
    AddHost host;
    host.menu_works = false;
    document->add_favourite_place_from_current_viewport(host);
    assert(document->favourite_place_count == 4);
    assert(document->favourite_places[4].name.empty());
    assert(document->favourite_places[4].viewport_origin_x == 700);
    assert(document->favourite_places[4].viewport_origin_y == 70);
    host.menu_works = true;
    document->add_favourite_place_from_current_viewport(host);
    assert(host.last_id == 0x8057);
    assert(document->favourite_place_count == 5);
    assert(document->favourite_places[4].name == "New");
}

} // namespace

int main() {
    test_commands();
    test_go_to();
    test_remove();
    test_add();
    std::puts("favourite places: ok");
    return 0;
}
