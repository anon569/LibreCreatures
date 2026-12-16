// The debug console's controls and the favourite-place menu rules that the
// message-map audit found missing (docs/our-bugs.md L45 to L48):
//
// - "Next" (1023) steps the paused world: PauseWorldUpdate @00410840
//   disables the button and arms the world timer once;
// - "Keep on top" (1028) toggles: ToggleWindowAlwaysOnTop @00410970;
// - WM_TIMER @00410bf0 flashes the window on timer 1, the 500 ms timer that
//   runs while the log is mirrored to Log.txt;
// - Add to / Remove from favourite places are enabled as SFCDoc's update
//   handlers @00435460 / @00435be0 decide.
#include "application/document.hpp"
#include "ui/debug_console.hpp"

#include <cassert>
#include <iostream>
#include <string>
#include <vector>

namespace ui = creatures1::ui;

namespace {

class RecordingHost final : public ui::DebugConsoleHost {
public:
    std::vector<std::string> calls;
    bool topmost = true;
    bool mirroring = false;

    void initialise_base_dialog() override {}
    void set_checkbox_checked(std::uint32_t, bool) override {}
    void set_dialog_always_on_top(bool enabled) override {
        topmost = enabled;
        calls.push_back(enabled ? "topmost" : "not topmost");
    }
    void update_dialog_data(bool) override {}
    void bind_control(std::uint32_t) override {}
    void exchange_log_output_text(std::string&, bool) override {}
    void exchange_world_update_paused(bool&, bool) override {}
    void set_log_output_text(std::string_view) override {}
    void move_log_output_caret_to_end() override {}
    bool pause_checkbox_checked() const override { return false; }
    void service_world_update_timer() override { calls.push_back("service"); }
    void set_world_update_control_enabled(bool enabled) override {
        calls.push_back(enabled ? "next enabled" : "next disabled");
    }
    void arm_world_update_timer() override { calls.push_back("arm"); }
    bool debug_log_category_enabled(std::uint32_t) const override { return false; }
    void disable_debug_log_category(std::uint32_t) override {}
    std::string read_filter_control_text() const override { return {}; }
    void set_filter_control_enabled(bool) override {}
    std::size_t first_visible_log_line() const override { return 0; }
    std::size_t log_line_start_offset(std::size_t) const override { return 0; }
    void select_log_output(std::size_t, std::size_t) override {}
    void scroll_log_output_caret() override {}
    void copy_log_output_selection() override {}
    bool log_file_is_open() const override { return mirroring; }
    void open_log_file(std::string_view) override { mirroring = true; }
    void close_log_file() override { mirroring = false; }
    void set_mirror_button_checked(bool) override {}
    void set_dialog_title(std::string_view) override {}
    void start_mirror_flash_timer(std::uint32_t interval_ms) override {
        calls.push_back("flash timer " + std::to_string(interval_ms));
    }
    void stop_mirror_flash_timer() override { calls.push_back("flash timer off"); }
    void flash_dialog() override { calls.push_back("flash"); }
};

void debug_console() {
    ui::DebugConsoleState state;
    RecordingHost host;

    // Next: disable the button, then one step of the world timer.
    ui::pause_world_update(host);
    assert((host.calls == std::vector<std::string>{"next disabled", "arm"}));

    // Keep on top starts on and each click toggles it, applying it at once.
    host.calls.clear();
    assert(state.always_on_top);
    ui::toggle_debug_console_always_on_top(state, host);
    assert(!state.always_on_top && !host.topmost);
    ui::toggle_debug_console_always_on_top(state, host);
    assert(state.always_on_top && host.topmost);
    assert((host.calls == std::vector<std::string>{"not topmost", "topmost"}));

    // Mirroring starts the 500 ms timer 1; each tick of it flashes, other
    // timers do not; stopping flashes once more.
    host.calls.clear();
    ui::toggle_log_file_mirroring(host);
    assert((host.calls == std::vector<std::string>{"flash timer 500"}));
    host.calls.clear();
    ui::on_debug_console_timer(host, ui::kDebugConsoleFlashTimerId);
    ui::on_debug_console_timer(host, 2);
    assert((host.calls == std::vector<std::string>{"flash"}));
    host.calls.clear();
    ui::toggle_log_file_mirroring(host);
    assert((host.calls == std::vector<std::string>{"flash timer off", "flash"}));
    std::cout << "debug console controls: PASS\n";
}

void favourite_places() {
    creatures1::application::Document document;
    const std::size_t capacity = creatures1::application::Document::kFavouritePlaceCapacity;
    for (std::size_t count = 0; count <= capacity; ++count) {
        document.favourite_place_count = count;
        assert(document.can_add_favourite_place(true) == (count < capacity));
        assert(document.can_remove_favourite_place(true) == (count > 1));
        assert(!document.can_add_favourite_place(false));
        assert(!document.can_remove_favourite_place(false));
    }
    std::cout << "favourite place menu rules: PASS\n";
}

}  // namespace

int main() {
    debug_console();
    favourite_places();
    return 0;
}
