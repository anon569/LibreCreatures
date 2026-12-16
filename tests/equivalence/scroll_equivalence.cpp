// Function-level equivalence: the world view's scroll bars and its two
// world sizes in CE 10.3 against ui/views.cpp.
//
//   SFCView::OnHScroll @00437320 (WM_HSCROLL)            - on_horizontal_scroll
//   SFCView::OnVScroll @00437400 (WM_VSCROLL)            - on_vertical_scroll
//   SFCView::ToggleInfiniteScrollWorldSize @004374e0     - toggle_infinite_scroll_world_size
//   the scroll half-extents' start (.data @00466474/00466478) - initialize_view
//
// The original keeps the half-extents in two globals; the view is a byte
// block: the window handle (+0x20), the navigation mode (+0x124) and its
// safe frame count (+0x128) and the renderer (+0x14c).  The renderer's
// scroll (00412f30) is a recorder; so are the imports CWnd::GetScrollPos,
// CWnd::SetScrollPos, CWnd::SetScrollRange and InvalidateRect (the main
// toolbar's redraw when the navigation mode changes).  LC's host records the
// same calls.  The renderer's scroll may shorten the deltas (a random limit
// per case, or none); both sides then go on with the shortened ones.
//
// First the start: the globals as the exe's .data holds them, before any
// code runs, against the settings ui::initialize_view gives a player's
// session (privilege level 0; the privileged start is the constructor's own
// branch @004365bf, outside this test).  Then each case: the small or the
// infinite world, a navigation mode (disabled, manual, follow), scroll
// positions near and past the edges, and 12 random operations: a horizontal
// or vertical scroll with any SB_ code (0-8) and a random thumb position, or
// a switch of the world size.  After each, the calls, the half-extents, the
// view's fields and the scroll positions must match.

#include "native_image.hpp"

#include "common/compat.hpp"
#include "ui/views.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

namespace ui = creatures1::ui;

constexpr std::uint32_t kNativeHScroll = 0x00437320, kNativeVScroll = 0x00437400,
                        kNativeToggle = 0x004374e0, kNativeRendererScroll = 0x00412f30;
constexpr std::uint32_t kHalfWidth = 0x00466474, kHalfHeight = 0x00466478, kToolbar = 0x00468d9c;
constexpr std::size_t kWindow = 0x20, kMode = 0x124, kSafeFrames = 0x128, kRenderer = 0x14c;
// The renderer fields the original's switch to manual navigation clears.
constexpr std::size_t kRendererNavigation[] = {0x474, 0x478, 0x47c, 0x480, 0x484, 0x488, 0x48c};

constexpr int kSmallHalfWidth = 400, kSmallHalfHeight = 0xfa;
constexpr int kInfiniteHalfWidth = 0x1050, kInfiniteHalfHeight = 0x4b0;

struct Random {
    std::uint64_t state;
    std::uint32_t next() {
        state ^= state << 13;
        state ^= state >> 7;
        state ^= state << 17;
        return static_cast<std::uint32_t>(state >> 16);
    }
    std::uint32_t below(std::uint32_t n) { return n == 0 ? 0 : next() % n; }
    bool chance(std::uint32_t one_in) { return below(one_in) == 0; }
    int range(int low, int high) {
        return low + static_cast<int>(below(static_cast<std::uint32_t>(high - low + 1)));
    }
};

template <typename T>
T& field(std::uint8_t* block, std::size_t offset) {
    return *reinterpret_cast<T*>(block + offset);
}

// The renderer's scroll limit for the case: 0 is none.
int g_scroll_limit = 0;
void shorten(int& delta) {
    if (g_scroll_limit > 0) {
        if (delta > g_scroll_limit) delta = g_scroll_limit;
        if (delta < -g_scroll_limit) delta = -g_scroll_limit;
    }
}

// ---- the original's side ----
std::vector<std::string> g_native_calls;
int g_native_position[2];
std::uint8_t g_native_view[0x200];
std::uint8_t g_native_renderer[0x500];
std::uint8_t g_native_toolbar[0x40];
const auto kViewWindow = reinterpret_cast<void*>(0x1234);
const auto kToolbarWindow = reinterpret_cast<void*>(0x5678);

