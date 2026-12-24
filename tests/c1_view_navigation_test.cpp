// The world view's middle-button drag (SFCView::OnBeginDragResize
// @ 00436ad0, the navigation branch of SFCView::OnMouseMove @ 00436b30 and
// the WM_MBUTTONUP handler @ 00436b10): the press point is the reference of
// the first move, each move scrolls by the distance from the previous one,
// the small world stops at its edges, the infinite world wraps, and the
// release ends the drag.  With row 94, a move without the middle button
// ends the drag too; the runtime build (-DLC_COMPAT_RUNTIME) checks the row
// both ways, the native build (-DLC_NATIVE_MODE) the original's way.
//
// View > Show coordinates (the coordinate branch of SFCView::OnMouseMove,
// "X: %d  Y: %d" @ 00436b9a) prints world coordinates: the viewport origin
// plus the client point, with x wrapped once at the world's width.

#include "common/compat.hpp"
#include "script_camera_hosts.hpp"
#include "ui/views.hpp"

#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

namespace ui = creatures1::ui;

namespace {

constexpr int kSmallHalfWidth = 400;
constexpr int kSmallHalfHeight = 0xfa;
constexpr int kInfiniteHalfWidth = 0x1050;
constexpr int kInfiniteHalfHeight = 0x4b0;

struct Scroll {
    int delta_x;
    int delta_y;
};

class Host final : public ui::SfcViewHost {
public:
    int position[2] = {0, 0};
    std::vector<Scroll> scrolls;
    std::vector<std::string> calls;
    int pointer_updates = 0;
    int origin_x = 0;
    int origin_y = 0;
    std::vector<std::string> coordinates;
    std::uint32_t held_key = 0;

