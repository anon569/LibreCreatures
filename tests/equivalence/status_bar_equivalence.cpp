// The status bar's right-hand panes: the original's
// CEventBar::UpdateStatusPanes @004168b0 against
// ui::EventBar::update_status_panes.
//
//   status_bar_equivalence.exe <Creatures.exe> <install-dir> [cases]
//
// The original fills three panes: the selected creature's life force (pane
// 0x0b, only with a creature selected), the score (0x0c) and the world clock
// (0x0d).  Each pane is sized to its text (GetPaneInfo, then SetPaneInfo
// with the same id and style and the text's width) and then given the text
// (SetPaneText).  Its CStrings are built in the install's real MFC (Left,
// Format with the original's format strings); its string resources come
// from a stub of CString::LoadString with the English templates, and LC's
// side loads the same.  The client DC, the status bar's font and the text
// measure are stubs: GetTextExtentPoint32A gives a width that depends on
// every character, and LC's measure gives the same.  The pane calls are
// recorders on both sides and must match, with the same text.
//
// Each case: no creature selected, or a live or dead one with a glycogen
// level (chemical 0x3b) from 0 to 255; the score's two counters; the world
// tick count, near the minute and hour boundaries or anywhere in 32 bits.
// The counters stay in the range play reaches (neither negative, their sum
// below 2^31): the original adds them in 32 bits and caps only above 99999,
// while LC adds them in 64 bits and also holds a negative sum at 0.
//
// Then the pane layout: the original's DefWindowProc override @00416b80
// (CEventBar's vtable slot 73) against ui::EventBar::window_proc, the same
// number of cases.  CStatusBar sends the panes' right edges there with
// SB_SETPARTS; the override takes the room of the hidden panes away, pulls
// the panes back inside the window and passes the message on.  The panes,
// the window's style, client width, parent and size grip are random; the
// message and the edges that reach the default procedure must match, and
// the result it gives must come back.
//
// The code under test has no LC_FIX switch, so there is no row build.
#include "native_image.hpp"

#include "ui/event_bar.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace ui = creatures1::ui;

namespace {

constexpr std::uint32_t kUpdateStatusPanes = 0x004168b0, kSelectedCreature = 0x00468d6c,
                        kScore = 0x00468d78, kTickCount = 0x00467d30, kCStringAssign = 0x00450c70,
                        kEventBarDefWindowProc = 0x00416b80, kCWndGetStyle = 0x0045094c,
                        kCWndDefWindowProc = 0x00450bf0;
constexpr std::size_t kWindow = 0x20, kDcAttribute = 0x8;
constexpr std::size_t kBiochemistry = 0x2c1c, kDeathState = 0x2ccc, kGlycogen = 8 + 2 * 0x3b;
constexpr std::size_t kNaturalEggs = 0x8, kPopulationTime = 0x14;
constexpr unsigned kPanes = 16;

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
    std::uint32_t wide() { return (next() << 16) ^ next(); }
};

template <typename T>
T& field(std::uint8_t* block, std::size_t offset) {
    return *reinterpret_cast<T*>(block + offset);
}

std::string resource_text(unsigned id) {
    switch (id) {
    case 0xef19: return "Score: 00000";
    case 0xef1a: return "Life Force: 100%";
    case 0xef1b: return "DEATH";
    default: {
        char text[16];
        std::snprintf(text, sizeof text, "<%x>", id);
        return text;
    }
    }
}

// The text measure both sides use: every character counts.
std::int32_t text_width(const char* text, std::size_t length) {
    std::int32_t width = 0;
    for (std::size_t i = 0; i < length; ++i) width += 4 + (static_cast<unsigned char>(text[i]) & 7);
    return width;
}

// The status bar's panes as GetPaneInfo reports them.
struct Pane {
    std::uint32_t id, style;
    std::int32_t width;
};
Pane g_panes[kPanes];

