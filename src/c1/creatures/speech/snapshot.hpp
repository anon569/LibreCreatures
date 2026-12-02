#pragma once

#include "speech_types.hpp"

#include <array>
#include <cstdint>

namespace creatures1::creatures {
class Creature;
}

namespace creatures1::creatures::speech {

// What the speech planner may know about a creature at one moment: plain
// data copied from the creature, so the planner never sees the Creature and
// a test can write a case as a table.
struct SpeechSnapshot {
    std::array<std::uint8_t, kDriveCount> drives{};
    // The action the creature is doing (its decision lobe's chosen and
    // runnable action), -1 for none.
    int action = -1;
    // The attention category (0..39) of what it attends to, -1 for nothing.
    int attended_category = -1;
    bool asleep = false;
    bool dead = false;
    // Each learned word's reinforcement (0..255), the second page's words
    // (row 11) after the native 80.
    std::array<std::uint8_t, kSpokenWordCount> word_strength{};
    // Row 11: the creature has the second page's words, so a sentence may
    // say them (babbled until they are taught, as native words are).
    bool extra_words = false;
    // How much each category of object has relieved each drive (the
    // goal-direction weights the creature learned from its own stimuli).
    std::array<std::array<std::int32_t, kDriveCount>, kCategoryCount>
        goal_weights{};
    // The decision lobe's reward and punishment inputs now
    // (reinforcement_signal.hpp); 0 when the genome's rules do not say.
    bool reinforcement_known = false;
    std::uint8_t reward = 0;
    std::uint8_t punishment = 0;
};

// The strongest drive (the earlier one on a tie, as native's
// SpeakDominantDrivePhrase picks).
std::size_t dominant_drive(const SpeechSnapshot& snapshot);

// Copies a creature's state.  `attended_category` is the attention category
// of its motion link (-1 for none), which only the runtime can classify.
SpeechSnapshot take_speech_snapshot(const Creature& creature,
                                    int attended_category);

}  // namespace creatures1::creatures::speech
