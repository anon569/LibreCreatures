// What shows the selected creature follows it (our-bugs L91, L92).
//
// SetSelectedCreature @00433850 is one routine for every way a creature is
// selected: it tells the open kits (state 6, or 8 for nobody or a dead
// creature), writes the main window's title, updates or closes the
// Creature's view, brings the camera to the creature when the caller asks
// for it, and refreshes the status bar and the toolbar.
// Macro::ExecuteDDECommand @0041bcb0, `putb data`, is how a kit names a
// creature: the Creatures menu is rebuilt, the name becomes the word the
// creature answers to, and for the selected one the kits (state 7), the
// Creature's view and the main window's title show the new name.
#include "application/application.hpp"
#include "creatures/creature.hpp"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace app = creatures1::application;
namespace creatures = creatures1::creatures;

namespace {

using Calls = std::vector<std::string>;

struct Entry final : creatures::CreatureSelectionEntry {
    explicit Entry(bool dead = false) : dead_(dead) {}
    bool tick_enabled() const override { return true; }
    std::string display_name() const override { return "Entry"; }
    creatures::CreatureLifeState life_state() const override {
        return dead_ ? creatures::CreatureLifeState::dead
                     : creatures::CreatureLifeState::alive;
    }
    creatures::CreatureGender gender() const override {
        return creatures::CreatureGender::female;
    }
    bool has_child_genome_source() const override { return false; }
    std::uint32_t classifier_species_family() const override { return 1; }
    std::uint32_t chemical_concentration(std::uint32_t) const override {
        return 0;
    }
    std::uint32_t age_in_ticks() const override { return 0; }
    void set_selection_menu_command_id(std::uint32_t) override {}

private:
    bool dead_;
};

struct Host final : app::CreatureSelectionCycleHost {
    creatures::CreatureSelectionEntry* selected = nullptr;
    bool eye_view = false;
    Calls calls;

    creatures::CreatureSelectionEntry* selected_creature() const override {
        return selected;
    }
    std::size_t selection_count() const override { return 0; }
    creatures::CreatureSelectionEntry* selection_at(std::size_t) const override {
        return nullptr;
    }
    void set_selected_creature(
        creatures::CreatureSelectionEntry* creature) override {
        selected = creature;
        calls.push_back("select");
    }
    void broadcast_selection_state(std::uint32_t state_code) override {
        calls.push_back("kits " + std::to_string(state_code));
    }
    void update_main_window_title() override {
        calls.push_back(selected == nullptr
                            ? "title"
                            : "title " + selected->display_name());
    }
    bool eye_view_exists() const override { return eye_view; }
    void close_eye_view() override {
        eye_view = false;
        calls.push_back("close eye view");
    }
    void update_eye_view_title() override {
        calls.push_back("eye view title " + selected->display_name());
    }
    void invalidate_eye_view_follow_position() override {
        calls.push_back("eye view position");
    }
    void return_viewport_navigation_to_selection() override {
        calls.push_back("camera");
    }
    void refresh_event_bar() override { calls.push_back("status bar"); }
    void invalidate_main_toolbar() override { calls.push_back("toolbar"); }
    [[noreturn]] void throw_invalid_selection_argument() override {
        std::abort();
    }
};

void test_selection() {
    Entry first, second, dead(true);
    Host host;
    app::apply_selected_creature(host, &first, true);
    assert((host.calls == Calls{"select", "kits 6", "title Entry", "camera",
                                "status bar", "toolbar"}));

    // A selection that does not bring the camera leaves only that out.
    host.calls.clear();
    host.eye_view = true;
    app::apply_selected_creature(host, &second, false);
    assert((host.calls == Calls{"select", "kits 6", "title Entry",
                                "eye view title Entry", "eye view position",
                                "status bar", "toolbar"}));

    // The creature that is selected already: nothing to show.
    host.calls.clear();
    app::apply_selected_creature(host, &second, true);
    assert(host.calls.empty());

    // The dead and nobody have no Creature's view.
    app::apply_selected_creature(host, &dead, true);
    assert((host.calls == Calls{"select", "kits 6", "title Entry",
                                "close eye view", "kits 8", "camera",
                                "status bar", "toolbar"}));
    host.calls.clear();
    host.eye_view = true;
    app::apply_selected_creature(host, nullptr, true);
    assert((host.calls == Calls{"select", "kits 8", "title", "close eye view",
                                "camera", "status bar", "toolbar"}));
}

void name(Host& host, creatures::Creature& creature, const std::string& text) {
    host.calls.clear();
    app::write_creature_history(host, creature, text, [&] {
        // The menu reads the names: the new one is in place.
        host.calls.push_back("menu " + creature.display_name());
    });
}

void test_naming() {
    creatures::Creature anna, bela;
    Host host;
    host.selected = &anna;
    host.eye_view = true;
    name(host, anna, "1ABC|Anna|2DEF|3GHI|today|here|a|b|c|d|");
    assert((host.calls == Calls{"menu Anna", "kits 7", "eye view title Anna",
                                "eye view position", "title Anna"}));
    const auto fields = anna.register_state().history_entries();
    const char* const expected[] = {"1ABC", "Anna", "2DEF", "3GHI", "today",
                                    "here", "a",    "b",    "c",    "d"};
    for (std::size_t index = 0; index < fields.size(); ++index) {
        assert(*fields[index] == expected[index]);
    }
    const creatures::LearnedWordRecord& word = anna.learned_word_record(0x10);
    assert(std::string(word.recognized_word) == "Anna");
    assert(std::string(word.response_word) == "Anna");
    assert(word.reinforcement == 0xff);

    // Without the Creature's view.
    host.eye_view = false;
    name(host, anna, "1ABC|Annie|2DEF|");
    assert((host.calls == Calls{"menu Annie", "kits 7", "title Annie"}));
    assert(*fields[1] == "Annie" && *fields[3] == "3GHI");

    // Another creature than the selected one: the menu only.
    name(host, bela, "4JKL|Bela|");
    assert((host.calls == Calls{"menu Bela"}));
    assert(std::string(bela.learned_word_record(0x10).recognized_word) ==
           "Bela");

    // A field without its bar is not written.
    name(host, anna, "5MNO|Zsofi");
    assert(*fields[0] == "5MNO" && *fields[1] == "Annie");

    // The learned word holds 24 characters.
    name(host, anna, "|abcdefghijklmnopqrstuvwxyz|");
    assert(anna.display_name() == "abcdefghijklmnopqrstuvwxyz");
    assert(std::string(word.recognized_word) == "abcdefghijklmnopqrstuvwx");
    assert(std::string(word.response_word) == "abcdefghijklmnopqrstuvwx");

    // One draw, as in the original: what follows a naming stays the same.
    std::srand(7);
    std::rand();
    const int next = std::rand();
    std::srand(7);
    name(host, bela, "|Bela|");
    assert(std::rand() == next);
}

}  // namespace

int main() {
    test_selection();
    test_naming();
    std::puts("c1_selection_refresh_test: ok");
    return 0;
}