void arm_renderer_navigation() {
    for (const std::size_t offset : kRendererNavigation) {
        field<std::int32_t>(g_native_renderer, offset) = 0x5a5a;
    }
}
bool renderer_navigation_cleared() {
    for (const std::size_t offset : kRendererNavigation) {
        if (field<std::int32_t>(g_native_renderer, offset) != 0) return false;
    }
    return true;
}

int __attribute__((thiscall)) native_get_scroll_pos(void*, int bar) {
    return g_native_position[bar == 0 ? 0 : 1];
}
int __attribute__((thiscall)) native_set_scroll_pos(void*, int bar, int position, int redraw) {
    const int axis = bar == 0 ? 0 : 1;
    const int previous = g_native_position[axis];
    g_native_position[axis] = position;
    g_native_calls.push_back("setpos " + std::to_string(axis) + " " + std::to_string(position) +
                             (redraw ? " redraw" : ""));
    return previous;
}
void __attribute__((thiscall)) native_set_scroll_range(void*, int bar, int minimum, int maximum, int redraw) {
    g_native_calls.push_back("range " + std::to_string(bar == 0 ? 0 : 1) + " " + std::to_string(minimum) + " " +
                             std::to_string(maximum) + (redraw ? " redraw" : ""));
}
int __stdcall native_invalidate_rect(void* window, const void* rect, int erase) {
    // The switch to manual navigation clears the renderer's navigation
    // fields just before; LC's host does it in reset_renderer_navigation.
    if (renderer_navigation_cleared()) {
        g_native_calls.push_back("reset");
        arm_renderer_navigation();
    }
    g_native_calls.push_back(window == kToolbarWindow && rect == nullptr && erase == 0
                                 ? "toolbar"
                                 : "invalidate (other)");
    return 1;
}
void __attribute__((thiscall)) native_renderer_scroll(void* renderer, int* delta_x, int* delta_y) {
    g_native_calls.push_back(std::string(renderer == g_native_renderer ? "" : "(other) ") + "scroll " +
                             std::to_string(*delta_x) + " " + std::to_string(*delta_y));
    shorten(*delta_x);
    shorten(*delta_y);
}

// ---- LC's side ----
class Host final : public ui::SfcViewHost {
public:
    std::vector<std::string> calls;
    int position[2] = {0, 0};

