// The status bar's right-hand panes (CEventBar::UpdateStatusPanes
// @ 004168b0): the selected creature's life force (pane 0x0b), the score
// (0x0c) and the world clock (0x0d, "%dh:%02dm" @ 0045572c).  Each pane is
// sized to its text, then given the text.  A dead creature's life force is
// 0%, with the live label.

#include "ui/event_bar.hpp"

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
        default: return "?";
        }
    }
    std::string object_pane_text(const creatures1::objects::Object&,
                                 std::uint32_t) const override {
        return {};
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
    void set_pane_disabled(std::uint32_t, bool) override {}
    void invalidate_status_bar() override {}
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

}  // namespace

int main() {
    test_clock();
    test_panes();
    test_dead_creature();
    std::puts("c1_event_bar_status_test: ok");
    return 0;
}
