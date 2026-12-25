// Function-level equivalence: what shows the selected creature, CE 10.3
// against application/application.cpp.
//
//   selection_equivalence.exe <Creatures.exe> [cases] [seed]
//
//   SetSelectedCreature @00433850                    - apply_selected_creature
//   Macro::ExecuteDDECommand @0041bcb0, `putb data`  - write_creature_history
//
// The original's functions run with the ones they call:
// UpdateMainWindowTitleForSelectedCreature @00422720,
// CEyeView::UpdateWindowTitleForSelectedCreature @004172f0,
// ReturnViewportNavigationToSelectedCreature @00437910 and, for the command,
// the macro's text and token readers.  LC's host runs ui/main_window.cpp,
// ui/eye_view.cpp and ui/views.cpp for the same three, as the game's document
// does.  Recorders on the original's side: the kits' broadcast @004449e0, the
// renderer's origin request @004132a0, the status bar @004166c0, the
// Creatures menu @00422250, the Creature's view's deleting destructor, and
// the imports CWnd::SetWindowTextA, CWnd::SetScrollRange, CWnd::SetScrollPos
// and InvalidateRect; LC's host records the same calls.  CString is stood in
// for by a pointer to the text.
//
// Each case has two creatures, sometimes dead, one of them or nobody
// selected, the Creature's view open or not, one of the three navigation
// modes and a small or an infinite world.  First one of the creatures or
// nobody is selected, with or without the camera; then a creature is named
// with a history text of up to twelve fields.  A text over 255 characters is
// cut by the command's reader and a name over 24 ends the original, so
// neither is generated.  After each step the calls must be the same and in
// the same order, and so must the selection, the navigation mode, the
// Creature's view and the position it follows, the ten history fields, the
// learned word and the number of rand calls.
#include "native_image.hpp"

#include "application/application.hpp"
#include "creatures/creature.hpp"
#include "ui/eye_view.hpp"
#include "ui/main_window.hpp"
#include "ui/views.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <string>
#include <vector>

namespace creatures1::creatures {
// Declared a friend in creature.hpp: the death byte.
class CreatureTestAccess {
public:
    static std::uint8_t& death_state(Creature& c) { return c.death_state_; }
};
}  // namespace creatures1::creatures

namespace {

namespace app = creatures1::application;
namespace creatures = creatures1::creatures;
namespace ui = creatures1::ui;

constexpr std::uint32_t kNativeSetSelected = 0x00433850, kNativeDdeCommand = 0x0041bcb0,
                        kNativeBroadcast = 0x004449e0, kNativeRequestOrigin = 0x004132a0,
                        kNativeRefreshPanes = 0x004166c0, kNativeRebuildMenu = 0x00422250;
// The original's globals.
constexpr std::uint32_t kSelected = 0x00468d6c, kStatusBar = 0x00468d74, kView = 0x00468d84,
                        kEyeView = 0x00468d88, kMainWindow = 0x00468d8c, kToolbar = 0x00468d9c,
                        kHalfWidth = 0x00466474, kHalfHeight = 0x00466478;
// Import slots: CString's members and CWnd's, by address as MFC exports them
// by ordinal.
constexpr std::uint32_t kCStringFromText = 0x00450d08, kCStringEmpty = 0x00450d1c,
                        kCStringDestruct = 0x00450d20, kCStringAppend = 0x004509ec,
                        kCStringAssign = 0x00450c70, kCStringGetBuffer = 0x00450c6c,
                        kCStringLoad = 0x00450c68, kSetWindowText = 0x00450a80;
// A creature's fields.
constexpr std::size_t kCreatureSize = 0x2d00, kClassifier = 0x4, kHistory = 0x810, kName = 0x814,
                      kWord = 0xee4, kResponse = 0xefd, kReinforcement = 0xf18, kDeathState = 0x2ccc;
constexpr std::size_t kWindow = 0x20, kMode = 0x124, kRenderer = 0x14c, kEyeFollow = 0x84;
constexpr std::uint32_t kEyeViewTitle = 0xef26;
constexpr std::size_t kNameSlot = 0x10, kWordBytes = creatures::kLearnedWordTextCapacity;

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
};

