// The status bar's right-hand panes (CEventBar::UpdateStatusPanes
// @ 004168b0): the selected creature's life force (pane 0x0b), the score
// (0x0c) and the world clock (0x0d, "%dh:%02dm" @ 0045572c).  Each pane is
// sized to its text, then given the text.  A dead creature's life force is
// 0%, with the live label.
//
// And the pane layout (CEventBar @ 00416b80, its DefWindowProc): of the right
// edges that CStatusBar sends with SB_SETPARTS, a hidden pane gives its room
// back to the first pane, and panes that would end past the window are pulled
// back inside it.
//
// A refresh (CEventBar::RefreshObjectDisplayPanes @ 004166c0) sets all the
// panes and then redraws the bar.  After a world update the panes are set in
// the same way, but the bar is not redrawn.

#include "ui/event_bar.hpp"

#include "objects/object.hpp"

#include <algorithm>
#include <cassert>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace ui = creatures1::ui;

namespace {

class Status final : public ui::EventBarStatusApi {
public:
    bool creature = false;
    bool dead = false;
    std::uint8_t glycogen = 0;
    ui::EventBarScoreSnapshot score{};
    std::uint32_t ticks = 0;
    std::map<std::uint32_t, std::string> text;
    std::map<std::uint32_t, std::int32_t> width;
    std::vector<std::string> calls;

    std::string load_string(std::uint32_t id) const override {
        switch (id) {
        case 0xef19: return "Score: 00000";
        case 0xef1a: return "Life Force: 100%";
        case 0xef1b: return "DEATH";
        case 0xef1c: return "BIRTH";
        case 0xef1d: return "EGG";
        default: return "?";
        }
    }
    std::string object_pane_text(const creatures1::objects::Object&,
                                 std::uint32_t id) const override {
        return load_string(id);
    }
    ui::StatusBarTextMetrics measure_text(std::string_view value) const override {
        return {static_cast<std::int32_t>(value.size()) * 7};
    }
    void set_pane_text(std::uint32_t pane, std::string_view value) override {
        calls.push_back("text " + std::to_string(pane));
        text[pane] = std::string(value);
    }
    void set_pane_width(std::uint32_t pane, std::int32_t value) override {
        calls.push_back("width " + std::to_string(pane));
        width[pane] = value;
    }
    void set_pane_disabled(std::uint32_t pane, bool value) override {
        calls.push_back((value ? "hide " : "show ") + std::to_string(pane));
    }
    void invalidate_status_bar() override { calls.push_back("redraw"); }
    bool selected_creature_exists() const override { return creature; }
    bool selected_creature_is_dead() const override { return dead; }
    std::uint8_t selected_creature_glycogen() const override { return glycogen; }
    ui::EventBarScoreSnapshot score_snapshot() const override { return score; }
    std::uint32_t world_tick_count() const override { return ticks; }
};

std::string clock_at(std::uint32_t ticks) {
    Status status;
    status.ticks = ticks;
    ui::EventBar().update_status_panes(status);
    assert(status.width[0x0d] == static_cast<std::int32_t>(status.text[0x0d].size()) * 7);
    return status.text[0x0d];
}

// A world tick is a tenth of a second: 600 ticks a minute, 36000 an hour.
void test_clock() {
    assert(clock_at(0) == "0h:00m");
    assert(clock_at(599) == "0h:00m");
    assert(clock_at(600) == "0h:01m");
    assert(clock_at(7 * 600) == "0h:07m");
    assert(clock_at(10 * 600 - 1) == "0h:09m");
    assert(clock_at(10 * 600) == "0h:10m");
    assert(clock_at(36000 - 1) == "0h:59m");
    assert(clock_at(36000) == "1h:00m");
    assert(clock_at(36000 * 12 + 5 * 600) == "12h:05m");
    assert(clock_at(36000 * 123 + 45 * 600 + 599) == "123h:45m");
    assert(clock_at(0xffffffffu) == "119304h:38m");
}

void test_panes() {
    // No creature selected: only the score and the clock, each sized first.
    Status status;
    status.score = {3, 1000};
    status.ticks = 600 * 61;
    ui::EventBar().update_status_panes(status);
    assert((status.calls ==
            std::vector<std::string>{"width 12", "text 12", "width 13", "text 13"}));
    assert(status.text[0x0c] == "Score: 1768");
    assert(status.text[0x0d] == "1h:01m");

    // A live creature: glycogen as a percentage of 255, rounded down.
    Status alive;
    alive.creature = true;
    alive.glycogen = 128;
    ui::EventBar().update_status_panes(alive);
    assert((alive.calls == std::vector<std::string>{"width 11", "text 11", "width 12",
                                                    "text 12", "width 13", "text 13"}));
    assert(alive.text[0x0b] == "Life Force: 50%");
    alive.glycogen = 255;
    ui::EventBar().update_status_panes(alive);
    assert(alive.text[0x0b] == "Life Force: 100%");
    alive.glycogen = 2;
    ui::EventBar().update_status_panes(alive);
    assert(alive.text[0x0b] == "Life Force: 0%");
    alive.glycogen = 3;
    ui::EventBar().update_status_panes(alive);
    assert(alive.text[0x0b] == "Life Force: 1%");
}

// A dead creature: 0% whatever its glycogen, with the same label.
void test_dead_creature() {
    Status status;
    status.creature = true;
    status.dead = true;
    for (const int glycogen : {0, 128, 255}) {
        status.glycogen = static_cast<std::uint8_t>(glycogen);
        ui::EventBar().update_status_panes(status);
        assert(status.text[0x0b] == "Life Force: 0%");
        assert(status.width[0x0b] == 14 * 7);
    }
}

// The event list's objects, as far as their panes need them.
class Objects final : public ui::EventBarObjectPolicyApi {
public:
    std::vector<const creatures1::objects::Object*> creatures, dead;
    int refreshes = 0;

