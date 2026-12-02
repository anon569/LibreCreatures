// Learning from biology in the speech extension (docs/extensions.md rows 7
// and 8): the praise window and the parent test, over plain data.
//
//   scripts/run-portable-tests.sh builds and runs it.

#include "creatures/speech/praise.hpp"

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

speech::Utterance angry_twice() {
    speech::Utterance u;
    u.frame = speech::Frame::need;
    u.words = {{0x10, 4}, {0x43, 6}, {0x43, 0}};  // "Fred angry angry"
    return u;
}

speech::SpeechSnapshot signals(std::uint8_t reward, std::uint8_t punishment) {
    speech::SpeechSnapshot s;
    s.reinforcement_known = true;
    s.reward = reward;
    s.punishment = punishment;
    return s;
}

speech::PlannerMemory remembered(std::uint8_t reward, std::uint8_t punishment) {
    speech::PlannerMemory m;
    m.valid = true;
    m.reward = reward;
    m.punishment = punishment;
    return m;
}

void window_holds_each_word_once() {
    speech::PraiseWindow window;
    CHECK(!window.open());
    speech::open_praise_window(window, angry_twice());
    CHECK(window.open());
    CHECK(window.fresh);
    CHECK(window.slots.size() == 2);
    CHECK(window.slots[0] == 0x10 && window.slots[1] == 0x43);
    CHECK(window.updates_left == speech::kPraiseUpdates);
    speech::open_praise_window(window, speech::Utterance{});
    CHECK(!window.open());
}

void reactions() {
    const speech::PlannerMemory calm = remembered(0x10, 0x10);
    // A pat: the reward input rises by 0x18 or more to 0x30 or more.
    CHECK(speech::feedback(signals(0x30, 0x10), calm) ==
          speech::Feedback::praise);
    CHECK(speech::feedback(signals(0x27, 0x10), calm) ==
          speech::Feedback::none);  // too small a rise
    CHECK(speech::feedback(signals(0x2f, 0x10), remembered(0x00, 0x10)) ==
          speech::Feedback::none);  // too low
    // A slap wins over a pat.
    CHECK(speech::feedback(signals(0x80, 0x80), calm) ==
          speech::Feedback::scold);
    // Unknown signals, or nothing to compare with: none.
    speech::SpeechSnapshot unknown = signals(0x80, 0x10);
    unknown.reinforcement_known = false;
    CHECK(speech::feedback(unknown, calm) == speech::Feedback::none);
    CHECK(speech::feedback(signals(0x80, 0x10), speech::PlannerMemory{}) ==
          speech::Feedback::none);
}

void window_steps() {
    const speech::PlannerMemory calm = remembered(0x10, 0x10);
    speech::PraiseWindow window;

    // The reward it reacted to came before it spoke: the first update
    // after speaking never counts.
    speech::open_praise_window(window, angry_twice());
    CHECK(speech::step_praise_window(window, signals(0x80, 0x10), calm) ==
          speech::Feedback::none);
    CHECK(window.open());
    // Then a pat praises, and the window closes.
    CHECK(speech::step_praise_window(window, signals(0x80, 0x10), calm) ==
          speech::Feedback::praise);
    CHECK(!window.open());
    CHECK(speech::step_praise_window(window, signals(0x80, 0x10), calm) ==
          speech::Feedback::none);

    // Nothing for the whole window: it closes by itself.
    speech::open_praise_window(window, angry_twice());
    for (int i = 0; i <= speech::kPraiseUpdates; ++i) {
        CHECK(speech::step_praise_window(window, signals(0x10, 0x10), calm) ==
              speech::Feedback::none);
    }
    CHECK(!window.open());
    CHECK(speech::step_praise_window(window, signals(0x80, 0x10), calm) ==
          speech::Feedback::none);

    // A slap closes it too.
    speech::open_praise_window(window, angry_twice());
    speech::step_praise_window(window, signals(0x10, 0x10), calm);
    CHECK(speech::step_praise_window(window, signals(0x10, 0x80), calm) ==
          speech::Feedback::scold);
    CHECK(!window.open());

    // Asleep, a reward praises nothing.
    speech::open_praise_window(window, angry_twice());
    speech::step_praise_window(window, signals(0x10, 0x10), calm);
    speech::SpeechSnapshot asleep = signals(0x80, 0x10);
    asleep.asleep = true;
    CHECK(speech::step_praise_window(window, asleep, calm) ==
          speech::Feedback::none);
}

void parents() {
    CHECK(speech::is_parent(7, 7, 9));
    CHECK(speech::is_parent(9, 7, 9));
    CHECK(!speech::is_parent(8, 7, 9));
    // An unknown parent (0) is no one's.
    CHECK(!speech::is_parent(0, 0, 0));
    CHECK(!speech::is_parent(0, 7, 0));
    CHECK(speech::kParentSameWordStep > 0x3c);
    CHECK(speech::kParentOtherWordStep > 0x2d);
}

}  // namespace

int main() {
    window_holds_each_word_once();
    reactions();
    window_steps();
    parents();
    if (g_failures != 0) {
        std::printf("speech praise: %d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("speech praise: ok\n");
    return 0;
}