template <typename T>
T& field(std::uint8_t* block, std::size_t offset) {
    return *reinterpret_cast<T*>(block + offset);
}

using Calls = std::vector<std::string>;

std::string scroll_call(const char* what, int axis, int first, int second, int redraw) {
    return std::string(what) + " " + std::to_string(axis) + " " + std::to_string(first) + " " +
           std::to_string(second) + (redraw != 0 ? " redraw" : "");
}

// ---- the original's side ----
Calls g_native_calls;
int g_native_draws = 0;
std::uint8_t g_native_creatures[2][kCreatureSize];
std::uint8_t g_native_view[0x200], g_native_renderer[0x40], g_native_eye[0x100], g_native_main[0x100],
    g_native_toolbar[0x40], g_native_status_bar[0x40];
const auto kToolbarWindow = reinterpret_cast<void*>(0x5678);
std::deque<std::string> g_texts;  // the CStrings' texts

void set_text(void* cstring, std::string text) {
    g_texts.push_back(std::move(text));
    *static_cast<const char**>(cstring) = g_texts.back().c_str();
}

void* __attribute__((thiscall)) native_cstring_from_text(void* self, const char* text) {
    set_text(self, text);
    return self;
}
void* __attribute__((thiscall)) native_cstring_empty(void* self) {
    set_text(self, "");
    return self;
}
void __attribute__((thiscall)) native_cstring_destruct(void*) {}
void* __attribute__((thiscall)) native_cstring_append(void* self, const char* text) {
    set_text(self, *static_cast<const char**>(self) + std::string(text));
    return self;
}
void* __attribute__((thiscall)) native_cstring_assign(void* self, const char* text) {
    set_text(self, text);
    return self;
}
char* __attribute__((thiscall)) native_cstring_get_buffer(void* self, int) {
    return *static_cast<char**>(self);
}
int __attribute__((thiscall)) native_cstring_load(void* self, std::uint32_t id) {
    set_text(self, id == kEyeViewTitle ? "Creature's View" : "(another string)");
    return 1;
}
int __cdecl native_strcpy_s(char* destination, std::size_t capacity, const char* source) {
    if (std::strlen(source) >= capacity) {
        std::fprintf(stderr, "a text too long for strcpy_s was generated\n");
        std::exit(5);
    }
    std::strcpy(destination, source);
    return 0;
}
char* __cdecl native_strchr(char* text, int character) { return std::strchr(text, character); }
int __cdecl native_rand() {
    ++g_native_draws;
    return 0x1234;
}

void __attribute__((thiscall)) native_set_window_text(void* window, const char* text) {
    const char* const which = window == g_native_main  ? "title "
                              : window == g_native_eye ? "eye view title "
                                                       : "another window's title ";
    g_native_calls.push_back(which + std::string(text));
}
void __attribute__((thiscall)) native_set_scroll_range(void* view, int bar, int low, int high, int redraw) {
    g_native_calls.push_back(scroll_call(view == g_native_view ? "range" : "(other) range", bar, low, high, redraw));
}
int __attribute__((thiscall)) native_set_scroll_pos(void* view, int bar, int position, int redraw) {
    g_native_calls.push_back(
        scroll_call(view == g_native_view ? "position" : "(other) position", bar, position, 0, redraw));
    return 0;
}
int __stdcall native_invalidate_rect(void* window, const void* rect, int erase) {
    g_native_calls.push_back(window == kToolbarWindow && rect == nullptr && erase == 0 ? "toolbar"
                                                                                      : "another window");
    return 1;
}
void __attribute__((fastcall)) native_broadcast(void*, std::uint8_t state) {
    g_native_calls.push_back("kits " + std::to_string(state));
}
void __attribute__((thiscall)) native_request_origin(void* renderer) {
    g_native_calls.push_back(renderer == g_native_renderer ? "origin" : "(other) origin");
}
void __attribute__((thiscall)) native_refresh_panes(void* bar) {
    g_native_calls.push_back(bar == g_native_status_bar ? "status bar" : "(other) status bar");
}
void __attribute__((thiscall)) native_delete_eye_view(void* eye, int flags) {
    g_native_calls.push_back(eye == g_native_eye && flags == 1 ? "close eye view" : "(other) delete");
}
// The menu lists the names: which ones it would show now.
void native_rebuild_menu() {
    g_native_calls.push_back(std::string("menu ") + field<const char*>(g_native_creatures[0], kName) + " " +
                             field<const char*>(g_native_creatures[1], kName));
}

