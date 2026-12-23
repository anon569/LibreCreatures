// Function-level equivalence: the world view's middle-button drag and
// coordinate display of CE 10.3 against ui/views.cpp.
//
//   SFCView::OnBeginDragResize @00436ad0 (WM_MBUTTONDOWN) - begin_drag_resize
//   SFCView @00436b10 (WM_MBUTTONUP)                     - on_mouse_button_release
//   SFCView::OnMouseMove @00436b30 (WM_MOUSEMOVE)        - on_mouse_move
//
// The original's view is a byte block: the window handle (+0x20), the mouse
// position (+0x88, +0x8c), the coordinate and classifier display switches
// (+0x90, +0x91; the classifier display is off here), the navigation mode
// (+0x124) and its safe frame count (+0x128), the renderer (+0x14c) with its
// viewport origin (+0x4, +0x8), the drag flag (+0x158) and the drag
// reference (+0x15c, +0x160).  The renderer's scroll (00412f30)
// and the pointer tool's position update (00427fd0) are recorders; so are
// the imports SetCapture, ReleaseCapture, CWnd::FromHandle, CWnd::Default,
// CWnd::GetScrollPos, CWnd::SetScrollPos, InvalidateRect, LoadCursorA and
// SetCursor.  The coordinate display formats "X: %d  Y: %d" into a CString
// (constructor, Format and destructor stand in for MFC's, Format through
// vsnprintf with the original's format string) and hands it to the status
// bar (0x468d74) with CStatusBar::SetPaneText, a recorder.  LC's host records
// the same calls.  The renderer's scroll may
// shorten the deltas (a random limit per case, or none); both sides then
// go on with the shortened ones.
//
// Each case: the small or the infinite world, the world timer running or
// stopped (0x468d98 is 1 while it is stopped; the view then sets the arrow
// cursor), the coordinate display on or off, a viewport origin anywhere in
// the world or near its right edge, a navigation mode (disabled, manual, follow), scroll positions near
// and past the edges, and sometimes a drag already active with a random
// reference.  Then 12 random operations: a middle press, a middle release,
// or a mouse move near the last point with random button flags (the middle
// button usually held).  After each, the calls, the view's fields and the
// scroll positions must match.
//
// Row 94 ends the drag at a move without the middle button.  LC as shipped
// and the rows build (native with row 94 fixed) report how many differing
// cases first differ at such a move; run_view.sh checks that they differ
// on the same cases.
//
// Then the camera commands of CAOS, on the same view:
//
//   Macro::ExecuteSystemCAOSCommand @0041cd30, `cmra` and `camt`
//       - Macro::execute_system_caos_command
//
// The original's Macro is a byte block with the script text (+0xc start,
// +0x10 cursor, +0x14 length) and TARG (+0xa8); the target's position comes
// from its vtable (+0x78, +0x7c).  The renderer's SetViewportOrigin
// (00413810) is a recorder.  The original's `camt` computes the origin
// inline and LC's does in the renderer, which is not under test here, so
// for `camt` the test compares that the view is placed, not where.  Each
// case picks a navigation mode and a safe frame count and runs `cmra` with
// random operands, `camt` with a target in or outside the world, or `camt`
// without one.

#include "native_image.hpp"

#include "../script_camera_hosts.hpp"
#include "common/compat.hpp"
#include "ui/views.hpp"

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

namespace ui = creatures1::ui;

constexpr std::uint32_t kNativeBeginDrag = 0x00436ad0, kNativeEndDrag = 0x00436b10,
                        kNativeMouseMove = 0x00436b30, kNativeRendererScroll = 0x00412f30,
                        kNativePointerUpdate = 0x00427fd0;
// Import slots of the coordinate display: CString's constructor, Format and
// destructor, and CStatusBar::SetPaneText.
constexpr std::uint32_t kCStringConstruct = 0x00450d1c, kCStringFormat = 0x00450a78,
                        kCStringDestruct = 0x00450d20, kSetPaneText = 0x00450954;
constexpr std::uint32_t kTimerStopped = 0x00468d98, kHalfWidth = 0x00466474,
                        kHalfHeight = 0x00466478, kToolbar = 0x00468d9c,
                        kPointerTool = 0x00467dbc, kStatusBar = 0x00468d74;
constexpr std::size_t kWindow = 0x20, kMouseX = 0x88, kMouseY = 0x8c, kShowCoordinates = 0x90,
                      kShowClassifiers = 0x91, kMode = 0x124, kSafeFrames = 0x128,
                      kRenderer = 0x14c, kRendererLeft = 0x4, kRendererTop = 0x8, kDragActive = 0x158, kReferenceX = 0x15c,
                      kReferenceY = 0x160;