// ---- the original's side ----
std::vector<std::string> g_native_calls;
std::uint8_t g_native_bar[0x200];
std::uint8_t g_dc_font_state = 0;  // 1 while the status bar's font is selected
const auto kBarWindow = reinterpret_cast<void*>(0x2468);
const auto kAttributeDc = reinterpret_cast<void*>(0x1357);
const auto kFontHandle = reinterpret_cast<void*>(0xf0e7);
std::uint8_t g_font_object[0x10], g_previous_font[0x10];

using CStringAssign = void*(__attribute__((thiscall)) *)(void*, const char*);
CStringAssign g_assign = nullptr;

int __attribute__((thiscall)) stub_load_string(void* self, unsigned id) {
    g_assign(self, resource_text(id).c_str());
    return 1;
}
void* __attribute__((thiscall)) stub_client_dc(void* self, void* window) {
    if (window != g_native_bar) g_native_calls.push_back("dc (other window)");
    std::memset(self, 0, 0x10);
    field<void*>(static_cast<std::uint8_t*>(self), kDcAttribute) = kAttributeDc;
    return self;
}
void __attribute__((thiscall)) stub_client_dc_destruct(void*) {
    if (g_dc_font_state != 0) g_native_calls.push_back("font left selected");
}
long __stdcall stub_send_message(void* window, unsigned message, std::uintptr_t, std::intptr_t) {
    if (window != kBarWindow || message != 0x31) {  // WM_GETFONT
        g_native_calls.push_back("send (other)");
        return 0;
    }
    return reinterpret_cast<long>(kFontHandle);
}
void* __stdcall stub_font_from_handle(void* handle) {
    return handle == kFontHandle ? g_font_object : nullptr;
}
void* __attribute__((thiscall)) stub_select_font(void*, void* font) {
    if (font == g_font_object) {
        g_dc_font_state = 1;
        return g_previous_font;
    }
    if (font == g_previous_font) g_dc_font_state = 0;
    else g_native_calls.push_back("select (other)");
    return g_font_object;
}
int __stdcall stub_text_extent(void* dc, const char* text, int length, std::int32_t* size) {
    if (dc != kAttributeDc || g_dc_font_state != 1) g_native_calls.push_back("measure without the bar's font");
    size[0] = text_width(text, static_cast<std::size_t>(length));
    size[1] = 13;
    return 1;
}
void __attribute__((thiscall)) stub_get_pane_info(void* bar, int pane, std::uint32_t& id, std::uint32_t& style,
                                                   std::int32_t& width) {
    if (bar != g_native_bar || pane < 0 || pane >= static_cast<int>(kPanes)) {
        g_native_calls.push_back("get pane (other)");
        return;
    }
    id = g_panes[pane].id;
    style = g_panes[pane].style;
    width = g_panes[pane].width;
}
void __attribute__((thiscall)) stub_set_pane_info(void* bar, int pane, std::uint32_t id, std::uint32_t style,
                                                   std::int32_t width) {
    if (bar != g_native_bar || pane < 0 || pane >= static_cast<int>(kPanes)) {
        g_native_calls.push_back("set pane (other)");
        return;
    }
    std::string call = "width " + std::to_string(pane) + " " + std::to_string(width);
    if (id != g_panes[pane].id || style != g_panes[pane].style) call += " (id or style changed)";
    g_native_calls.push_back(call);
}
int __attribute__((thiscall)) stub_set_pane_text(void* bar, int pane, const char* text, int update) {
    g_native_calls.push_back(std::string(bar == g_native_bar ? "" : "(other) ") + "text " + std::to_string(pane) +
                             " " + text + (update ? " update" : ""));
    return 1;
}

// The window the pane layout asks about, the same for both sides.
struct BarWindow {
    std::uint32_t style;
    std::int32_t client_right, scroll_width;
    bool parent, zoomed;
};
BarWindow g_window;
const auto kParentWindow = reinterpret_cast<void*>(0x3579);
constexpr long kDefaultResult = 0x5a5a;