// ---- LC's side ----
int g_lc_draws = 0;

class ViewHost final : public ui::SfcViewHost {
public:
    explicit ViewHost(Calls& calls) : calls_(calls) {}

    void set_scroll_range(unsigned axis, int low, int high, bool redraw) override {
        calls_.push_back(scroll_call("range", static_cast<int>(axis), low, high, redraw ? 1 : 0));
    }
    void set_scroll_position(unsigned axis, int value, bool redraw) override {
        calls_.push_back(scroll_call("position", static_cast<int>(axis), value, 0, redraw ? 1 : 0));
    }
    void request_renderer_origin_for_selected_creature() override { calls_.push_back("origin"); }
    void invalidate_main_toolbar() override { calls_.push_back("toolbar"); }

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
    int scroll_position(unsigned) const override { return 0; }
    bool main_frame_is_active() const override { return true; }
    bool key_is_down(std::uint32_t) const override { return false; }
    void scroll_viewport(int&, int&) override { unexpected("scroll_viewport"); }
    void reset_renderer_navigation() override { unexpected("reset_renderer_navigation"); }
    bool selected_creature_exists() const override { return true; }
    void set_view_window_class() override { unexpected("set_view_window_class"); }
    void create_classifier_tip_window() override { unexpected("create_classifier_tip_window"); }
    void forward_default_mouse_message(std::uint32_t, int, int) override { unexpected("mouse"); }
    void forward_default_size(unsigned, int, int) override { unexpected("forward_default_size"); }
    void release_mouse_capture() override { unexpected("release"); }
    void capture_mouse_for_drag() override { unexpected("capture"); }
    void materialize_previous_capture_window() override { unexpected("from-handle"); }
    void set_default_arrow_cursor() override { unexpected("arrow"); }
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
    void update_pointer_tool_unbounded_position_and_redraw() override { unexpected("pointer"); }
    void fill_client_background_black(void*) override { unexpected("fill"); }
    void mark_renderer_full_redraw() override { unexpected("mark"); }
    void present_renderer_view(void*) override { unexpected("present"); }
    void resize_renderer_for_viewport(int, int) override { unexpected("resize"); }
    void toggle_system_information() override { unexpected("system information"); }
    void configure_world_update_timer(std::uint32_t) override { unexpected("timer"); }
    bool has_favourite_place(std::size_t) const override { return false; }
    void request_renderer_origin_for_favourite_place(std::size_t) override { unexpected("favourite"); }
    void generate_profiler_report() override { unexpected("profiler"); }
    void hide_classifier_tip() override { unexpected("hide_classifier_tip"); }
    void clear_coordinate_status() override { unexpected("clear_coordinate_status"); }
    void forward_default_key_down(std::uint32_t, std::uint32_t, std::uint32_t) override { unexpected("key"); }

private:
    void unexpected(const char* name) { calls_.push_back(std::string("unexpected ") + name); }
    Calls& calls_;
};

