#pragma once

#include "planner.hpp"
#include "snapshot.hpp"

#include <cstdint>

namespace creatures1::creatures::speech {

// The urge to speak (extension row 1): when a creature speaks, on top of
// the native occasions, which all stay.  A pure model over plain data.
//
// Each creature update (every fourth world tick) the urge grows with what
// matters to the creature now -- a pressing drive, a sudden rise of a drive
// (pain most), reward or punishment arriving, a creature or the
// hand newly attended, its own name heard -- and fades by a sixteenth.
// When it passes the threshold and the creature has not just spoken, the
// creature speaks and the urge starts again from nothing.  A creature with
// nobody in earshot gains half as fast, unless it is lonely: a lonely
// creature calls out anyway.  A content creature gains nothing and stays
// quiet.  Asleep or dead, it has no urge.

enum class Talkativeness : std::uint8_t { quiet = 0, normal = 1, chatty = 2 };

struct UrgeSettings {
    Talkativeness talkativeness = Talkativeness::normal;
    // Row 10: the creature's own talkativeness around the setting, in
    // percent (personality.hpp); 0 keeps the setting's values.
    int talk_trait = 0;
};

// What happened since the last update that the snapshot cannot show.
struct UrgeEvents {
    bool heard_own_name = false;
    // Creatures within earshot (the native speech range), -1 if unknown.
    int listeners = -1;
};

struct UrgeState {
    int urge = 0;
    int cooldown = 0;          // updates before it may speak again
    int last_attended = -1;    // attention category at the last update
    // The repetition guard: the last sentence the urge said, when, and how
    // much it mattered then.
    Utterance last_said{};
    std::uint32_t last_said_update = 0;
    std::uint32_t updates = 0;
};

// Tuning (lab calibration pending; docs/extensions.md, row 1).
constexpr int kUrgeThreshold = 256;
constexpr int kQuietThreshold = 384;
constexpr int kChattyThreshold = 160;
constexpr int kCooldownUpdates = 40;   // about 14 s of world time at 1x
constexpr int kQuietCooldownUpdates = 80;
constexpr int kChattyCooldownUpdates = 20;
constexpr int kRepeatUpdates = 150;    // about 54 s
constexpr int kRepeatScoreRise = 0x20;
constexpr int kNewCompanyGain = 48;
constexpr int kOwnNameGain = 64;

int urge_threshold(const UrgeSettings& settings);
int urge_cooldown(const UrgeSettings& settings);

// How much the urge grows this update.
int urge_gain(const SpeechSnapshot& snapshot, const PlannerMemory& memory,
              const UrgeState& state, const UrgeEvents& events);

// One update: grows and fades the urge, and says whether to speak now.  It
// does not plan the sentence; the caller plans it and calls
// accept_utterance() or decline_utterance().
bool step_urge(UrgeState& state, const SpeechSnapshot& snapshot,
               const PlannerMemory& memory, const UrgeEvents& events,
               const UrgeSettings& settings);

// The repetition guard: false when `planned` is the sentence the urge said
// last, not long ago, and its reason has not grown since.
bool worth_saying(const UrgeState& state, const Utterance& planned);

// After the urge spoke `said`.
void accept_utterance(UrgeState& state, const Utterance& said,
                      const UrgeSettings& settings);
// After it had nothing worth saying: half the urge stays.
void decline_utterance(UrgeState& state);
// After the creature spoke on a native occasion: the urge starts again, so
// the two never come one on top of the other.
void note_native_speech(UrgeState& state, const UrgeSettings& settings);

}  // namespace creatures1::creatures::speech
