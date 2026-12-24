// Function-level equivalence: the favourite places of CE 10.3's Camera menu
// against application/document.cpp and world/places.cpp.
//
//   SFCDoc::GoToFirstFavouritePlace @00432320 and its siblings @00435320,
//   00435360, 004353a0, 004353e0, 00435420
//       - favourite_place_for_command, Document::go_to_favourite_place
//   RemoveFavouritePlaceAtIndex @00435200 - remove_favourite_place_at_index
//
// The original's document is a byte block with the six places from +0x11c
// (12 bytes each: vtable, name, x and y words) and their number at +0x164.
// Its handlers are not called by address but found as MFC finds them: by
// command id in the document's message map (@00459220).  The view's
// SetViewportNavigationMode (00437610), the renderer's RequestViewportOrigin
// (004131a0), FindCameraSubmenu (004350e0) and the imports ModifyMenuA and
// RemoveMenu are recorders; a CString is a plain char pointer here, with
// stand-ins for its two assignments.
//
// Each case: 1 to 6 places with random names and coordinates in all six
// slots, then 12 random operations: a command id from 0x8050 to 0x806a, or
// (with more than one place, as the menu item requires) the removal of a
// place.  After each, the calls, the number of places and all six slots must
// match.

#include "native_image.hpp"

#include "application/document.hpp"
#include "world/places.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace app = creatures1::application;