// What reached the default window procedure.
std::string passed_on(std::uint32_t message, std::uint32_t count, const std::int32_t* edges) {
    std::string call = "default " + std::to_string(message) + " " + std::to_string(count);
    if (edges == nullptr) return call + " null";
    for (std::uint32_t i = 0; i < count; ++i) call += " " + std::to_string(edges[i]);
    return call;
}
long __attribute__((thiscall)) stub_default_procedure(void* bar, unsigned message, std::uint32_t count,
                                                       std::int32_t* edges) {
    g_native_calls.push_back((bar == g_native_bar ? "" : "(other) ") + passed_on(message, count, edges));
    return kDefaultResult;
}
std::uint32_t __attribute__((thiscall)) stub_get_style(void* bar) {
    if (bar != g_native_bar) g_native_calls.push_back("style (other window)");
    return g_window.style;
}
int __stdcall stub_client_rect(void* window, std::int32_t* rect) {
    if (window != kBarWindow) g_native_calls.push_back("client rect (other window)");
    rect[0] = rect[1] = 0;
    rect[2] = g_window.client_right;
    rect[3] = 20;
    return 1;
}
void* __stdcall stub_get_parent(void* window) {
    if (window != kBarWindow) g_native_calls.push_back("parent (other window)");
    return g_window.parent ? kParentWindow : nullptr;
}
int __stdcall stub_is_zoomed(void* window) {
    if (window != kParentWindow) g_native_calls.push_back("zoomed (other window)");
    return g_window.zoomed ? 1 : 0;
}
int __stdcall stub_system_metrics(int metric) {
    if (metric != 2) g_native_calls.push_back("metric (other)");  // SM_CXVSCROLL
    return g_window.scroll_width;
}

// ---- LC's side ----
class LayoutWindow final : public ui::EventBarWindowApi {
public:
    std::vector<std::string> calls;
    ui::StatusBarPaneInfo pane_info(std::uint32_t index) const override {
        return {g_panes[index].id, g_panes[index].style, g_panes[index].width};
    }
    ui::StatusBarClientRect client_rect() const override { return {g_window.client_right}; }
    bool has_parent_window() const override { return g_window.parent; }
    bool parent_is_zoomed() const override { return g_window.zoomed; }
    std::uint32_t window_style() const override { return g_window.style; }
    std::int32_t system_metric(std::int32_t) const override { return g_window.scroll_width; }
    void def_window_proc(std::uint32_t message, std::uintptr_t count, std::intptr_t edges) override {
        calls.push_back(passed_on(message, static_cast<std::uint32_t>(count),
                                  reinterpret_cast<const std::int32_t*>(edges)));
    }
};

// C1EventBarStatusAdapter: set_pane_width keeps the pane's id and style,
// set_pane_text calls SetPaneText(index, text), which updates.
class Status final : public ui::EventBarStatusApi {
public:
    std::vector<std::string> calls;
    bool creature = false, dead = false;
    std::uint8_t glycogen = 0;
    ui::EventBarScoreSnapshot score{};
    std::uint32_t ticks = 0;

    std::string load_string(std::uint32_t id) const override { return resource_text(id); }
    std::string object_pane_text(const creatures1::objects::Object&, std::uint32_t) const override {
        const_cast<Status*>(this)->calls.push_back("unexpected object_pane_text");
        return {};
    }
    ui::StatusBarTextMetrics measure_text(std::string_view text) const override {
        return {text_width(text.data(), text.size())};
    }
    void set_pane_text(std::uint32_t pane, std::string_view text) override {
        calls.push_back("text " + std::to_string(pane) + " " + std::string(text) + " update");
    }
    void set_pane_width(std::uint32_t pane, std::int32_t width) override {
        calls.push_back("width " + std::to_string(pane) + " " + std::to_string(width));
    }
    void set_pane_disabled(std::uint32_t, bool) override { calls.push_back("unexpected set_pane_disabled"); }
    void invalidate_status_bar() override { calls.push_back("unexpected invalidate_status_bar"); }
    bool selected_creature_exists() const override { return creature; }
    bool selected_creature_is_dead() const override { return dead; }
    std::uint8_t selected_creature_glycogen() const override { return glycogen; }
    ui::EventBarScoreSnapshot score_snapshot() const override { return score; }
    std::uint32_t world_tick_count() const override { return ticks; }
};