    bool is_creature(const creatures1::objects::Object& object) const override {
        return std::find(creatures.begin(), creatures.end(), &object) != creatures.end();
    }
    bool creature_is_dead(const creatures1::objects::Object& object) const override {
        return std::find(dead.begin(), dead.end(), &object) != dead.end();
    }
    std::uint32_t genome_filename_id(const creatures1::objects::Object&) const override { return 0; }
    std::size_t funeral_state_word_count() const override { return 0; }
    void append_funeral_state_word(std::uint32_t) override {}
    void flush_funeral_kit_state() override {}
    void set_manual_viewport_navigation() override {}
    void refresh_display_panes() override { ++refreshes; }
};

// A refresh redraws the bar once, after the panes.  The update that follows a
// world step sets the same panes to the same values and does not redraw it.
void test_only_a_refresh_redraws() {
    creatures1::objects::Object egg, norn, body;
    Objects objects;
    objects.creatures = {&norn, &body};
    objects.dead = {&body};
    ui::EventBar bar;

    for (const bool creature : {false, true}) {
        for (creatures1::objects::Object* added : {static_cast<creatures1::objects::Object*>(nullptr),
                                                   &egg, &norn, &body}) {
            const int before = objects.refreshes;
            bar.add_object(added, objects);
            assert(objects.refreshes == before + (added != nullptr));

            Status refreshed, updated;
            for (Status* status : {&refreshed, &updated}) {
                status->creature = creature;
                status->glycogen = 200;
                status->score = {1, 2};
                status->ticks = 4321;
            }
            bar.refresh_object_display_panes(refreshed, objects);
            bar.update_object_display_panes(updated, objects);

            assert(std::count(refreshed.calls.begin(), refreshed.calls.end(), "redraw") == 1);
            assert(refreshed.calls.back() == "redraw");
            refreshed.calls.pop_back();
            assert(updated.calls == refreshed.calls);
            assert(updated.text == refreshed.text && updated.width == refreshed.width);
        }
    }

    // The first event stands in pane 10, the next to its left; the other
    // event panes are hidden, and pane 11 needs a selected creature.
    Status status;
    bar.update_object_display_panes(status, objects);
    assert((status.calls ==
            std::vector<std::string>{"text 10", "width 10", "show 10", "text 9", "width 9",
                                     "show 9", "text 8", "width 8", "show 8", "hide 7", "hide 6",
                                     "hide 5", "hide 4", "hide 3", "hide 2", "hide 1", "hide 11",
                                     "width 12", "text 12", "width 13", "text 13"}));
    assert(status.text[10] == "EGG" && status.text[9] == "BIRTH" && status.text[8] == "DEATH");

    // Nor do the life force, the score and the clock on their own.
    Status panes;
    panes.creature = true;
    bar.update_status_panes(panes);
    assert(std::count(panes.calls.begin(), panes.calls.end(), "redraw") == 0);
}

class Window final : public ui::EventBarWindowApi {
public:
    std::vector<ui::StatusBarPaneInfo> panes;
    std::int32_t client_right = 0;
    bool size_grip = true, parent = true, zoomed = false;
    std::vector<std::int32_t> edges;  // what the control is given
    std::uint32_t message = 0;
    int calls = 0;