// The selection's host, as C1WindowsDocument is: each display goes through
// the function that writes it.
class Host final : public app::CreatureSelectionCycleHost, ui::MainWindowApi, ui::EyeViewHost {
public:
    Calls calls;
    creatures::Creature* selected = nullptr;
    bool eye_view = false, eye_follows = true;
    ui::WorldViewSettings settings;
    ui::ViewportNavigationMode mode = ui::ViewportNavigationMode::disabled;

    creatures::CreatureSelectionEntry* selected_creature() const override { return selected; }
    std::size_t selection_count() const override { return 0; }
    creatures::CreatureSelectionEntry* selection_at(std::size_t) const override { return nullptr; }
    void set_selected_creature(creatures::CreatureSelectionEntry* creature) override {
        selected = static_cast<creatures::Creature*>(creature);
    }
    void broadcast_selection_state(std::uint32_t state) override {
        calls.push_back("kits " + std::to_string(state));
    }
    void update_main_window_title() override {
        struct Source final : ui::SelectedCreatureTitleSource {
            std::string name;
            std::string_view display_name() const override { return name; }
        } source;
        if (selected != nullptr) source.name = selected->display_name();
        ui::update_main_window_title_for_selected_creature(static_cast<ui::MainWindowApi&>(*this),
                                                           selected != nullptr ? &source : nullptr);
    }
    bool eye_view_exists() const override { return eye_view; }
    void close_eye_view() override {
        eye_view = false;
        calls.push_back("close eye view");
    }
    void update_eye_view_title() override {
        writing_eye_title_ = true;
        ui::update_eye_view_title(*this);
        writing_eye_title_ = false;
    }
    void invalidate_eye_view_follow_position() override { eye_follows = false; }
    void return_viewport_navigation_to_selection() override {
        ViewHost view(calls);
        ui::return_viewport_navigation_to_selected_creature(view, settings, mode);
    }
    void refresh_event_bar() override { calls.push_back("status bar"); }
    void invalidate_main_toolbar() override { calls.push_back("toolbar"); }
    [[noreturn]] void throw_invalid_selection_argument() override { std::exit(5); }

    // Both windows' titles.
    void set_window_title(std::string_view title) override {
        calls.push_back((writing_eye_title_ ? "eye view title " : "title ") + std::string(title));
    }

    std::string localized_eye_view_title() const override { return "Creature's View"; }
    std::string selected_creature_name() const override { return selected->display_name(); }
    ui::EyeViewPosition window_position() const override { return {}; }
    void persist_eye_view_position(const ui::EyeViewPosition&) override { unexpected("persist_eye"); }
    void forward_default_window_operation() override { unexpected("default window operation"); }
    void forward_default_size(unsigned, int, int) override { unexpected("forward_default_size"); }
    bool palette_focus_is_this_window(const void*) const override { return false; }
    bool palette_focus_owns_renderer(const void*) const override { return false; }
    std::uint32_t realize_world_renderer_palette() override { return 0; }
    void resize_world_renderer(int, int) override { unexpected("resize_world_renderer"); }
    bool create_native_eye_window(std::string_view, std::uint32_t) override { return false; }
    ui::EyeViewRect default_eye_view_rect() const override { return {}; }
    bool read_saved_eye_view_position(ui::EyeViewPosition&) const override { return false; }
    ui::EyeViewPosition eye_view_position_limits() const override { return {}; }
    void move_eye_view_window(int, int, int, int, bool) override { unexpected("move_eye_view_window"); }

private:
    void unexpected(const char* name) { calls.push_back(std::string("unexpected ") + name); }
    bool writing_eye_title_ = false;
};

std::string joined(const Calls& calls) {
    std::string text;
    for (const std::string& call : calls) text += (text.empty() ? "" : ", ") + call;
    return text.empty() ? "(none)" : text;
}