namespace {

constexpr std::uint32_t kDocumentMessageMap = 0x00459220, kActiveDocument = 0x00468d7c, kActiveView = 0x00468d84,
                        kSetNavigationMode = 0x00437610, kRequestViewportOrigin = 0x004131a0,
                        kFindCameraSubmenu = 0x004350e0, kRemovePlace = 0x00435200,
                        kCStringAssignText = 0x00450c70, kCStringAssignString = 0x00450d5c;
constexpr std::size_t kPlaces = 0x11c, kPlaceSize = 12, kPlaceCount = 0x164, kRenderer = 0x14c;
constexpr std::uint32_t kCommandMessage = 0x111;

struct MessageEntry {
    std::uint32_t message, code, first, last, signature, handler;
};

struct Random {
    std::uint64_t state;
    std::uint32_t next() {
        state ^= state << 13;
        state ^= state >> 7;
        state ^= state << 17;
        return static_cast<std::uint32_t>(state >> 16);
    }
    std::uint32_t below(std::uint32_t n) { return next() % n; }
};

template <typename T>
T& field(std::uint8_t* block, std::size_t offset) {
    return *reinterpret_cast<T*>(block + offset);
}

std::vector<std::string> g_native;
std::uint32_t g_menu[2] = {0, 0x1234};
std::uint8_t g_renderer[16];

void record(std::vector<std::string>& calls, const char* what, std::uint32_t a, std::uint32_t b = 0) {
    calls.push_back(std::string(what) + " " + std::to_string(a) + " " + std::to_string(b));
}

void __attribute__((thiscall)) native_set_mode(void*, int mode) {
    record(g_native, "mode", static_cast<std::uint32_t>(mode));
}
void __attribute__((thiscall)) native_request_origin(void* renderer, int x, int y) {
    record(g_native, renderer == g_renderer ? "origin" : "origin of a wrong renderer", static_cast<std::uint32_t>(x),
           static_cast<std::uint32_t>(y));
}
void* native_find_menu() { return g_menu; }
int __attribute__((stdcall)) native_modify_menu(std::uint32_t menu, std::uint32_t position, std::uint32_t flags,
                                                std::uint32_t id, const char* text) {
    record(g_native, menu == g_menu[1] && flags == 0 ? "modify" : "modify wrongly", position, id);
    g_native.push_back(text);
    return 1;
}
int __attribute__((stdcall)) native_remove_menu(std::uint32_t menu, std::uint32_t position, std::uint32_t flags) {
    record(g_native, menu == g_menu[1] && flags == 0 ? "remove" : "remove wrongly", position);
    return 1;
}
void* __attribute__((thiscall)) native_assign_text(char** self, const char* text) {
    char* copy = strdup(text);
    std::free(*self);
    *self = copy;
    return self;
}
void* __attribute__((thiscall)) native_assign_string(char** self, char* const* other) {
    return native_assign_text(self, *other);
}

struct ConstructionHost final : app::DocumentConstructionHost {
    void initialize_framework_document(app::Document&) override {}
    void enable_automation(app::Document&) override {}
    void lock_ole_application() override {}
    std::uint32_t current_time_ms() const override { return 0; }
    bool read_boolean_setting(std::string_view, bool&) const override { return false; }
    void write_boolean_setting(std::string_view, bool) override {}
    void set_active_document(app::Document&) override {}
    void set_caos_language_version(std::uint32_t) override {}
};

struct ViewportHost final : app::DocumentViewportHost {
    std::vector<std::string> calls;
    void set_viewport_navigation_mode(std::uint32_t mode) override { record(calls, "mode", mode); }
    void request_viewport_origin(std::uint32_t x, std::uint32_t y) override { record(calls, "origin", x, y); }
};

struct RemovalHost final : app::FavouritePlaceRemovalHost {
    explicit RemovalHost(app::Document& d) : document(d) {}
    app::Document& document;
    std::vector<std::string> calls;
    std::size_t favourite_place_count() const override { return document.favourite_place_count; }
    app::FavouritePlace& favourite_place_at(std::size_t index) override { return document.favourite_places.at(index); }
    void set_favourite_place_count(std::size_t count) override { document.favourite_place_count = count; }
    void modify_favourite_place_menu(std::uint32_t id, std::string_view name) override {
        record(calls, "modify", id, id);
        calls.emplace_back(name);
    }
    void remove_favourite_place_menu(std::uint32_t id) override { record(calls, "remove", id); }
};

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: places_equivalence <Creatures.exe> [cases]\n");
        return 2;
    }
    const long cases = argc > 2 ? std::strtol(argv[2], nullptr, 10) : 20000;
    equivalence::NativeImage image;
    std::string error;
    if (!image.load(argv[1], error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 2;
    }
    if (!image.bind_import("!ModifyMenuA", reinterpret_cast<void*>(&native_modify_menu)) ||
        !image.bind_import("!RemoveMenu", reinterpret_cast<void*>(&native_remove_menu))) {
        std::fprintf(stderr, "an import is missing\n");
        return 2;
    }
    *image.at<void**>(kCStringAssignText) = reinterpret_cast<void*>(&native_assign_text);
    *image.at<void**>(kCStringAssignString) = reinterpret_cast<void*>(&native_assign_string);
    image.redirect(kSetNavigationMode, reinterpret_cast<void*>(&native_set_mode));
    image.redirect(kRequestViewportOrigin, reinterpret_cast<void*>(&native_request_origin));
    image.redirect(kFindCameraSubmenu, reinterpret_cast<void*>(&native_find_menu));

    std::vector<std::uint8_t> native(0x400, 0), view(0x400, 0);
    *image.at<void**>(kActiveDocument) = native.data();
    *image.at<void**>(kActiveView) = view.data();
    field<void*>(view.data(), kRenderer) = g_renderer;
    for (int i = 0; i < 6; ++i) field<char*>(native.data(), kPlaces + i * kPlaceSize + 4) = strdup("");

    ConstructionHost construction;
    const std::unique_ptr<app::Document> lc = app::Document::create(construction);
    Random random{0x9e3779b97f4a7c15ull};
    long differing = 0, moves = 0, past_count = 0, home = 0, unhandled = 0, removals = 0;
    for (long index = 0; index < cases; ++index) {
        const std::uint32_t count = 1 + random.below(6);
        field<std::uint32_t>(native.data(), kPlaceCount) = count;
        lc->favourite_place_count = count;
        for (std::uint32_t i = 0; i < 6; ++i) {
            const std::string name = i < count ? "p" + std::to_string(random.below(100000)) : "";
            const auto x = static_cast<std::int16_t>(random.next()), y = static_cast<std::int16_t>(random.next());
            std::uint8_t* place = native.data() + kPlaces + i * kPlaceSize;
            native_assign_text(&field<char*>(place, 4), name.c_str());
            field<std::int16_t>(place, 8) = x;
            field<std::int16_t>(place, 10) = y;
            lc->favourite_places[i].name = name;
            lc->favourite_places[i].viewport_origin_x = x;
            lc->favourite_places[i].viewport_origin_y = y;
        }
        std::string what;
        for (int step = 0; step < 12 && what.empty(); ++step) {
            g_native.clear();
            std::vector<std::string> calls;
            const std::uint32_t places = field<std::uint32_t>(native.data(), kPlaceCount);
            std::string operation;
            if (places > 1 && random.below(4) == 0) {
                const int removed = static_cast<int>(random.below(places));
                operation = "remove " + std::to_string(removed);
                ++removals;
                reinterpret_cast<void(__attribute__((stdcall)) *)(int)>(image.at<void*>(kRemovePlace))(removed);
                RemovalHost host(*lc);
                app::remove_favourite_place_at_index(host, removed);
                calls = host.calls;
            } else {
                const std::uint32_t id = 0x8050 + random.below(0x1b);
                operation = "command " + std::to_string(id);
                const auto* entry = image.at<const MessageEntry*>(kDocumentMessageMap);
                while (entry->message != 0 && !(entry->message == kCommandMessage && entry->code == 0 &&
                                                entry->first <= id && id <= entry->last)) {
                    ++entry;
                }
                // The map's other commands in this range are not places.
                if (entry->message != 0 && entry->handler != 0x00432320 &&
                    !(entry->handler >= 0x00435320 && entry->handler <= 0x00435420)) {
                    continue;
                }
                if (entry->message != 0) {
                    reinterpret_cast<void(__attribute__((thiscall)) *)(void*)>(image.at<void*>(entry->handler))(
                        native.data());
                    ++moves;
                    if (id == 0x8067) ++home;
                    else if (id - 0x8053 >= places) ++past_count;
                } else {
                    ++unhandled;
                }
                ViewportHost host;
                if (const auto place = app::favourite_place_for_command(id)) lc->go_to_favourite_place(host, *place);
                calls = host.calls;
            }
            bool same = calls == g_native && lc->favourite_place_count == field<std::uint32_t>(native.data(), kPlaceCount);
            for (std::uint32_t i = 0; i < 6; ++i) {
                std::uint8_t* place = native.data() + kPlaces + i * kPlaceSize;
                same = same && lc->favourite_places[i].name == field<char*>(place, 4) &&
                       lc->favourite_places[i].viewport_origin_x == field<std::int16_t>(place, 8) &&
                       lc->favourite_places[i].viewport_origin_y == field<std::int16_t>(place, 10);
            }
            if (!same) what = operation + " with " + std::to_string(places) + " places";
        }
        if (!what.empty()) {
            ++differing;
            std::printf("case %ld: %s\n", index, what.c_str());
        }
    }
    std::printf("covered: %ld moves (%ld past the number of places, %ld by the Home key's command), "
                "%ld commands without a handler, %ld removals\n",
                moves, past_count, home, unhandled, removals);
    std::printf("%ld cases, %ld differ\n", cases, differing);
    if (moves == 0 || past_count == 0 || home == 0 || removals == 0) return 1;
    return differing == 0 ? 0 : 1;
}
