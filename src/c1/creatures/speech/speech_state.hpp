#pragma once

#include "speech_random.hpp"
#include "speech_types.hpp"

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
