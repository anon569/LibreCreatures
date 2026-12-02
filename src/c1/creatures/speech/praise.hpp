#pragma once

#include "planner.hpp"
#include "snapshot.hpp"

#include <cstdint>
#include <vector>

namespace creatures1::creatures::speech {

// Learning from biology (extension rows 7 and 8): rewards and parents shape
// how well a creature says its words.  Only the native reinforcement of the
// learned words changes, by the native rules, so the world file keeps its
// layout.

// Row 7: after a sentence, a short window in which the decision lobe's
// reward input rising (a pat, or anything else that rewards it, as the
// native brain shares reward) strengthens the words just said.
constexpr int kPraiseUpdates = 10;          // about 3.5 s at normal speed
constexpr std::uint32_t kPraiseStep = 0x18;  // the hand's matching word: 0x3c
// Punishment in the window never weakens a word; the urge pauses this many
// times longer instead.
constexpr int kScoldPauseFactor = 2;

// What the creature said, waiting for a reaction (SpeechState keeps it).
struct PraiseWindow {
    std::vector<std::uint8_t> slots;
    int updates_left = 0;
    // Just said: the reward the creature is reacting to came before it, so
    // the window starts at the next update.
    bool fresh = false;

    bool open() const { return updates_left > 0 && !slots.empty(); }
};

// Opens the window for `said`: each word once.
void open_praise_window(PraiseWindow& window, const Utterance& said);

enum class Feedback : std::uint8_t { none, praise, scold };

// The reaction to a sentence, from the reward and punishment inputs now and
// at the last update (the thresholds row 2 reacts to: a rise of 0x18 to at
// least 0x30).  Punishment wins over reward.  None while the genome's rules
// do not say which inputs those are.
Feedback feedback(const SpeechSnapshot& snapshot, const PlannerMemory& memory);

// One update of an open window: what the reaction to the sentence is, if
// any (the window then closes).  A window just opened waits one update.
// Asleep or dead, a reward praises nothing.
Feedback step_praise_window(PraiseWindow& window, const SpeechSnapshot& snapshot,
                            const PlannerMemory& memory);

// Row 8: the reinforcement step when a word is heard from a parent, where
// native uses 0x3c for the same word and 0x2d against a different one.
constexpr std::uint32_t kParentSameWordStep = 0x5a;
constexpr std::uint32_t kParentOtherWordStep = 0x44;

// Whether a creature with these parents' monikers hears `speaker` as its
// parent.  An unknown parent (0) is no one's.
bool is_parent(std::uint32_t speaker, std::uint32_t mother,
               std::uint32_t father);

}  // namespace creatures1::creatures::speech