    void initialize_view_base() override { calls.push_back("initialize_view_base"); }
    void load_view_settings(ui::WorldViewSettings&, ui::SfcViewState&) override { calls.push_back("load"); }
    void persist_view_settings(const ui::WorldViewSettings&, const ui::SfcViewState&) override {
        unexpected("persist");
    }
    bool read_dword_setting(std::string_view, std::uint32_t&, std::uint32_t) override {
        unexpected("read_dword_setting");
        return false;
    }
    void write_dword_setting(std::string_view, std::uint32_t) override { unexpected("write_dword_setting"); }
    void create_world_renderer(int, int, bool) override { calls.push_back("create_world_renderer"); }
    void destroy_world_renderer() override { unexpected("destroy_world_renderer"); }
    void initialize_classifier_tip() override { unexpected("initialize_classifier_tip"); }
    void destroy_classifier_tip() override { unexpected("destroy_classifier_tip"); }
    void forward_set_focus_message() override { unexpected("set focus"); }
    void forward_kill_focus_message() override { unexpected("kill focus"); }
    void restore_sound_mixer() override { unexpected("restore_sound_mixer"); }
    void suspend_sound_mixer() override { unexpected("suspend_sound_mixer"); }
    int scroll_position(unsigned axis) const override { return position[axis == 0 ? 0 : 1]; }
    bool main_frame_is_active() const override { return true; }
    bool key_is_down(std::uint32_t) const override { return false; }
    void scroll_viewport(int& delta_x, int& delta_y) override {
        calls.push_back("scroll " + std::to_string(delta_x) + " " + std::to_string(delta_y));
        shorten(delta_x);
        shorten(delta_y);
    }
    void reset_renderer_navigation() override { calls.push_back("reset"); }
    bool selected_creature_exists() const override { return true; }
    void set_view_window_class() override { unexpected("set_view_window_class"); }
    void create_classifier_tip_window() override { unexpected("create_classifier_tip_window"); }
    void forward_default_mouse_message(std::uint32_t, int, int) override { calls.push_back("default"); }
    void forward_default_size(unsigned, int, int) override { unexpected("forward_default_size"); }
    void release_mouse_capture() override { calls.push_back("release"); }
    void capture_mouse_for_drag() override { calls.push_back("capture"); }
    void materialize_previous_capture_window() override { calls.push_back("from-handle"); }
    void set_scroll_range(unsigned axis, int minimum, int maximum, bool redraw) override {
        calls.push_back("range " + std::to_string(axis == 0 ? 0 : 1) + " " + std::to_string(minimum) + " " +
                        std::to_string(maximum) + (redraw ? " redraw" : ""));
    }
    void set_scroll_position(unsigned axis, int value, bool redraw) override {
        position[axis == 0 ? 0 : 1] = value;
        calls.push_back("setpos " + std::to_string(axis == 0 ? 0 : 1) + " " + std::to_string(value) +
                        (redraw ? " redraw" : ""));
    }
    void set_default_arrow_cursor() override { calls.push_back("arrow"); }
    void set_coordinate_status(std::string_view) override { unexpected("set_coordinate_status"); }
    int viewport_left() const override { return 0; }
    int viewport_top() const override { return 0; }
    std::size_t non_scenery_object_count() const override { return 0; }
    creatures1::objects::Object* non_scenery_object_at(std::size_t) const override { return nullptr; }
    void report_invalid_non_scenery_object_index() const override {}
    std::size_t scenery_object_count() const override { return 0; }
    creatures1::objects::Object* scenery_object_at(std::size_t) const override { return nullptr; }
    void report_invalid_scenery_object_index() const override {}
    creatures1::objects::Object* pointer_tool() const override { return nullptr; }
    bool point_in_world_rect(const creatures1::world::WorldRect&, int, int) const override { return false; }
    std::string classifier_name(const creatures1::brain::ClassifierId&) const override { return {}; }
    void update_classifier_tip(std::string_view, int, int) override { unexpected("update_classifier_tip"); }
    void clear_classifier_tip_text() override { unexpected("clear_classifier_tip_text"); }
    void update_pointer_tool_unbounded_position_and_redraw() override { calls.push_back("pointer"); }
    void fill_client_background_black(void*) override { unexpected("fill"); }
    void mark_renderer_full_redraw() override { unexpected("mark"); }
    void present_renderer_view(void*) override { unexpected("present"); }
    void resize_renderer_for_viewport(int, int) override { unexpected("resize"); }
    void request_renderer_origin_for_selected_creature() override { unexpected("request origin"); }
    void invalidate_main_toolbar() override { calls.push_back("toolbar"); }
    void open_or_activate_system_information() override { unexpected("system information"); }
    void configure_world_update_timer(std::uint32_t) override { unexpected("timer"); }
    bool has_favourite_place(std::size_t) const override { return false; }
    void request_renderer_origin_for_favourite_place(std::size_t) override { unexpected("favourite"); }
    void generate_profiler_report() override { unexpected("profiler"); }
    void hide_classifier_tip() override { unexpected("hide_classifier_tip"); }
    void clear_coordinate_status() override { unexpected("clear_coordinate_status"); }
    void forward_default_key_down(std::uint32_t, std::uint32_t, std::uint32_t) override {
        unexpected("key down");
    }

private:
    void unexpected(const char* name) { calls.push_back(std::string("unexpected ") + name); }
};

std::string joined(const std::vector<std::string>& calls) {
    std::string text;
    for (const std::string& call : calls) {
        if (!text.empty()) text += ", ";
        text += call;
    }
    return text.empty() ? "(none)" : text;
}