std::string joined(const std::vector<std::string>& calls) {
    std::string text;
    for (const std::string& call : calls) {
        if (!text.empty()) text += "; ";
        text += call;
    }
    return text.empty() ? "(none)" : text;
}

std::uint32_t tick_count(Random& random) {
    switch (random.below(5)) {
    case 0: return random.below(36000);                              // the first hour
    case 1: return 600 * random.below(600) + random.below(3) - 1;    // at a minute boundary
    case 2: return 36000 * random.below(200) + random.below(3) - 1;  // at an hour boundary
    case 3: return 0xffffffffu - random.below(36000);
    default: return random.wide();
    }
}

std::uint8_t glycogen_level(Random& random) {
    static const std::uint8_t edges[] = {0, 1, 2, 3, 127, 128, 252, 253, 254, 255};
    return random.chance(3) ? edges[random.below(sizeof edges)] : static_cast<std::uint8_t>(random.below(256));
}

void score_counters(Random& random, std::int32_t& eggs, std::int32_t& population_time) {
    switch (random.below(4)) {
    case 0:  // small
        eggs = static_cast<std::int32_t>(random.below(40));
        population_time = static_cast<std::int32_t>(random.below(20000));
        break;
    case 1: {  // a sum at the 99999 cap
        eggs = static_cast<std::int32_t>(random.below(390));
        const std::int32_t target = 99999 + static_cast<std::int32_t>(random.below(5)) - 2;
        population_time = target - eggs * 256;
        if (population_time < 0) population_time = static_cast<std::int32_t>(random.below(3));
        break;
    }
    case 2:  // below the cap
        eggs = static_cast<std::int32_t>(random.below(390));
        population_time = static_cast<std::int32_t>(random.below(static_cast<std::uint32_t>(99999 - eggs * 256)));
        break;
    default:  // anywhere, the sum below 2^31
        eggs = static_cast<std::int32_t>(random.below(1u << 22));
        population_time = static_cast<std::int32_t>(random.below(1u << 30));
        break;
    }
}