// The renderer fields the original's switch to manual navigation clears.
constexpr std::size_t kRendererNavigation[] = {0x474, 0x478, 0x47c, 0x480, 0x484, 0x488, 0x48c};

constexpr int kSmallHalfWidth = 400, kSmallHalfHeight = 0xfa;
constexpr int kInfiniteHalfWidth = 0x1050, kInfiniteHalfHeight = 0x4b0;
constexpr std::uint32_t kMiddleButton = 0x10;  // MK_MBUTTON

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
std::uint8_t g_native_pointer[0x40];
std::uint8_t g_native_status_bar[0x40];
std::vector<std::string> g_native_strings;  // the CStrings' text
const auto kViewWindow = reinterpret_cast<void*>(0x1234);
const auto kToolbarWindow = reinterpret_cast<void*>(0x5678);
const auto kPreviousCapture = reinterpret_cast<void*>(0x9abc);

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

void* __stdcall native_set_capture(void* window) {
    g_native_calls.push_back(window == kViewWindow ? "capture" : "capture (other window)");
    return kPreviousCapture;
}
int __stdcall native_release_capture() {
    g_native_calls.push_back("release");
    return 1;
}
void* __stdcall native_from_handle(void* window) {
    g_native_calls.push_back(window == kPreviousCapture ? "from-handle" : "from-handle (other)");
    return nullptr;
}
long __attribute__((thiscall)) native_default(void* view) {
    g_native_calls.push_back(view == g_native_view ? "default" : "default (other)");
    return 0;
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
void* __stdcall native_load_cursor(void*, const char* name) {
    return reinterpret_cast<std::uintptr_t>(name) == 0x7f00 ? reinterpret_cast<void*>(0x7f00) : nullptr;
}
void* __stdcall native_set_cursor(void* cursor) {
    g_native_calls.push_back(cursor == reinterpret_cast<void*>(0x7f00) ? "arrow" : "cursor (other)");
    return nullptr;
}
void __attribute__((thiscall)) native_renderer_scroll(void* renderer, int* delta_x, int* delta_y) {
    g_native_calls.push_back(std::string(renderer == g_native_renderer ? "" : "(other) ") + "scroll " +
                             std::to_string(*delta_x) + " " + std::to_string(*delta_y));
    shorten(*delta_x);
    shorten(*delta_y);
}
void __attribute__((thiscall)) native_pointer_update(void* tool) {
    g_native_calls.push_back(tool == g_native_pointer ? "pointer" : "pointer (other)");
}
// A CString is a pointer to its text.
void* __attribute__((thiscall)) native_cstring_construct(void* self) {
    *static_cast<const char**>(self) = "";
    return self;
}
void __attribute__((thiscall)) native_cstring_destruct(void*) {}
void __cdecl native_cstring_format(void* self, const char* format, ...) {
    char text[256];
    va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(text, sizeof text, format, arguments);
    va_end(arguments);
    g_native_strings.emplace_back(text);
    *static_cast<const char**>(self) = g_native_strings.back().c_str();
}
void __attribute__((thiscall)) native_set_pane_text(void* bar, int pane, const char* text, int update) {
    g_native_calls.push_back(std::string(bar == g_native_status_bar ? "" : "(other) ") + "status " +
                             std::to_string(pane) + " " + text + (update ? " update" : ""));
}

// The camera commands of CAOS.
constexpr std::uint32_t kNativeSystemCommand = 0x0041cd30, kNativeSetViewportOrigin = 0x00413810,
                        kView = 0x00468d84;
struct NativeRect {
    std::int32_t left, top, right, bottom;
};
int __stdcall native_pt_in_rect(const NativeRect* rect, int x, int y) {
    return x >= rect->left && x < rect->right && y >= rect->top && y < rect->bottom;
}
bool g_origin_as_target = false;  // `camt`: record that the view is placed
void __attribute__((thiscall)) native_set_viewport_origin(void* renderer, int x, int y) {
    const std::string other = renderer == g_native_renderer ? "" : "(other) ";
    g_native_calls.push_back(other + (g_origin_as_target
                                          ? std::string("target")
                                          : "origin " + std::to_string(x) + " " + std::to_string(y)));
}
int g_target_x = 0, g_target_y = 0;
int __attribute__((thiscall)) native_target_x(void*) { return g_target_x; }
int __attribute__((thiscall)) native_target_y(void*) { return g_target_y; }

// ---- LC's side ----
class Host final : public ui::SfcViewHost {
public:
    std::vector<std::string> calls;
    int position[2] = {0, 0};
    int origin_x = 0, origin_y = 0;

    void initialize_view_base() override { unexpected("initialize_view_base"); }
    void load_view_settings(ui::WorldViewSettings&, ui::SfcViewState&) override { unexpected("load"); }
    void persist_view_settings(const ui::WorldViewSettings&, const ui::SfcViewState&) override {
        unexpected("persist");
    }
    bool read_dword_setting(std::string_view, std::uint32_t&, std::uint32_t) override {
        unexpected("read_dword_setting");
        return false;
    }
    void write_dword_setting(std::string_view, std::uint32_t) override { unexpected("write_dword_setting"); }
    void create_world_renderer(int, int, bool) override { unexpected("create_world_renderer"); }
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
    void set_scroll_range(unsigned, int, int, bool) override { unexpected("set_scroll_range"); }
    void set_scroll_position(unsigned axis, int value, bool redraw) override {
        position[axis == 0 ? 0 : 1] = value;
        calls.push_back("setpos " + std::to_string(axis == 0 ? 0 : 1) + " " + std::to_string(value) +
                        (redraw ? " redraw" : ""));
    }
    void set_default_arrow_cursor() override { calls.push_back("arrow"); }
    // C1MainFrame::set_coordinate_status: SetPaneText(0, text), which updates.
    void set_coordinate_status(std::string_view text) override {
        calls.push_back("status 0 " + std::string(text) + " update");
    }
    int viewport_left() const override { return origin_x; }
    int viewport_top() const override { return origin_y; }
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

// The camera commands; the number of differing cases.
long compare_script_camera(const equivalence::NativeImage& image, long cases, std::uint64_t seed) {
    using SystemCommand = void(__attribute__((thiscall)) *)(void*);
    const auto native_command = image.at<SystemCommand>(kNativeSystemCommand);
    void* target_vtable[0x80 / 4] = {};
    target_vtable[0x78 / 4] = reinterpret_cast<void*>(&native_target_x);
    target_vtable[0x7c / 4] = reinterpret_cast<void*>(&native_target_y);
    void* native_target[4] = {target_vtable};

    Random random{seed};
    long differing = 0, placed = 0, targets = 0, outside = 0, untargeted = 0, switched = 0;
    for (long index = 0; index < cases; ++index) {
        const std::uint32_t mode = random.below(3), safe_frames = random.below(5);
        std::memset(g_native_view, 0, sizeof g_native_view);
        std::memset(g_native_renderer, 0, sizeof g_native_renderer);
        std::memset(g_native_toolbar, 0, sizeof g_native_toolbar);
        arm_renderer_navigation();
        field<void*>(g_native_toolbar, kWindow) = kToolbarWindow;
        field<void*>(g_native_view, kRenderer) = g_native_renderer;
        field<std::uint32_t>(g_native_view, kMode) = mode;
        field<std::uint32_t>(g_native_view, kSafeFrames) = safe_frames;
        *image.at<void**>(kToolbar) = g_native_toolbar;
        *image.at<void**>(kView) = g_native_view;

        std::string text = "camt";
        bool has_target = false, target_in_world = true;
        if (random.chance(2)) {
            text = "cmra " + std::to_string(random.range(-500, 9000)) + " " + std::to_string(random.range(-500, 1500));
            ++placed;
        } else if (!random.chance(4)) {
            has_target = true;
            g_target_x = random.range(-200, 8600);
            g_target_y = random.range(-200, 1400);
            target_in_world = g_target_x >= 0 && g_target_x < 0x20a0 && g_target_y >= 0 && g_target_y < 0x4b0;
            ++(target_in_world ? targets : outside);
        } else {
            ++untargeted;
        }

        std::string script = text + ",endm";
        std::vector<std::uint8_t> macro(0x400, 0);
        field<char*>(macro.data(), 0xc) = script.data();
        field<char*>(macro.data(), 0x10) = script.data();
        field<std::int32_t>(macro.data(), 0x14) = static_cast<std::int32_t>(script.size());
        field<void*>(macro.data(), 0xa8) = has_target ? native_target : nullptr;
        g_native_calls.clear();
        g_origin_as_target = text == "camt";
        native_command(macro.data());

        ui::SfcViewState state;
        state.viewport_navigation_mode = static_cast<ui::ViewportNavigationMode>(mode);
        state.manual_navigation_safe_frame_count = safe_frames;
        Host host;
        creatures1::objects::Object target;
        script_camera::run_system_command(text, has_target ? &target : nullptr, state, host, host.calls);
        // The original returns before the origin call without a target or
        // with one outside the world; LC's host is told and decides there.
        if (text == "camt" && !(has_target && target_in_world) && !host.calls.empty()) host.calls.pop_back();

        if (field<std::uint32_t>(g_native_view, kMode) != mode) ++switched;
        if (g_native_calls != host.calls ||
            field<std::uint32_t>(g_native_view, kMode) !=
                static_cast<std::uint32_t>(state.viewport_navigation_mode) ||
            field<std::uint32_t>(g_native_view, kSafeFrames) != state.manual_navigation_safe_frame_count) {
            if (++differing <= 10) {
                std::printf("script camera case %ld (%s, mode %u)\n  native: %s; mode %u\n  lc:     %s; mode %u\n",
                            index, text.c_str(), static_cast<unsigned>(mode), joined(g_native_calls).c_str(),
                            static_cast<unsigned>(field<std::uint32_t>(g_native_view, kMode)),
                            joined(host.calls).c_str(), static_cast<unsigned>(state.viewport_navigation_mode));
            }
        }
    }
    std::printf("script camera: %ld cases (%ld cmra, %ld camt in the world, %ld outside it, %ld without a target; "
                "%ld switches to manual navigation): %ld differ -> %s\n",
                cases, placed, targets, outside, untargeted, switched, differing, differing == 0 ? "OK" : "FAILED");
    return differing;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <Creatures.exe> [-cases N] [-seed S]\n", argv[0]);
        return 2;
    }
    long cases = 2000;
    std::uint64_t seed = 0x5fc71e3u;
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
        {"!SetCapture", reinterpret_cast<void*>(&native_set_capture)},
        {"!ReleaseCapture", reinterpret_cast<void*>(&native_release_capture)},
        {"!InvalidateRect", reinterpret_cast<void*>(&native_invalidate_rect)},
        {"!LoadCursorA", reinterpret_cast<void*>(&native_load_cursor)},
        {"!SetCursor", reinterpret_cast<void*>(&native_set_cursor)},
        {"!PtInRect", reinterpret_cast<void*>(&native_pt_in_rect)},
        {"!#4870", reinterpret_cast<void*>(&native_from_handle)},       // CWnd::FromHandle
        {"!#3825", reinterpret_cast<void*>(&native_default)},           // CWnd::Default
        {"!#6853", reinterpret_cast<void*>(&native_get_scroll_pos)},    // CWnd::GetScrollPos
        {"!#13855", reinterpret_cast<void*>(&native_set_scroll_pos)},   // CWnd::SetScrollPos
    };
    for (const auto& import : imports) {
        if (!image.bind_import(import.name, import.fn)) {
            std::fprintf(stderr, "the exe does not import %s\n", import.name + 1);
            return 2;
        }
    }
    image.redirect(kNativeRendererScroll, reinterpret_cast<const void*>(&native_renderer_scroll));
    image.redirect(kNativePointerUpdate, reinterpret_cast<const void*>(&native_pointer_update));
    *image.at<void**>(kCStringConstruct) = reinterpret_cast<void*>(&native_cstring_construct);
    *image.at<void**>(kCStringFormat) = reinterpret_cast<void*>(&native_cstring_format);
    *image.at<void**>(kCStringDestruct) = reinterpret_cast<void*>(&native_cstring_destruct);
    *image.at<void**>(kSetPaneText) = reinterpret_cast<void*>(&native_set_pane_text);
    *image.at<void**>(kStatusBar) = g_native_status_bar;

    image.redirect(kNativeSetViewportOrigin, reinterpret_cast<const void*>(&native_set_viewport_origin));

    using Handler = void(__attribute__((thiscall)) *)(void*, std::uint32_t, int, int);
    const auto native_begin = image.at<Handler>(kNativeBeginDrag);
    const auto native_end = image.at<Handler>(kNativeEndDrag);
    const auto native_move = image.at<Handler>(kNativeMouseMove);

    Random random{seed};
    long differing = 0, differing_at_row94_move = 0, operations = 0, presses = 0, releases = 0, moves = 0,
         moves_dragging = 0, moves_without_middle = 0, scrolled = 0, clamped = 0, switched = 0,
         coordinate_moves = 0, wrapped_moves = 0;
    for (long index = 0; index < cases; ++index) {
        const bool infinite = random.chance(2);
        const int half_width = infinite ? kInfiniteHalfWidth : kSmallHalfWidth;
        const int half_height = infinite ? kInfiniteHalfHeight : kSmallHalfHeight;
        const bool timer_running = !random.chance(8);
        const auto mode = static_cast<std::uint32_t>(random.below(3));
        const std::uint32_t safe_frames = random.below(5);
        const bool active = random.chance(4);
        const int reference_x = random.range(-50, 900), reference_y = random.range(-50, 500);
        const int start_x = scroll_start(random, half_width), start_y = scroll_start(random, half_height);
        g_scroll_limit = random.chance(3) ? random.range(0, 60) : 0;
        const bool show_coordinates = random.chance(2);
        // The renderer keeps its origin inside the world; near the right
        // edge, the client point can pass it.
        const int origin_x = random.chance(3) ? random.range(0x20a0 - 900, 0x20a0 - 1)
                                              : random.range(0, 0x20a0 - 1);
        const int origin_y = random.range(0, 1200);
        g_native_strings.clear();
        g_native_strings.reserve(64);

        std::memset(g_native_view, 0, sizeof g_native_view);
        std::memset(g_native_renderer, 0, sizeof g_native_renderer);
        std::memset(g_native_toolbar, 0, sizeof g_native_toolbar);
        arm_renderer_navigation();
        field<void*>(g_native_view, kWindow) = kViewWindow;
        field<void*>(g_native_toolbar, kWindow) = kToolbarWindow;
        field<std::uint8_t>(g_native_view, kShowCoordinates) = show_coordinates ? 1 : 0;
        field<std::uint8_t>(g_native_view, kShowClassifiers) = 0;
        field<void*>(g_native_view, kRenderer) = g_native_renderer;
        field<std::int32_t>(g_native_renderer, kRendererLeft) = origin_x;
        field<std::int32_t>(g_native_renderer, kRendererTop) = origin_y;
        field<std::uint32_t>(g_native_view, kMode) = mode;
        field<std::uint32_t>(g_native_view, kSafeFrames) = safe_frames;
        field<std::int32_t>(g_native_view, kDragActive) = active ? 1 : 0;
        field<std::int32_t>(g_native_view, kReferenceX) = reference_x;
        field<std::int32_t>(g_native_view, kReferenceY) = reference_y;
        *image.at<std::int32_t*>(kTimerStopped) = timer_running ? 0 : 1;
        *image.at<std::int32_t*>(kHalfWidth) = half_width;
        *image.at<std::int32_t*>(kHalfHeight) = half_height;
        *image.at<void**>(kToolbar) = g_native_toolbar;
        *image.at<void**>(kPointerTool) = g_native_pointer;
        g_native_position[0] = start_x;
        g_native_position[1] = start_y;

        ui::SfcViewState state;
        state.show_coordinates = show_coordinates;
        state.viewport_navigation_mode = static_cast<ui::ViewportNavigationMode>(mode);
        state.manual_navigation_safe_frame_count = safe_frames;
        state.viewport_navigation_active = active;
        state.viewport_navigation_target_client_x = reference_x;
        state.viewport_navigation_target_client_y = reference_y;
        ui::WorldViewSettings settings;
        settings.half_width = half_width;
        settings.half_height = half_height;
        settings.world_update_timer_is_running = timer_running;
        Host host;
        host.position[0] = start_x;
        host.position[1] = start_y;
        host.origin_x = origin_x;
        host.origin_y = origin_y;

        std::string mismatch;
        int x = random.range(0, 640), y = random.range(0, 360);
        for (int step = 0; step < 12 && mismatch.empty(); ++step, ++operations) {
            const std::uint32_t kind = random.below(20);
            if (random.chance(6)) {
                x = random.range(-50, 900);
                y = random.range(-50, 500);
            } else {
                x += random.range(-80, 80);
                y += random.range(-60, 60);
            }
            std::uint32_t flags = random.below(0x10);  // left, right, shift, control
            const char* name;
            bool row94_move = false;  // a move without the middle button during a drag
            g_native_calls.clear();
            host.calls.clear();
            const std::uint32_t mode_before = field<std::uint32_t>(g_native_view, kMode);
            if (kind < 4) {
                name = "press";
                flags |= kMiddleButton;
                ++presses;
                native_begin(g_native_view, flags, x, y);
                ui::begin_drag_resize(state, host, flags, x, y);
            } else if (kind < 7) {
                name = "release";
                ++releases;
                native_end(g_native_view, flags, x, y);
                ui::on_mouse_button_release(state, host, flags, x, y);
            } else {
                name = "move";
                if (!random.chance(5)) flags |= kMiddleButton;
                ++moves;
                if (field<std::int32_t>(g_native_view, kDragActive) != 0) {
                    ++moves_dragging;
                    if ((flags & kMiddleButton) == 0) {
                        ++moves_without_middle;
                        row94_move = true;
                    }
                }
                if (show_coordinates) {
                    ++coordinate_moves;
                    if (origin_x + x >= 0x20a0) ++wrapped_moves;
                }
                native_move(g_native_view, flags, x, y);
                ui::on_mouse_move(state, settings, host, flags, x, y);
            }
            for (const std::string& call : g_native_calls) {
                if (call.rfind("scroll", 0) == 0) {
                    ++scrolled;
                    if (g_scroll_limit > 0) ++clamped;
                }
            }
            if (field<std::uint32_t>(g_native_view, kMode) != mode_before) ++switched;

            const bool calls_match = g_native_calls == host.calls;
            const bool fields_match =
                (field<std::int32_t>(g_native_view, kDragActive) != 0) == state.viewport_navigation_active &&
                field<std::int32_t>(g_native_view, kReferenceX) == state.viewport_navigation_target_client_x &&
                field<std::int32_t>(g_native_view, kReferenceY) == state.viewport_navigation_target_client_y &&
                field<std::int32_t>(g_native_view, kMouseX) == state.mouse_client_x &&
                field<std::int32_t>(g_native_view, kMouseY) == state.mouse_client_y &&
                field<std::uint32_t>(g_native_view, kMode) ==
                    static_cast<std::uint32_t>(state.viewport_navigation_mode) &&
                field<std::uint32_t>(g_native_view, kSafeFrames) == state.manual_navigation_safe_frame_count &&
                g_native_position[0] == host.position[0] && g_native_position[1] == host.position[1];
            if (!calls_match || !fields_match) {
                char text[1024];
                std::snprintf(text, sizeof text,
                              "step %d %s flags %#x at %d,%d (%s world, limit %d)\n  native: %s; drag %d ref %d,%d "
                              "mode %u pos %d,%d\n  lc:     %s; drag %d ref %d,%d mode %u pos %d,%d",
                              step, name, flags, x, y, infinite ? "infinite" : "small", g_scroll_limit,
                              joined(g_native_calls).c_str(), field<std::int32_t>(g_native_view, kDragActive),
                              field<std::int32_t>(g_native_view, kReferenceX),
                              field<std::int32_t>(g_native_view, kReferenceY),
                              field<std::uint32_t>(g_native_view, kMode), g_native_position[0],
                              g_native_position[1], joined(host.calls).c_str(),
                              state.viewport_navigation_active ? 1 : 0, state.viewport_navigation_target_client_x,
                              state.viewport_navigation_target_client_y,
                              static_cast<std::uint32_t>(state.viewport_navigation_mode), host.position[0],
                              host.position[1]);
                mismatch = text;
                if (row94_move) ++differing_at_row94_move;
            }
        }
        if (!mismatch.empty() && ++differing <= 10) std::printf("case %ld: %s\n", index, mismatch.c_str());
        else if (!mismatch.empty()) std::printf("case %ld\n", index);
    }
    const bool camera_matches = compare_script_camera(image, cases, seed) == 0;
    std::printf("covered: %ld operations: %ld presses, %ld releases, %ld moves (%ld during a drag, %ld of them "
                "without the middle button, %ld with the coordinates shown, %ld of them past the world's right edge); "
                "%ld scrolls (%ld with a scroll limit), %ld switches to manual navigation\n",
                operations, presses, releases, moves, moves_dragging, moves_without_middle, coordinate_moves,
                wrapped_moves, scrolled, clamped, switched);
#if defined(LC_NATIVE_MODE) && !defined(EQUIVALENCE_EXPECT)
    std::printf("%ld cases: %ld differ -> %s\n", cases, differing, differing == 0 ? "OK" : "FAILED");
    return differing == 0 && camera_matches ? 0 : 1;
#else
    std::printf("%ld cases: %ld differ, %ld of them first at a move without the middle button during a drag\n",
                cases, differing, differing_at_row94_move);
    return camera_matches ? 0 : 1;
#endif
}
