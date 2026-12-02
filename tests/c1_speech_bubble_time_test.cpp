// Readable bubbles (docs/extensions.md, row 14): how long a creature's
// speech or thought bubble stays up.
//
//   scripts/run-portable-tests.sh builds and runs it.

#include "creatures/speech/bubble_time.hpp"

#include <cstdio>

namespace speech = creatures1::creatures::speech;

namespace {

int g_failures = 0;

#define CHECK(condition)                                                  \
    do {                                                                  \
        if (!(condition)) {                                               \
            std::printf("%s:%d: check failed: %s\n", __FILE__, __LINE__,  \
                        #condition);                                      \
            ++g_failures;                                                 \
        }                                                                 \
    } while (false)

void reading_time() {
    CHECK(speech::reading_ticks(0) == 20);
    CHECK(speech::reading_ticks(2) == 24);         // "hi": 2.2 s
    CHECK(speech::reading_ticks(11) == 42);        // "food hungry": 3.8 s
    CHECK(speech::reading_ticks(24) == 68);        // a full bubble
    CHECK(speech::reading_ticks(25) == 70);        // never longer
    CHECK(speech::reading_ticks(1000) == 70);
}

void lifetimes() {
    // Voices muted: the native lifetime is 5 ticks (no voice measured).
    CHECK(speech::readable_bubble_ticks(5, 11) == 42);
    // Speak's fixed 20 ticks, for a short word, grows a little.
    CHECK(speech::readable_bubble_ticks(0x14, 2) == 24);
    // A long voice keeps its own, longer time.
    CHECK(speech::readable_bubble_ticks(90, 11) == 90);
    CHECK(speech::readable_bubble_ticks(255, 24) == 255);
    // A bubble that never expires stays so.
    CHECK(speech::readable_bubble_ticks(0, 11) == 0);
    static_assert(speech::readable_bubble_ticks(5, 4) == 28,
                  "usable at compile time");
}

void placement() {
    using creatures1::world::WorldRect;
    // A creature at x 1000 (24 wide), y 500: its two places.
    const WorldRect right = speech::bubble_box(1024, 475);
    const WorldRect left = speech::bubble_box(1000 - 0xa0, 475);
    const int view_left = 600;
    const int view_right = 1600;
    // Nothing else up: the native side.
    CHECK(speech::readable_bubble_on_right(true, right, left, {}, view_left,
                                           view_right));
    CHECK(!speech::readable_bubble_on_right(false, right, left, {}, view_left,
                                            view_right));
    // A neighbour's bubble on the usual side: the other side.
    const WorldRect neighbour = speech::bubble_box(1060, 470);
    CHECK(!speech::readable_bubble_on_right(true, right, left, {neighbour},
                                            view_left, view_right));
    // ... but not when the other side is taken too,
    const WorldRect beyond = speech::bubble_box(800, 480);
    CHECK(speech::readable_bubble_on_right(true, right, left,
                                           {neighbour, beyond}, view_left,
                                           view_right));
    // ... or out of the view.
    CHECK(speech::readable_bubble_on_right(true, right, left, {neighbour},
                                           900, view_right));
    // A bubble higher up, clear of both, changes nothing.
    const WorldRect above = speech::bubble_box(1024, 400);
    CHECK(speech::readable_bubble_on_right(true, right, left, {above},
                                           view_left, view_right));
    CHECK(speech::bubbles_overlap(right, right));
    CHECK(!speech::bubbles_overlap(right, left));
}

}  // namespace

int main() {
    reading_time();
    lifetimes();
    placement();
    if (g_failures != 0) {
        std::printf("speech bubble time: %d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("speech bubble time: ok\n");
    return 0;
}
