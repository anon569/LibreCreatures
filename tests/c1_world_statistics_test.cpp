// The System Information window (our-bugs L94): Ctrl+Delete opens it, its
// figures are read again every second, and Ctrl+Delete, its close box or
// Alt+F4 closes it.
//
//   CWorldStatisticsFrame::OnCreate @00449c00, OnTimer @00449d20,
//   RefreshStatistics @00449d40, PreTranslateMessage @00449ea0 and
//   CloseAndDestroy @00449ef0
#include "ui/world_statistics.hpp"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace ui = creatures1::ui;

namespace {

using Calls = std::vector<std::string>;

constexpr std::uint32_t kKeyDown = 0x100, kKeyUp = 0x101, kDelete = 0x2e;

struct Host final : ui::WorldStatisticsHost {
    explicit Host(Calls& calls) : calls(calls) {}
    Calls& calls;
    ui::WorldStatisticsSnapshot snapshot;
    std::string text;
    std::unique_ptr<Host>* owner = nullptr;

    int initialise_base_frame() override { return 0; }
    ui::WorldStatisticsRect client_rect() const override {
        return {0, 0, 208, 281};
    }
    void create_display(std::string_view, const ui::WorldStatisticsRect& bounds,
                        std::uint32_t) override {
        calls.push_back("display " + std::to_string(bounds.left) + " " +
                        std::to_string(bounds.top) + " " +
                        std::to_string(bounds.right) + " " +
                        std::to_string(bounds.bottom));
    }
    void apply_statistics_font(int) override { calls.push_back("font"); }
    ui::WorldStatisticsSnapshot read_snapshot() const override {
        return snapshot;
    }
    void set_display_text(std::string_view value) override {
        text = value;
        calls.push_back("text");
    }
    void start_timer(std::uint32_t id, std::uint32_t interval) override {
        calls.push_back("timer " + std::to_string(id) + " " +
                        std::to_string(interval));
    }
    void kill_timer(std::uint32_t id) override {
        calls.push_back("kill " + std::to_string(id));
    }
    // As the window: it is gone when this returns.
    void close_frame() override {
        calls.push_back("close");
        if (owner != nullptr) {
            owner->reset();
        }
    }
    void default_window_message() override { calls.push_back("default"); }
    bool base_pre_translate(const ui::WorldStatisticsKeyMessage&) override {
        calls.push_back("base");
        return false;
    }
};

void test_figures() {
    Calls calls;
    Host host(calls);
    host.snapshot.creature_count = 4;
    host.snapshot.idle_time = 3276;
    assert(ui::create_world_statistics_frame(host) == 0);
    assert((calls == Calls{"display 8 8 200 277", "font", "text",
                           "timer 1 1000"}));
    assert(host.text ==
           "Creatures:       4\r\nEggs:            0\r\n\r\n"
           "Objects:         0\r\nEntities:        0\r\n\r\n"
           "Total Scripts:   0\r\nActive Scripts:  0\r\n\r\n"
           "Death Row:       0\r\nStuffed Norns:   0\r\n\r\n"
           "Messages:        0 / 200\r\nDelayed Msgs:    0 / 200\r\n"
           "Stimuli:         0 / 200\r\n\r\nIdle Time:       3276");

    // The world went on: the next second shows it.
    calls.clear();
    host.snapshot.creature_count = 5;
    ui::on_world_statistics_timer(host, 1);
    assert((calls == Calls{"text", "default"}));
    assert(host.text.rfind("Creatures:       5\r\n", 0) == 0);

    // Another timer is not the window's.
    calls.clear();
    ui::on_world_statistics_timer(host, 2);
    assert((calls == Calls{"default"}));
}

void test_closing() {
    // Ctrl+Delete closes the window, which is deleted with it: nothing is
    // asked of it afterwards.
    Calls calls;
    auto host = std::make_unique<Host>(calls);
    host->owner = &host;
    assert(ui::pretranslate_world_statistics(*host, {kKeyDown, kDelete, true}));
    assert(host == nullptr);
    assert((calls == Calls{"kill 1", "close"}));

    // Every other message goes to the framework, once.
    for (const ui::WorldStatisticsKeyMessage message :
         {ui::WorldStatisticsKeyMessage{kKeyDown, kDelete, false},
          ui::WorldStatisticsKeyMessage{kKeyUp, kDelete, true},
          ui::WorldStatisticsKeyMessage{kKeyDown, 'W', true}}) {
        calls.clear();
        Host open(calls);
        assert(!ui::pretranslate_world_statistics(open, message));
        assert((calls == Calls{"base"}));
    }
}

}  // namespace

int main() {
    test_figures();
    test_closing();
    std::puts("c1_world_statistics_test: ok");
    return 0;
}
