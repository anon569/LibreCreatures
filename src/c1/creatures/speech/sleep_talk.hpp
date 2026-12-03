#pragma once

#include "memories.hpp"
#include "planner.hpp"
#include "snapshot.hpp"
#include "speech_random.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace creatures1::creatures::speech {

// Row 13 (docs/extensions.md): a sleeping creature now and then thinks a
// word or two about its day, shown in a thought bubble.  Nobody hears it:
// no voice, no speech event, nothing learned.  Plain data and pure
// functions, so the rules are table tests.

// One strong moment of the creature's waking day: what it attended to and
// the strongest feeling it had then.
struct DayMoment {
    int category = -1;          // the attention category (1..39)
    std::uint32_t moniker = 0;  // the creature, for creature categories
    int feeling = -1;           // a drive (0..15) or kHappyFeeling
    std::uint8_t strength = 0;
};

// The feeling of a reward (said "happy", a row 11 word).
constexpr int kHappyFeeling = 16;
// The moments kept from one waking day.
constexpr std::size_t kDayMomentLimit = 4;
// A drive this strong makes a moment worth dreaming of.
constexpr std::uint8_t kDayMomentLevel = 0x60;
// ... when it rose at least this much while the creature attended the
// thing (a hunger it already had is not about what it looks at).
constexpr std::uint8_t kDayMomentRise = 0x20;
// Thoughts in one sleep, at most.
constexpr std::uint8_t kSleepThoughtLimit = 2;

// The moment of this waking update (strength 0 when there is none): the
// strongest feeling with a word (pain .. friendly; not tired or sleepy)
// that rose by kDayMomentRise or more since it began to attend the thing
// (`at_attention`: its drives then), or a reward, while it attends to
// something.
DayMoment notice_day_moment(
    const SpeechSnapshot& snapshot, std::uint32_t attended_moniker,
    const std::array<std::uint8_t, kDriveCount>& at_attention);

// Keeps `moment`: the same one again (same thing, same feeling) keeps the
// stronger strength; a new one takes a free place, or the place of the
// weakest when it is stronger.
void keep_day_moment(std::vector<DayMoment>& moments, const DayMoment& moment);

// An instinct being dreamed now (brain/instinct.hpp), as words see it.
struct DreamedInstinct {
    int action = -1;   // the decision it teaches (0..15)
    int drive = -1;    // a drive it reads, -1 for none
    int verdict = 0;   // +1 it is rewarded, -1 punished, 0 neither
};

// What it thinks: an instinct "push yes", a moment "food hungry", a memory
// (row 12) "Bob scared".  Empty when it has no words for it.
Utterance plan_instinct_thought(const DreamedInstinct& instinct,
                                const SpeechSnapshot& snapshot);
Utterance plan_moment_thought(const DayMoment& moment,
                              const SpeechSnapshot& snapshot);
Utterance plan_memory_thought(const Memory& memory,
                              const SpeechSnapshot& snapshot);

// One creature's sleep talk state.  Not saved.
struct SleepTalkState {
    bool asleep = false;
    std::uint32_t asleep_for = 0;  // updates since it fell asleep
    std::uint32_t next_at = 0;     // the update of the next thought
    std::uint8_t thoughts = 0;     // thoughts in this sleep
    bool instinct_thought = false; // it thought of an instinct this sleep
    std::vector<DayMoment> day;    // moments since it last woke
    const void* attending = nullptr;  // what it attends to (its motion link)
    std::array<std::uint8_t, kDriveCount> attention_drives{};  // drives then
    std::vector<Memory> dreamt;    // row 12 memories thought this sleep
};

// The pauses, from the urge's pause (urge_cooldown): the first thought
// waits about 20 s after falling asleep, the next about 90 s, at normal
// talkativeness.
std::uint32_t first_thought_wait(int urge_pause);
std::uint32_t thought_interval(int urge_pause);

// One update.  Falling asleep starts a sleep; waking forgets the day.
// True when a thought is due now (the next one is then scheduled); the
// caller counts it in `thoughts` when it had something to think.
bool step_sleep_talk(SleepTalkState& state, bool asleep, bool dead,
                     int urge_pause, SpeechRandom& random);

// Whether it may think of the instinct it is dreaming now: asleep, room
// for a thought, and none of an instinct yet this sleep.
bool may_think_of_instinct(const SleepTalkState& state);

// What to think now, from the day and (row 12) the memories: the stronger
// of the strongest moment and the strongest memory not yet thought this
// sleep.  Fills `moment_index` (or -1) and `memory_index` (or -1).
void choose_thought(const SleepTalkState& state,
                    const std::vector<Memory>* memories, int& moment_index,
                    int& memory_index);

}  // namespace creatures1::creatures::speech