    void initialize_view_base() override {}
    void load_view_settings(ui::WorldViewSettings&, ui::SfcViewState&) override {}
    void persist_view_settings(const ui::WorldViewSettings&,
                               const ui::SfcViewState&) override {}
    bool read_dword_setting(std::string_view, std::uint32_t& value,
                            std::uint32_t default_value) override {
        value = default_value;
        return false;
    }
    void write_dword_setting(std::string_view, std::uint32_t) override {}
    void create_world_renderer(int, int, bool) override {}
    void destroy_world_renderer() override {}
    void initialize_classifier_tip() override {}
    void destroy_classifier_tip() override {}
    void forward_set_focus_message() override {}
    void forward_kill_focus_message() override {}
    void restore_sound_mixer() override {}
    void suspend_sound_mixer() override {}
    int scroll_position(unsigned axis) const override { return position[axis]; }
    bool main_frame_is_active() const override { return true; }
    bool key_is_down(std::uint32_t virtual_key) const override {
        return virtual_key == held_key;
    }
    void scroll_viewport(int& delta_x, int& delta_y) override {
        scrolls.push_back({delta_x, delta_y});
    }
    void reset_renderer_navigation() override { calls.push_back("reset"); }
    bool selected_creature_exists() const override { return true; }
    void set_view_window_class() override {}
    void create_classifier_tip_window() override {}
    void forward_default_mouse_message(std::uint32_t, int, int) override {
        calls.push_back("default");
    }
    void forward_default_size(unsigned, int, int) override {}
    void release_mouse_capture() override { calls.push_back("release"); }
    void capture_mouse_for_drag() override { calls.push_back("capture"); }
    void materialize_previous_capture_window() override {
        calls.push_back("from-handle");
    }
    void set_scroll_range(unsigned, int, int, bool) override {}
    void set_scroll_position(unsigned axis, int value, bool) override {
        position[axis] = value;
    }
    void set_default_arrow_cursor() override {}
    void set_coordinate_status(std::string_view text) override {
        coordinates.emplace_back(text);
    }
    int viewport_left() const override { return origin_x; }
    int viewport_top() const override { return origin_y; }
    std::size_t non_scenery_object_count() const override { return 0; }
    creatures1::objects::Object* non_scenery_object_at(std::size_t) const override {
        return nullptr;
    }
    void report_invalid_non_scenery_object_index() const override { assert(false); }
    std::size_t scenery_object_count() const override { return 0; }
    creatures1::objects::Object* scenery_object_at(std::size_t) const override {
        return nullptr;
    }
    void report_invalid_scenery_object_index() const override { assert(false); }
    creatures1::objects::Object* pointer_tool() const override { return nullptr; }
    bool point_in_world_rect(const creatures1::world::WorldRect&, int, int) const override {
        return false;
    }
    std::string classifier_name(const creatures1::brain::ClassifierId&) const override {
        return {};
    }
    void update_classifier_tip(std::string_view, int, int) override {}
    void clear_classifier_tip_text() override {}
    void update_pointer_tool_unbounded_position_and_redraw() override {
        ++pointer_updates;
    }
    void fill_client_background_black(void*) override {}
    void mark_renderer_full_redraw() override {}
    void present_renderer_view(void*) override {}
    void resize_renderer_for_viewport(int, int) override {}
    void request_renderer_origin_for_selected_creature() override {}
    void invalidate_main_toolbar() override { calls.push_back("toolbar"); }
    void toggle_system_information() override {
        calls.push_back("system information");
    }
    void configure_world_update_timer(std::uint32_t) override {}
    bool has_favourite_place(std::size_t) const override { return false; }
    void request_renderer_origin_for_favourite_place(std::size_t) override {}
    void generate_profiler_report() override {}
    void hide_classifier_tip() override {}
    void clear_coordinate_status() override {}
    void forward_default_key_down(std::uint32_t, std::uint32_t,
                                  std::uint32_t) override {
        calls.push_back("default key");
    }
};

ui::WorldViewSettings small_world() {
    ui::WorldViewSettings settings;
    settings.half_width = kSmallHalfWidth;
    settings.half_height = kSmallHalfHeight;
    settings.world_update_timer_is_running = true;
    return settings;
}

ui::WorldViewSettings infinite_world() {
    ui::WorldViewSettings settings = small_world();
    settings.half_width = kInfiniteHalfWidth;
    settings.half_height = kInfiniteHalfHeight;
    return settings;
}

constexpr std::uint32_t kMiddleButton = 0x10;  // MK_MBUTTON

void move(ui::SfcViewState& state, const ui::WorldViewSettings& settings,
          Host& host, int x, int y, std::uint32_t flags = kMiddleButton) {
    ui::on_mouse_move(state, settings, host, flags, x, y);
}

void press(ui::SfcViewState& state, Host& host, int x, int y) {
    ui::begin_drag_resize(state, host, kMiddleButton, x, y);
}

void release(ui::SfcViewState& state, Host& host, int x, int y) {
    ui::on_mouse_button_release(state, host, 0, x, y);
}

void test_press_and_release() {
    Host host;
    ui::SfcViewState state;
    press(state, host, 300, 200);
    assert(state.viewport_navigation_active);
    // OnBeginDragResize: SetCapture, CWnd::FromHandle on the previous
    // capture window, then Default().
    assert((host.calls == std::vector<std::string>{"capture", "from-handle",
                                                    "default"}));
    host.calls.clear();
    release(state, host, 300, 200);
    assert(!state.viewport_navigation_active);
    assert((host.calls == std::vector<std::string>{"release", "default"}));
}

void test_first_move_starts_from_the_press() {
    const ui::WorldViewSettings settings = small_world();
    Host host;
    host.position[0] = 400;
    host.position[1] = 250;
    ui::SfcViewState state;
    // A stale reference from an earlier drag or from nothing at all.
    state.viewport_navigation_target_client_x = 10;
    state.viewport_navigation_target_client_y = 10;
    press(state, host, 300, 200);
    move(state, settings, host, 290, 195);
    assert(host.scrolls.size() == 1);
    assert(host.scrolls[0].delta_x == 10 && host.scrolls[0].delta_y == 5);
    assert(host.position[0] == 410 && host.position[1] == 255);
    assert(host.pointer_updates == 1);

    // The world moves with the mouse: right and down scroll left and up.
    move(state, settings, host, 320, 215);
    assert(host.scrolls.size() == 2);
    assert(host.scrolls[1].delta_x == -30 && host.scrolls[1].delta_y == -20);
    assert(host.position[0] == 380 && host.position[1] == 235);

    // A move to where the mouse already is scrolls nothing, and the hand
    // still follows.
    move(state, settings, host, 320, 215);
    assert(host.scrolls.size() == 2);
    assert(host.pointer_updates == 3);
}

void test_no_drag_without_the_press() {
    const ui::WorldViewSettings settings = small_world();
    Host host;
    host.position[0] = 400;
    ui::SfcViewState state;
    move(state, settings, host, 100, 100);
    move(state, settings, host, 50, 80);
    assert(host.scrolls.empty());
    assert(host.pointer_updates == 0);
    assert(host.position[0] == 400);

    // After the release a move scrolls nothing either.
    press(state, host, 50, 80);
    release(state, host, 50, 80);
    move(state, settings, host, 0, 0);
    assert(host.scrolls.empty());
}

// The small world stops at 0 and at twice its half extent, on both axes.
void test_small_world_edges() {
    const ui::WorldViewSettings settings = small_world();
    struct Case {
        int position;
        int mouse_delta;  // the mouse moves by this; the view by minus it
        int expected_position;
        bool scrolls;
    };
    const int right = kSmallHalfWidth * 2;
    const Case horizontal[] = {
        {5, 4, 1, true},             // inside
        {5, 5, 0, true},             // onto the left edge
        {5, 6, 0, true},             // past it: stops on it
        {0, 1, 0, false},            // at the edge, pushing further
        {right - 5, -4, right - 1, true},
        {right - 5, -5, right, true},
        {right - 5, -6, right, true},
        {right, -1, right, false},
    };
    for (const Case& c : horizontal) {
        Host host;
        host.position[0] = c.position;
        host.position[1] = 100;
        ui::SfcViewState state;
        press(state, host, 300, 200);
        move(state, settings, host, 300 + c.mouse_delta, 200);
        assert(host.position[0] == c.expected_position);
        assert(host.scrolls.empty() != c.scrolls);
    }
    const int bottom = kSmallHalfHeight * 2;
    const Case vertical[] = {
        {5, 4, 1, true},
        {5, 5, 0, true},
        {5, 6, 0, true},
        {0, 1, 0, false},
        {bottom - 5, -4, bottom - 1, true},
        {bottom - 5, -5, bottom, true},
        {bottom - 5, -6, bottom, true},
        {bottom, -1, bottom, false},
    };
    for (const Case& c : vertical) {
        Host host;
        host.position[0] = 400;
        host.position[1] = c.position;
        ui::SfcViewState state;
        press(state, host, 300, 200);
        move(state, settings, host, 300, 200 + c.mouse_delta);
        assert(host.position[1] == c.expected_position);
        assert(host.scrolls.empty() != c.scrolls);
    }
}

// The infinite world wraps horizontally and has no vertical limit here.
void test_infinite_world_wraps() {
    const ui::WorldViewSettings settings = infinite_world();
    const int width = kInfiniteHalfWidth * 2;
    {
        Host host;
        host.position[0] = width - 5;
        ui::SfcViewState state;
        press(state, host, 300, 200);
        move(state, settings, host, 290, 200);
        assert(host.scrolls.size() == 1 && host.scrolls[0].delta_x == 10);
        assert(host.position[0] == 5);
    }
    {
        Host host;
        host.position[0] = 5;
        ui::SfcViewState state;
        press(state, host, 300, 200);
        move(state, settings, host, 310, 200);
        assert(host.scrolls.size() == 1 && host.scrolls[0].delta_x == -10);
        assert(host.position[0] == width - 5);
    }
    {
        Host host;
        host.position[0] = width;  // on the wrap point it stays
        ui::SfcViewState state;
        press(state, host, 300, 200);
        move(state, settings, host, 300, 210);
        assert(host.position[0] == width);
        assert(host.position[1] == -10);
    }
}

// A drag leaves Track Creature for manual navigation, as the scroll bars
// and the arrow keys do; with navigation disabled it only scrolls.
void test_navigation_mode() {
    const ui::WorldViewSettings settings = small_world();
    {
        Host host;
        host.position[0] = 400;
        ui::SfcViewState state;
        state.viewport_navigation_mode =
            ui::ViewportNavigationMode::follow_selected_creature;
        press(state, host, 300, 200);
        move(state, settings, host, 300, 200);  // no distance: no change
        assert(state.viewport_navigation_mode ==
               ui::ViewportNavigationMode::follow_selected_creature);
        move(state, settings, host, 299, 200);
        assert(state.viewport_navigation_mode ==
               ui::ViewportNavigationMode::manual);
        assert((host.calls == std::vector<std::string>{
                    "capture", "from-handle", "default", "reset", "toolbar"}));
    }
    {
        Host host;
        host.position[0] = 400;
        ui::SfcViewState state;
        state.viewport_navigation_mode = ui::ViewportNavigationMode::disabled;
        press(state, host, 300, 200);
        move(state, settings, host, 299, 200);
        assert(state.viewport_navigation_mode ==
               ui::ViewportNavigationMode::disabled);
        assert(host.scrolls.size() == 1);
    }
}

// The camera commands of CAOS, `sys: cmra` and `sys: camt`
// (Macro::ExecuteSystemCAOSCommand @ 0041cd30), while the camera follows the
// selected creature: the view goes to manual navigation first, so it stays
// where it was sent.  In manual navigation, and with navigation disabled,
// only the origin changes.
void test_script_camera() {
    creatures1::objects::Object target;
    const struct {
        const char* command;
        creatures1::objects::Object* target;
        const char* placed;
    } commands[] = {{"cmra 1000 300", nullptr, "origin 1000 300"},
                    {"camt", &target, "target"},
                    {"camt", nullptr, "no target"}};
    for (const auto& command : commands) {
        const auto run = [&command](ui::ViewportNavigationMode mode,
                                    ui::ViewportNavigationMode expected_mode,
                                    std::uint32_t expected_safe_frames,
                                    std::vector<std::string> expected_calls) {
            Host host;
            ui::SfcViewState state;
            state.viewport_navigation_mode = mode;
            state.manual_navigation_safe_frame_count = 7;
            script_camera::run_system_command(command.command, command.target,
                                              state, host, host.calls);
            assert(state.viewport_navigation_mode == expected_mode);
            assert(state.manual_navigation_safe_frame_count ==
                   expected_safe_frames);
            expected_calls.push_back(command.placed);
            assert(host.calls == expected_calls);
        };
        run(ui::ViewportNavigationMode::follow_selected_creature,
            ui::ViewportNavigationMode::manual, 0, {"reset", "toolbar"});
        run(ui::ViewportNavigationMode::manual,
            ui::ViewportNavigationMode::manual, 7, {});
        run(ui::ViewportNavigationMode::disabled,
            ui::ViewportNavigationMode::disabled, 7, {});
    }

    // Another `sys:` command leaves the mode alone.
    Host host;
    ui::SfcViewState state;
    state.viewport_navigation_mode =
        ui::ViewportNavigationMode::follow_selected_creature;
    script_camera::run_system_command("wtop", nullptr, state, host,
                                      host.calls);
    assert(state.viewport_navigation_mode ==
           ui::ViewportNavigationMode::follow_selected_creature);
    assert((host.calls == std::vector<std::string>{"front"}));
}

// Row 94: the view lost the capture during the drag, so the release went
// elsewhere and the next move comes without the middle button.  The
// original goes on dragging until the next middle click.
void test_move_without_the_button() {
    const ui::WorldViewSettings settings = small_world();
    Host host;
    host.position[0] = 400;
    host.position[1] = 250;
    ui::SfcViewState state;
    press(state, host, 300, 200);
    move(state, settings, host, 290, 200);
    assert(host.scrolls.size() == 1);
    host.calls.clear();

    // Other buttons held, but not the middle one.
    move(state, settings, host, 280, 190, 0x1 | 0x2 | 0x4 | 0x8);
    if (LC_FIX(94)) {
        assert(!state.viewport_navigation_active);
        assert((host.calls == std::vector<std::string>{"release"}));
        assert(host.scrolls.size() == 1);
        assert(host.pointer_updates == 1);
        assert(host.position[0] == 410 && host.position[1] == 250);
        move(state, settings, host, 200, 100, 0);
        assert(host.scrolls.size() == 1);
        assert((host.calls == std::vector<std::string>{"release"}));
    } else {
        assert(state.viewport_navigation_active);
        assert(host.calls.empty());
        assert(host.scrolls.size() == 2);
        assert(host.position[0] == 420 && host.position[1] == 260);
        move(state, settings, host, 200, 100, 0);
        assert(host.scrolls.size() == 3);
    }

    // The middle button held by itself or with others keeps the drag.
    Host held;
    held.position[0] = 400;
    ui::SfcViewState dragging;
    press(dragging, held, 300, 200);
    move(dragging, settings, held, 290, 200, kMiddleButton | 0x1 | 0x4);
    move(dragging, settings, held, 280, 200, kMiddleButton | 0x8);
    assert(dragging.viewport_navigation_active);
    assert(held.scrolls.size() == 2);
    assert(held.position[0] == 420);
}

// SFCView::OnHScroll @ 00437320 clamps to 0..2 * half_width in the infinite
// world too: the bar stops at its ends and does not wrap.
void test_infinite_world_scroll_bar_stops_at_its_ends() {
    Host host;
    ui::SfcViewState state;
    ui::WorldViewSettings settings = infinite_world();
    host.position[0] = kInfiniteHalfWidth * 2 - 100;
    ui::on_horizontal_scroll(state, settings, host, 3, 0);  // SB_PAGEDOWN
    assert(host.position[0] == kInfiniteHalfWidth * 2);
    assert(host.scrolls.size() == 1 && host.scrolls.back().delta_x == 100);
    ui::on_horizontal_scroll(state, settings, host, 1, 0);  // SB_LINEDOWN
    assert(host.position[0] == kInfiniteHalfWidth * 2);
    assert(host.scrolls.size() == 1);
    ui::on_horizontal_scroll(state, settings, host, 7, 0);  // SB_BOTTOM
    assert(host.position[0] == kInfiniteHalfWidth * 2);
    ui::on_horizontal_scroll(state, settings, host, 6, 0);  // SB_TOP
    assert(host.position[0] == 0);
    ui::on_horizontal_scroll(state, settings, host, 0, 0);  // SB_LINEUP
    assert(host.position[0] == 0);
    ui::on_horizontal_scroll(state, settings, host, 5, -40);  // SB_THUMBTRACK
    assert(host.position[0] == 0);
    ui::on_horizontal_scroll(state, settings, host, 5, kInfiniteHalfWidth * 2 + 40);
    assert(host.position[0] == kInfiniteHalfWidth * 2);
}

// A player's view starts in the small world, as the original's scroll
// half-extent globals do (400 x 250); only a privileged session or
// View > Infinite scroll uses the infinite world.  A scroll-bar page is half
// the half-extent and the small world stops at its edges.
void test_initial_world_size() {
    Host host;
    ui::SfcViewState state;
    ui::WorldViewSettings settings;
    ui::initialize_view(state, settings, host, 0);
    assert(settings.half_width == kSmallHalfWidth);
    assert(settings.half_height == kSmallHalfHeight);

    host.position[0] = kSmallHalfWidth;
    host.position[1] = kSmallHalfHeight;
    ui::on_horizontal_scroll(state, settings, host, 3, 0);  // SB_PAGEDOWN
    assert(host.position[0] == kSmallHalfWidth + 200);
    ui::on_horizontal_scroll(state, settings, host, 3, 0);
    assert(host.position[0] == kSmallHalfWidth * 2);
    ui::on_horizontal_scroll(state, settings, host, 3, 0);
    assert(host.position[0] == kSmallHalfWidth * 2);
    ui::on_horizontal_scroll(state, settings, host, 2, 0);  // SB_PAGEUP
    assert(host.position[0] == kSmallHalfWidth * 2 - 200);
    ui::on_vertical_scroll(state, settings, host, 3, 0);
    assert(host.position[1] == kSmallHalfHeight + 125);
    ui::on_vertical_scroll(state, settings, host, 3, 0);
    assert(host.position[1] == kSmallHalfHeight * 2);

    ui::toggle_infinite_scroll_world_size(host, settings);
    assert(settings.half_width == kInfiniteHalfWidth);
    assert(settings.half_height == kInfiniteHalfHeight);
    ui::toggle_infinite_scroll_world_size(host, settings);
    assert(settings.half_width == kSmallHalfWidth);
    assert(settings.half_height == kSmallHalfHeight);

    Host privileged_host;
    ui::SfcViewState privileged_state;
    ui::WorldViewSettings privileged;
    ui::initialize_view(privileged_state, privileged, privileged_host, 1);
    assert(privileged.half_width == kInfiniteHalfWidth);
    assert(privileged.half_height == kInfiniteHalfHeight);
}

void test_coordinate_display() {
    const ui::WorldViewSettings settings = infinite_world();
    ui::SfcViewState state;
    Host host;
    host.origin_x = 2196;
    host.origin_y = 463;

    // Off: nothing is printed.
    move(state, settings, host, 298, 249, 0);
    assert(host.coordinates.empty());

    state.show_coordinates = true;
    move(state, settings, host, 298, 249, 0);
    move(state, settings, host, 0, 0, 0);
    assert((host.coordinates ==
            std::vector<std::string>{"X: 2494  Y: 712", "X: 2196  Y: 463"}));

    // x wraps once at the world's width (0x20a0 = 8352): just inside, on,
    // and past the edge.  y never wraps.
    host.coordinates.clear();
    host.origin_x = 8000;
    host.origin_y = 1100;
    move(state, settings, host, 351, 0, 0);
    move(state, settings, host, 352, 0, 0);
    move(state, settings, host, 353, 300, 0);
    assert((host.coordinates ==
            std::vector<std::string>{"X: 8351  Y: 1100", "X: 0  Y: 1100",
                                     "X: 1  Y: 1400"}));

    // A point left of or above the client area is printed as it comes.
    host.coordinates.clear();
    host.origin_x = 0;
    host.origin_y = 0;
    move(state, settings, host, -5, -7, 0);
    assert((host.coordinates == std::vector<std::string>{"X: -5  Y: -7"}));

    // The coordinates are printed during a drag as well.
    host.coordinates.clear();
    host.origin_x = 100;
    host.origin_y = 50;
    press(state, host, 300, 200);
    move(state, settings, host, 290, 200);
    assert((host.coordinates == std::vector<std::string>{"X: 390  Y: 250"}));
    assert(host.scrolls.size() == 1);
}

// SFCView::OnKeyDown @00437b30: Ctrl+Delete opens or closes the System
// Information window; Delete alone is the framework's.
void test_system_information_key() {
    constexpr std::uint32_t kControl = 0x11, kDelete = 0x2e;
    Host host;
    ui::SfcViewState state;
    ui::on_key_down(state, host, kDelete, 1, 0);
    assert((host.calls == std::vector<std::string>{"default key"}));
    host.calls.clear();
    host.held_key = kControl;
    ui::on_key_down(state, host, kDelete, 1, 0);
    assert((host.calls == std::vector<std::string>{"system information"}));
}

}  // namespace

int main() {
    test_coordinate_display();
    test_system_information_key();
    test_press_and_release();
    test_first_move_starts_from_the_press();
    test_no_drag_without_the_press();
    test_small_world_edges();
    test_infinite_world_wraps();
    test_initial_world_size();
    test_infinite_world_scroll_bar_stops_at_its_ends();
    test_navigation_mode();
    test_script_camera();
#if defined(LC_COMPAT_RUNTIME)
    creatures1::common::set_compat_fixed(94, false);
    test_move_without_the_button();
    creatures1::common::set_compat_fixed(94, true);
#endif
    test_move_without_the_button();
    std::puts("c1_view_navigation_test: ok");
    return 0;
}
