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

}  // namespace

int main() {
    reading_time();
    lifetimes();
    if (g_failures != 0) {
        std::printf("speech bubble time: %d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("speech bubble time: ok\n");
    return 0;
}