std::string random_word(Random& random, std::size_t longest) {
    std::string word;
    const std::size_t length = random.below(static_cast<std::uint32_t>(longest) + 1);
    for (std::size_t i = 0; i < length; ++i) {
        // Any character but the bar and the bracket; the high ones are the
        // accented letters of the other languages' names.
        char c = static_cast<char>(random.chance(8) ? 0xc0 + random.below(0x40) : 0x20 + random.below(0x5f));
        word.push_back(c == '|' || c == ']' ? 'x' : c);
    }
    return word;
}

}  // namespace

extern "C" int __wrap_rand() {
    ++g_lc_draws;
    return 0x4321;
}
extern "C" void __wrap_srand(unsigned) {}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <Creatures.exe> [cases] [seed]\n", argv[0]);
        return 2;
    }
    const long cases = argc > 2 ? std::atol(argv[2]) : 20000;
    Random random{argc > 3 ? std::strtoull(argv[3], nullptr, 0) : 0x5e1ec7edull};

    equivalence::NativeImage image;
    std::string error;
    if (!image.load(argv[1], error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 2;
    }
    const struct { const char* name; void* function; } imports[] = {
        {"!InvalidateRect", reinterpret_cast<void*>(&native_invalidate_rect)},
        {"!strcpy_s", reinterpret_cast<void*>(&native_strcpy_s)},
        {"!strchr", reinterpret_cast<void*>(&native_strchr)},
        {"!rand", reinterpret_cast<void*>(&native_rand)},
        {"!#13856", reinterpret_cast<void*>(&native_set_scroll_range)},  // CWnd::SetScrollRange
        {"!#13855", reinterpret_cast<void*>(&native_set_scroll_pos)},    // CWnd::SetScrollPos
    };
    for (const auto& import : imports) {
        if (!image.bind_import(import.name, import.function)) {
            std::fprintf(stderr, "the exe does not import %s\n", import.name + 1);
            return 2;
        }
    }
    const struct { std::uint32_t slot; void* function; } slots[] = {
        {kCStringFromText, reinterpret_cast<void*>(&native_cstring_from_text)},
        {kCStringEmpty, reinterpret_cast<void*>(&native_cstring_empty)},
        {kCStringDestruct, reinterpret_cast<void*>(&native_cstring_destruct)},
        {kCStringAppend, reinterpret_cast<void*>(&native_cstring_append)},
        {kCStringAssign, reinterpret_cast<void*>(&native_cstring_assign)},
        {kCStringGetBuffer, reinterpret_cast<void*>(&native_cstring_get_buffer)},
        {kCStringLoad, reinterpret_cast<void*>(&native_cstring_load)},
        {kSetWindowText, reinterpret_cast<void*>(&native_set_window_text)},
    };
    for (const auto& slot : slots) *image.at<void**>(slot.slot) = slot.function;
    image.redirect(kNativeBroadcast, reinterpret_cast<const void*>(&native_broadcast));
    image.redirect(kNativeRequestOrigin, reinterpret_cast<const void*>(&native_request_origin));
    image.redirect(kNativeRefreshPanes, reinterpret_cast<const void*>(&native_refresh_panes));
    image.redirect(kNativeRebuildMenu, reinterpret_cast<const void*>(&native_rebuild_menu));

    // SetSelectedCreature takes the kits' context in ECX and ignores it.
    using SetSelected = void(__attribute__((thiscall)) *)(void*, void*, int);
    using DdeCommand = void(__attribute__((thiscall)) *)(void*);
    const auto set_selected = image.at<SetSelected>(kNativeSetSelected);
    const auto dde_command = image.at<DdeCommand>(kNativeDdeCommand);

    void* eye_vtable[2] = {nullptr, reinterpret_cast<void*>(&native_delete_eye_view)};
    long differing = 0, selections = 0, same = 0, nobody = 0, dead_selected = 0, eye_closed = 0, eye_renamed = 0,
         cameras = 0, named_selected = 0, named_other = 0, unfinished = 0;
    for (long index = 0; index < cases; ++index) {
        g_texts.clear();
        const std::uint32_t mode = random.below(3);
        const bool infinite = random.chance(2), eye_view = random.chance(2);
        const int half_width = infinite ? 0x1050 : 400, half_height = infinite ? 0x4b0 : 250;

        creatures::Creature lc_creatures[2];
        for (int i = 0; i < 2; ++i) {
            std::uint8_t* const native = g_native_creatures[i];
            std::memset(native, 0, kCreatureSize);
            field<std::uint32_t>(native, kClassifier) = 0x04010100u + (random.below(2) << 8);
            const bool dead = random.chance(4);
            native[kDeathState] = dead ? 0xff : 0;
            creatures::CreatureTestAccess::death_state(lc_creatures[i]) = dead ? 0xff : 0;
            const auto history = lc_creatures[i].register_state().history_entries();
            for (std::size_t entry = 0; entry < history.size(); ++entry) {
                *history[entry] = random_word(random, 20);
                set_text(native + kHistory + 4 * entry, *history[entry]);
            }
            creatures::LearnedWordRecord& word = lc_creatures[i].learned_word_record(kNameSlot);
            for (std::size_t byte = 0; byte < kWordBytes; ++byte) {
                native[kWord + byte] = static_cast<std::uint8_t>(random.next());
                native[kResponse + byte] = static_cast<std::uint8_t>(random.next());
            }
            std::memcpy(word.recognized_word, native + kWord, kWordBytes);
            std::memcpy(word.response_word, native + kResponse, kWordBytes);
            word.reinforcement = field<std::uint32_t>(native, kReinforcement) = random.below(256);
        }
        // 0 or 1: that creature; 2: nobody.
        const std::uint32_t before = random.below(3);

        std::memset(g_native_view, 0, sizeof g_native_view);
        std::memset(g_native_eye, 0, sizeof g_native_eye);
        std::memset(g_native_toolbar, 0, sizeof g_native_toolbar);
        field<void*>(g_native_view, kRenderer) = g_native_renderer;
        field<std::uint32_t>(g_native_view, kMode) = mode;
        field<void*>(g_native_eye, 0) = eye_vtable;
        field<std::uint32_t>(g_native_eye, kEyeFollow) = 0x5a5a;
        field<void*>(g_native_toolbar, kWindow) = kToolbarWindow;
        *image.at<void**>(kSelected) = before < 2 ? g_native_creatures[before] : nullptr;
        *image.at<void**>(kStatusBar) = g_native_status_bar;
        *image.at<void**>(kView) = g_native_view;
        *image.at<void**>(kEyeView) = eye_view && before < 2 ? g_native_eye : nullptr;
        *image.at<void**>(kMainWindow) = g_native_main;
        *image.at<void**>(kToolbar) = g_native_toolbar;
        *image.at<std::int32_t*>(kHalfWidth) = half_width;
        *image.at<std::int32_t*>(kHalfHeight) = half_height;

        Host host;
        host.selected = before < 2 ? &lc_creatures[before] : nullptr;
        host.eye_view = eye_view && before < 2;
        host.mode = static_cast<ui::ViewportNavigationMode>(mode);
        host.settings.half_width = half_width;
        host.settings.half_height = half_height;

        const auto compare = [&](const char* step) {
            std::string what;
            if (g_native_calls != host.calls) what += " calls";
            const void* const native_selected = *image.at<void**>(kSelected);
            const void* const expected = host.selected == nullptr ? nullptr
                                                                  : g_native_creatures[host.selected - lc_creatures];
            if (native_selected != expected) what += " selection";
            if (field<std::uint32_t>(g_native_view, kMode) != static_cast<std::uint32_t>(host.mode)) what += " mode";
            const bool native_eye = *image.at<void**>(kEyeView) != nullptr;
            if (native_eye != host.eye_view) what += " eye-view";
            if (native_eye && (field<std::uint32_t>(g_native_eye, kEyeFollow) != 0) != host.eye_follows) {
                what += " eye-view-position";
            }
            if (g_native_draws != g_lc_draws) what += " rand";
            for (int i = 0; i < 2; ++i) {
                std::uint8_t* const native = g_native_creatures[i];
                const auto history = lc_creatures[i].register_state().history_entries();
                for (std::size_t entry = 0; entry < history.size(); ++entry) {
                    if (*history[entry] != field<const char*>(native, kHistory + 4 * entry)) what += " history";
                }
                const creatures::LearnedWordRecord& word = lc_creatures[i].learned_word_record(kNameSlot);
                if (std::memcmp(word.recognized_word, native + kWord, kWordBytes) != 0 ||
                    std::memcmp(word.response_word, native + kResponse, kWordBytes) != 0 ||
                    word.reinforcement != field<std::uint32_t>(native, kReinforcement)) {
                    what += " word";
                }
            }
            if (what.empty()) return true;
            if (differing < 10) {
                std::printf("case %ld, %s:%s\n  native: %s\n  lc:     %s\n", index, step, what.c_str(),
                            joined(g_native_calls).c_str(), joined(host.calls).c_str());
            }
            return false;
        };
        const auto start_step = [&] {
            g_native_calls.clear();
            host.calls.clear();
            g_native_draws = g_lc_draws = 0;
        };

        // Someone is selected.
        const std::uint32_t chosen = random.below(3);
        const bool camera = random.chance(2);
        start_step();
        set_selected(nullptr, chosen < 2 ? g_native_creatures[chosen] : nullptr, camera ? 1 : 0);
        app::apply_selected_creature(host, chosen < 2 ? &lc_creatures[chosen] : nullptr, camera);
        ++selections;
        if (chosen == before) ++same;
        else if (chosen == 2) ++nobody;
        else if (g_native_creatures[chosen][kDeathState] != 0) ++dead_selected;
        if (chosen != before && camera) ++cameras;
        if (chosen != before && eye_view && before < 2) ++(host.eye_view ? eye_renamed : eye_closed);
        if (!compare("selection")) {
            ++differing;
            continue;
        }

        // A creature is named.
        const std::uint32_t named = random.below(2);
        std::string text;
        const std::uint32_t fields = random.below(13);
        for (std::uint32_t entry = 0; entry < fields; ++entry) text += random_word(random, entry == 1 ? 24 : 18) + "|";
        if (random.chance(4)) {  // a field without its bar
            text += random_word(random, 10);
            ++unfinished;
        }
        std::string script = "putb [" + text + "] data,endm";
        std::vector<std::uint8_t> macro(0x400, 0);
        field<char*>(macro.data(), 0xc) = script.data();
        field<char*>(macro.data(), 0x10) = script.data();
        field<std::int32_t>(macro.data(), 0x14) = static_cast<std::int32_t>(script.size());
        field<void*>(macro.data(), 0xa8) = g_native_creatures[named];
        start_step();
        dde_command(macro.data());
        app::write_creature_history(host, lc_creatures[named], text, [&] {
            host.calls.push_back("menu " + lc_creatures[0].display_name() + " " + lc_creatures[1].display_name());
        });
        ++(host.selected == &lc_creatures[named] ? named_selected : named_other);
        if (!compare("naming")) ++differing;
    }
    std::printf("%ld selections (%ld of the one selected already, %ld of nobody, %ld of a dead creature; %ld with the "
                "camera; Creature's view renamed %ld, closed %ld); %ld namings of the selected creature, %ld of "
                "another; %ld texts with an unfinished field\n",
                selections, same, nobody, dead_selected, cameras, eye_renamed, eye_closed, named_selected, named_other,
                unfinished);
    std::printf("selection: %ld cases, %ld differ -> %s\n", cases, differing, differing == 0 ? "OK" : "FAILED");
    return differing == 0 ? 0 : 1;
}