int scroll_start(Random& random, int half) {
    switch (random.below(4)) {
    case 0: return random.range(-3, 3);
    case 1: return half * 2 + random.range(-3, 3);
    default: return random.range(0, half * 2);
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <Creatures.exe> [-cases N] [-seed S]\n", argv[0]);
        return 2;
    }
    long cases = 2000;
    std::uint64_t seed = 0x5c7011u;
    for (int i = 2; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "-cases" && i + 1 < argc) cases = std::atol(argv[++i]);
        else if (arg == "-seed" && i + 1 < argc) seed = std::strtoull(argv[++i], nullptr, 0);
    }

    equivalence::NativeImage image;
    std::string error;
    if (!image.load(argv[1], error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 2;
    }
    const struct { const char* name; void* fn; } imports[] = {
        {"!InvalidateRect", reinterpret_cast<void*>(&native_invalidate_rect)},
        {"!#6853", reinterpret_cast<void*>(&native_get_scroll_pos)},     // CWnd::GetScrollPos
        {"!#13855", reinterpret_cast<void*>(&native_set_scroll_pos)},    // CWnd::SetScrollPos
        {"!#13856", reinterpret_cast<void*>(&native_set_scroll_range)},  // CWnd::SetScrollRange
    };
    for (const auto& import : imports) {
        if (!image.bind_import(import.name, import.fn)) {
            std::fprintf(stderr, "the exe does not import %s\n", import.name + 1);
            return 2;
        }
    }
    image.redirect(kNativeRendererScroll, reinterpret_cast<const void*>(&native_renderer_scroll));

    using Scroll = void(__attribute__((thiscall)) *)(void*, std::uint32_t, int, void*);
    using Toggle = void(__attribute__((thiscall)) *)(void*);
    const auto native_hscroll = image.at<Scroll>(kNativeHScroll);
    const auto native_vscroll = image.at<Scroll>(kNativeVScroll);
    const auto native_toggle = image.at<Toggle>(kNativeToggle);

    // The start, before any of the original's code has run.
    long differing = 0;
    {
        const int native_width = *image.at<std::int32_t*>(kHalfWidth);
        const int native_height = *image.at<std::int32_t*>(kHalfHeight);
        Host host;
        ui::SfcViewState state;
        ui::WorldViewSettings settings;
        ui::initialize_view(state, settings, host, 0);
        const bool same = native_width == settings.half_width && native_height == settings.half_height;
        std::printf("start: native %d x %d, lc %d x %d -> %s\n", native_width, native_height,
                    settings.half_width, settings.half_height, same ? "same" : "differ");
        if (!same) ++differing;
    }

    Random random{seed};
    long differing_cases = 0, operations = 0, horizontal = 0, vertical = 0, toggles = 0, scrolled = 0,
         clamped = 0, switched = 0, infinite_cases = 0,
         differing_at_infinite_horizontal = 0;
    for (long index = 0; index < cases; ++index) {
        const bool infinite = random.chance(2);
        if (infinite) ++infinite_cases;
        const int half_width = infinite ? kInfiniteHalfWidth : kSmallHalfWidth;
        const int half_height = infinite ? kInfiniteHalfHeight : kSmallHalfHeight;
        const auto mode = static_cast<std::uint32_t>(random.below(3));
        const std::uint32_t safe_frames = random.below(5);
        const int start_x = scroll_start(random, half_width), start_y = scroll_start(random, half_height);
        g_scroll_limit = random.chance(3) ? random.range(0, 60) : 0;

        std::memset(g_native_view, 0, sizeof g_native_view);
        std::memset(g_native_renderer, 0, sizeof g_native_renderer);
        std::memset(g_native_toolbar, 0, sizeof g_native_toolbar);
        arm_renderer_navigation();
        field<void*>(g_native_view, kWindow) = kViewWindow;
        field<void*>(g_native_toolbar, kWindow) = kToolbarWindow;
        field<void*>(g_native_view, kRenderer) = g_native_renderer;
        field<std::uint32_t>(g_native_view, kMode) = mode;
        field<std::uint32_t>(g_native_view, kSafeFrames) = safe_frames;
        *image.at<std::int32_t*>(kHalfWidth) = half_width;
        *image.at<std::int32_t*>(kHalfHeight) = half_height;
        *image.at<void**>(kToolbar) = g_native_toolbar;
        g_native_position[0] = start_x;
        g_native_position[1] = start_y;

        ui::SfcViewState state;
        state.viewport_navigation_mode = static_cast<ui::ViewportNavigationMode>(mode);
        state.manual_navigation_safe_frame_count = safe_frames;
        ui::WorldViewSettings settings;
        settings.half_width = half_width;
        settings.half_height = half_height;
        settings.world_update_timer_is_running = true;
        Host host;
        host.position[0] = start_x;
        host.position[1] = start_y;

        std::string mismatch;
        for (int step = 0; step < 12 && mismatch.empty(); ++step, ++operations) {
            const std::uint32_t kind = random.below(12);
            const auto code = static_cast<std::uint32_t>(random.below(9));
            const int thumb = random.chance(4) ? random.range(-20, 20)
                                               : random.range(-20, 2 * kInfiniteHalfWidth + 20);
            char name[48];
            bool infinite_horizontal = false;
            g_native_calls.clear();
            host.calls.clear();
            const std::uint32_t mode_before = field<std::uint32_t>(g_native_view, kMode);
            if (kind == 0) {
                std::snprintf(name, sizeof name, "toggle");
                ++toggles;
                native_toggle(g_native_view);
                ui::toggle_infinite_scroll_world_size(host, settings);
            } else if (kind < 7) {
                std::snprintf(name, sizeof name, "hscroll %u thumb %d", code, thumb);
                ++horizontal;
                infinite_horizontal = settings.half_width == kInfiniteHalfWidth;
                native_hscroll(g_native_view, code, thumb, nullptr);
                ui::on_horizontal_scroll(state, settings, host, code, thumb);
            } else {
                std::snprintf(name, sizeof name, "vscroll %u thumb %d", code, thumb);
                ++vertical;
                native_vscroll(g_native_view, code, thumb, nullptr);
                ui::on_vertical_scroll(state, settings, host, code, thumb);
            }
            for (const std::string& call : g_native_calls) {
                if (call.rfind("scroll", 0) == 0) {
                    ++scrolled;
                    if (g_scroll_limit > 0) ++clamped;
                }
            }
            if (field<std::uint32_t>(g_native_view, kMode) != mode_before) ++switched;

            const int native_width = *image.at<std::int32_t*>(kHalfWidth);
            const int native_height = *image.at<std::int32_t*>(kHalfHeight);
            const bool calls_match = g_native_calls == host.calls;
            const bool fields_match =
                native_width == settings.half_width && native_height == settings.half_height &&
                field<std::uint32_t>(g_native_view, kMode) ==
                    static_cast<std::uint32_t>(state.viewport_navigation_mode) &&
                field<std::uint32_t>(g_native_view, kSafeFrames) == state.manual_navigation_safe_frame_count &&
                g_native_position[0] == host.position[0] && g_native_position[1] == host.position[1];
            if (!calls_match || !fields_match) {
                char text[1024];
                std::snprintf(text, sizeof text,
                              "step %d %s (%s world at the start, limit %d)\n  native: %s; half %d x %d mode %u "
                              "pos %d,%d\n  lc:     %s; half %d x %d mode %u pos %d,%d",
                              step, name, infinite ? "infinite" : "small", g_scroll_limit,
                              joined(g_native_calls).c_str(), native_width, native_height,
                              field<std::uint32_t>(g_native_view, kMode), g_native_position[0],
                              g_native_position[1], joined(host.calls).c_str(), settings.half_width,
                              settings.half_height, static_cast<std::uint32_t>(state.viewport_navigation_mode),
                              host.position[0], host.position[1]);
                mismatch = text;
                if (infinite_horizontal) ++differing_at_infinite_horizontal;
            }
        }
        if (!mismatch.empty() && ++differing_cases <= 10) std::printf("case %ld: %s\n", index, mismatch.c_str());
        else if (!mismatch.empty()) std::printf("case %ld\n", index);
    }
    differing += differing_cases;
    std::printf("covered: %ld cases (%ld starting in the infinite world), %ld operations: %ld horizontal, "
                "%ld vertical, %ld world size switches; %ld scrolls (%ld with a scroll limit), %ld switches "
                "to manual navigation\n",
                cases, infinite_cases, operations, horizontal, vertical, toggles, scrolled, clamped, switched);
    std::printf("%ld cases: %ld differ (%ld first at a horizontal scroll in the infinite world) -> %s\n",
                cases, differing_cases, differing_at_infinite_horizontal, differing == 0 ? "OK" : "FAILED");
    return differing == 0 ? 0 : 1;
}