// The pane layout: returns the number of differing cases.
using WindowProcedure = long(__attribute__((thiscall)) *)(void*, unsigned, std::uint32_t, std::int32_t*);
__attribute__((noipa)) long layout_cases(WindowProcedure native, long cases, Random& random) {
    long differing = 0, hidden_cases = 0, too_long = 0, passed = 0;
    std::memset(g_native_bar, 0, sizeof g_native_bar);
    field<void*>(g_native_bar, kWindow) = kBarWindow;
    for (long index = 0; index < cases; ++index) {
        const std::uint32_t message = random.chance(20) ? 0x400 + random.below(16) : 0x404;
        const std::uint32_t count = random.chance(3) ? 14 : random.below(kPanes + 1);
        std::int32_t edges[kPanes] = {}, edge = 0;
        bool hidden = false;
        for (unsigned pane = 0; pane < kPanes; ++pane) {
            Pane& info = g_panes[pane];
            info.id = random.below(0x10000);
            switch (random.below(5)) {
            case 0: info.style = 0; break;
            case 1: info.style = 0x08000000; break;
            case 2: info.style = random.wide(); break;
            default: info.style = 0x04000100; break;
            }
            info.width = random.chance(2) ? 0 : static_cast<std::int32_t>(random.below(300));
            if (random.chance(50)) info.width = -static_cast<std::int32_t>(random.below(20));
            // CStatusBar's edges: the width and some border, sometimes a
            // stretched pane, rarely anything at all.
            edge += info.width + static_cast<std::int32_t>(random.below(20));
            if (random.chance(6)) edge += static_cast<std::int32_t>(random.below(500));
            edges[pane] = random.chance(200) ? static_cast<std::int32_t>(random.below(3000)) - 500 : edge;
            if (pane < count && info.width == 0 && (info.style & 0x04000000) != 0) hidden = true;
        }
        g_window.style = random.chance(4) ? random.wide() : 0x50008300;
        g_window.client_right = random.chance(3) && count > 0
                                    ? edges[count - 1] + static_cast<std::int32_t>(random.below(60)) - 30
                                    : static_cast<std::int32_t>(random.below(2000));
        g_window.scroll_width = static_cast<std::int32_t>(random.below(40));
        g_window.parent = !random.chance(5);
        g_window.zoomed = random.chance(4);
        const bool no_edges = random.chance(50);

        std::int32_t native_edges[kPanes], lc_edges[kPanes];
        std::memcpy(native_edges, edges, sizeof edges);
        std::memcpy(lc_edges, edges, sizeof edges);
        g_native_calls.clear();
        LayoutWindow window;
        const long result = native(g_native_bar, message, count, no_edges ? nullptr : native_edges);
        ui::EventBar().window_proc(window, message, count, no_edges ? nullptr : lc_edges);

        if (message != 0x404 || no_edges || count < 2) ++passed;
        else {
            if (hidden) ++hidden_cases;
            if (edges[count - 1] > g_window.client_right) ++too_long;
        }
        if (result != kDefaultResult || g_native_calls != window.calls ||
            std::memcmp(native_edges, lc_edges, sizeof edges) != 0) {
            if (++differing <= 10) {
                std::printf("layout case %ld: client %d style %x parent %d zoomed %d\n  native: %s\n  lc:     %s\n",
                            index, g_window.client_right, g_window.style, g_window.parent, g_window.zoomed,
                            joined(g_native_calls).c_str(), joined(window.calls).c_str());
            }
        }
    }
    std::printf("covered: %ld layouts with a hidden pane, %ld longer than the window, %ld messages passed on "
                "unchanged\n",
                hidden_cases, too_long, passed);
    std::printf("%ld layout cases: %ld differ\n", cases, differing);
    return differing;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: status_bar_equivalence <Creatures.exe> <install-dir> [cases]\n");
        return 2;
    }
    const long cases = argc > 3 ? std::strtol(argv[3], nullptr, 10) : 20000;
    equivalence::NativeImage image;
    std::string error;
    if (!image.load(argv[1], error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 2;
    }
    std::vector<std::string> missing;
    image.bind_real_imports(argv[2], missing);  // what is missing stays a trap
    g_assign = *image.at<CStringAssign*>(kCStringAssign);
    const struct { const char* name; void* fn; } imports[] = {
        {"!#8426", reinterpret_cast<void*>(&stub_load_string)},         // CString::LoadString
        {"!#362", reinterpret_cast<void*>(&stub_client_dc)},            // CClientDC::CClientDC
        {"!#1066", reinterpret_cast<void*>(&stub_client_dc_destruct)},  // CClientDC::~CClientDC
        {"!#4866", reinterpret_cast<void*>(&stub_font_from_handle)},    // CFont::FromHandle
        {"!#13028", reinterpret_cast<void*>(&stub_select_font)},        // CDC::SelectObject(CFont*)
        {"!#6242", reinterpret_cast<void*>(&stub_get_pane_info)},       // CStatusBar::GetPaneInfo
        {"!#13724", reinterpret_cast<void*>(&stub_set_pane_info)},      // CStatusBar::SetPaneInfo
        {"!#13730", reinterpret_cast<void*>(&stub_set_pane_text)},      // CStatusBar::SetPaneText
        {"!SendMessageA", reinterpret_cast<void*>(&stub_send_message)},
        {"!GetTextExtentPoint32A", reinterpret_cast<void*>(&stub_text_extent)},
        {"!GetClientRect", reinterpret_cast<void*>(&stub_client_rect)},
        {"!GetParent", reinterpret_cast<void*>(&stub_get_parent)},
        {"!IsZoomed", reinterpret_cast<void*>(&stub_is_zoomed)},
        {"!GetSystemMetrics", reinterpret_cast<void*>(&stub_system_metrics)},
    };
    for (const auto& import : imports) {
        if (!image.bind_import(import.name, import.fn)) {
            std::fprintf(stderr, "the exe does not import %s\n", import.name + 1);
            return 2;
        }
    }
    *image.at<void**>(kCWndGetStyle) = reinterpret_cast<void*>(&stub_get_style);
    *image.at<void**>(kCWndDefWindowProc) = reinterpret_cast<void*>(&stub_default_procedure);
    using Update = void(__attribute__((thiscall)) *)(void*);
    const auto native_update = image.at<Update>(kUpdateStatusPanes);

    Random random{0x6d2b79f5a3c1e807ull};
    std::vector<std::uint8_t> creature(0x2d00), biochemistry(0x300), score(0x40);
    long differing = 0, selected = 0, dead = 0, capped = 0, short_minutes = 0, long_hours = 0;
    for (long index = 0; index < cases; ++index) {
        for (Pane& pane : g_panes) {
            pane = {random.below(0x10000), random.chance(2) ? 0u : random.wide(),
                    static_cast<std::int32_t>(random.below(400))};
        }
        Status status;
        status.creature = !random.chance(3);
        status.dead = status.creature && random.chance(4);
        status.glycogen = glycogen_level(random);
        score_counters(random, status.score.natural_eggs_laid, status.score.population_time_accumulator);
        status.ticks = tick_count(random);

        std::memset(g_native_bar, 0, sizeof g_native_bar);
        field<void*>(g_native_bar, kWindow) = kBarWindow;
        std::memset(creature.data(), 0, creature.size());
        std::memset(biochemistry.data(), 0, biochemistry.size());
        std::memset(score.data(), 0, score.size());
        field<void*>(creature.data(), kBiochemistry) = biochemistry.data();
        creature[kDeathState] = status.dead ? 1 : 0;
        biochemistry[kGlycogen] = status.glycogen;
        field<std::int32_t>(score.data(), kNaturalEggs) = status.score.natural_eggs_laid;
        field<std::int32_t>(score.data(), kPopulationTime) = status.score.population_time_accumulator;
        *image.at<void**>(kSelectedCreature) = status.creature ? creature.data() : nullptr;
        *image.at<void**>(kScore) = score.data();
        *image.at<std::uint32_t*>(kTickCount) = status.ticks;
        g_native_calls.clear();
        g_dc_font_state = 0;

        native_update(g_native_bar);
        ui::EventBar().update_status_panes(status);

        if (status.creature) ++selected;
        if (status.dead) ++dead;
        if (static_cast<std::int64_t>(status.score.population_time_accumulator) +
                static_cast<std::int64_t>(status.score.natural_eggs_laid) * 256 >= 99999) {
            ++capped;
        }
        if ((status.ticks / 600) % 60 < 10) ++short_minutes;
        if (status.ticks / 36000 >= 10) ++long_hours;
        if (g_native_calls != status.calls) {
            if (++differing <= 10) {
                std::printf("case %ld: creature %d dead %d glycogen %u eggs %d time %d ticks %u\n"
                            "  native: %s\n  lc:     %s\n",
                            index, status.creature, status.dead, status.glycogen,
                            status.score.natural_eggs_laid, status.score.population_time_accumulator,
                            status.ticks, joined(g_native_calls).c_str(), joined(status.calls).c_str());
            } else {
                std::printf("case %ld differs\n", index);
            }
        }
    }
    std::printf("covered: %ld with a creature selected (%ld dead), %ld scores at the cap, %ld clocks with a "
                "one-digit minute, %ld with ten hours or more\n",
                selected, dead, capped, short_minutes, long_hours);
    differing += layout_cases(image.at<WindowProcedure>(kEventBarDefWindowProc), cases, random);
    std::printf("%ld cases of each: %ld differ -> %s\n", cases, differing, differing == 0 ? "OK" : "FAILED");
    return differing == 0 ? 0 : 1;
}
