#pragma once

#include "conversation.hpp"
#include "planner.hpp"
#include "praise.hpp"
#include "sleep_talk.hpp"
#include "speech_random.hpp"
#include "speech_types.hpp"
#include "urge.hpp"

#include <array>
#include <cstdint>

namespace creatures1::creatures::speech {

// One creature's speech state for the extension.  Not saved: it lives in
// memory and starts afresh after a load, so the world file never changes.
struct SpeechState {
    // Why the creature is speaking now; set by OccasionScope around the
    // native call sites, `script` otherwise.
    Occasion occasion = Occasion::script;

    SpeechRandom random{};
    bool random_seeded = false;

    // Phrases said on any occasion, so the urge (row 1) knows when the
    // creature spoke natively.
    std::uint32_t phrases_said = 0;
    std::uint32_t phrases_seen_by_urge = 0;

    // Row 1: the urge to speak, and what the planner (row 2) remembers.
    UrgeState urge{};
    PlannerMemory memory{};
    bool heard_own_name = false;

    // Rows 5 and 6: what it remembers of the talk around it.
    ConversationMemory conversation{};

    // Row 7: the last sentence, waiting for praise.
    PraiseWindow praise{};

    // Row 12: the update from which it may tell a memory again (0: not
    // set yet).
    std::uint32_t recall_after = 0;
    // Row 13: its day, and the thoughts of this sleep.
    SleepTalkState sleep_talk{};
};

// Marks why a phrase is being said for the duration of a call.
class OccasionScope {
public:
    OccasionScope(SpeechState& state, Occasion occasion)
        : state_(state), previous_(state.occasion) {
        state_.occasion = occasion;
    }
    ~OccasionScope() { state_.occasion = previous_; }
    OccasionScope(const OccasionScope&) = delete;
    OccasionScope& operator=(const OccasionScope&) = delete;

private:
    SpeechState& state_;
    Occasion previous_;
};

}  // namespace creatures1::creatures::speech