    ui::StatusBarPaneInfo pane_info(std::uint32_t index) const override { return panes.at(index); }
    ui::StatusBarClientRect client_rect() const override { return {client_right}; }
    bool has_parent_window() const override { return parent; }
    bool parent_is_zoomed() const override { return zoomed; }
    std::uint32_t window_style() const override { return size_grip ? 0x50008300u : 0x50008200u; }
    std::int32_t system_metric(std::int32_t metric) const override {
        assert(metric == 2);
        return 16;
    }
    void def_window_proc(std::uint32_t sent, std::uintptr_t count, std::intptr_t right_edges) override {
        ++calls;
        message = sent;
        const auto* first = reinterpret_cast<const std::int32_t*>(right_edges);
        edges.assign(first, first + (first == nullptr ? 0 : count));
    }
};

constexpr std::uint32_t kSetParts = 0x404, kHidden = 0x04000100, kSpring = 0x08000000;

// The bar as it stands with nothing in the event list and no creature
// selected: the message pane, eleven hidden panes, the score and the clock.
// The control bar gives a hidden pane 16 pixels too.
Window start_up_bar() {
    Window window;
    window.panes.push_back({0, 0, 300});
    for (int pane = 1; pane <= 11; ++pane) window.panes.push_back({0xef1b, kHidden, 0});
    window.panes.push_back({0xef19, 0, 50});
    window.panes.push_back({0xef20, 0, 50});
    return window;
}
std::vector<std::int32_t> start_up_edges() {
    std::vector<std::int32_t> edges{300};
    for (int pane = 1; pane <= 11; ++pane) edges.push_back(300 + 16 * pane);
    edges.push_back(532);
    edges.push_back(588);
    return edges;
}

std::vector<std::int32_t> laid_out(Window& window, std::vector<std::int32_t> edges) {
    ui::EventBar().window_proc(window, kSetParts, static_cast<std::uint32_t>(edges.size()), edges.data());
    assert(window.calls == 1 && window.message == kSetParts);
    assert(window.edges == edges);
    return edges;
}

void test_hidden_panes_take_no_room() {
    Window window = start_up_bar();
    window.client_right = 588 + 16;  // the panes end exactly at the size grip
    std::vector<std::int32_t> expected(12, 476);
    expected.push_back(532);
    expected.push_back(588);
    assert(laid_out(window, start_up_edges()) == expected);

    // An event pane in use keeps its room; the hidden ones around it do not.
    Window one_event = start_up_bar();
    one_event.client_right = 700;
    one_event.panes[10] = {0xef1b, 0, 10};
    std::vector<std::int32_t> with_event(10, 460);
    with_event.insert(with_event.end(), {476, 476, 532, 588});
    assert(laid_out(one_event, start_up_edges()) == with_event);
}

void test_panes_stay_inside_the_window() {
    // 28 pixels too long: the message pane gives them up.
    std::vector<std::int32_t> expected(12, 448);
    expected.push_back(504);
    expected.push_back(560);
    Window window = start_up_bar();
    window.client_right = 560 + 16;
    assert(laid_out(window, start_up_edges()) == expected);

    // Without a size grip, a parent or an unzoomed parent the whole client
    // width is there for the panes.
    for (int variant = 0; variant < 3; ++variant) {
        Window whole = start_up_bar();
        whole.client_right = 560;
        if (variant == 0) whole.size_grip = false;
        if (variant == 1) whole.parent = false;
        if (variant == 2) whole.zoomed = true;
        assert(laid_out(whole, start_up_edges()) == expected);
    }

    // A spring pane gives up its room, a pane sized to its text does not.
    Window spring;
    spring.panes = {{0, kSpring, 0}, {1, 0, 50}, {2, 0, 50}};
    spring.client_right = 180 + 16;
    assert((laid_out(spring, {100, 156, 212}) == std::vector<std::int32_t>{68, 124, 180}));
    spring.calls = 0;
    spring.client_right = 80 + 16;  // more than the spring pane has
    assert((laid_out(spring, {100, 156, 212}) == std::vector<std::int32_t>{0, 56, 112}));
}

void test_other_messages_pass_through() {
    Window window = start_up_bar();
    std::vector<std::int32_t> edges = start_up_edges();
    ui::EventBar().window_proc(window, 0x405, 14, edges.data());
    assert(window.calls == 1 && window.message == 0x405 && edges == start_up_edges());
    ui::EventBar().window_proc(window, kSetParts, 14, nullptr);
    assert(window.calls == 2 && window.edges.empty());
    ui::EventBar().window_proc(window, kSetParts, 1, edges.data());  // a simple bar
    assert(window.calls == 3 && edges == start_up_edges());
}

}  // namespace

int main() {
    test_clock();
    test_panes();
    test_dead_creature();
    test_only_a_refresh_redraws();
    test_hidden_panes_take_no_room();
    test_panes_stay_inside_the_window();
    test_other_messages_pass_through();
    std::puts("c1_event_bar_status_test: ok");
    return 0;
}
