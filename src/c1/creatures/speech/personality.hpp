#pragma once

#include "speech_store.hpp"

#include <cstdint>

namespace creatures1::creatures::speech {

// Row 10: how talkative a creature is, around the world's setting
// (SpeechTalkativeness), inherited from its parents.  In percent: +20
// speaks at 80% of the urge and pause the setting gives, -20 at 120%.
//
// Every value is worked out from monikers, never from the game's random
// numbers, so the native simulation draws exactly what it always did, and
// the same egg always hatches the same creature.

constexpr int kTalkTraitLimit = 30;

// A creature with no known parents: spread around 0, from -10 to +10.
int talk_trait_from_moniker(std::uint32_t moniker);

// The mean of the parents' traits, now and then nudged a little either way
// (a mutation, from the child's moniker), within the limit.
int inherited_talk_trait(int mother, int father, std::uint32_t child);

// The trait of `moniker`, worked out the first time and kept in `store`:
// inherited when a parent is known (a parent never seen counts as one with
// no known parents), from the moniker otherwise.  0 for moniker 0.
int talk_trait(SpeechStore& store, std::uint32_t moniker,
               std::uint32_t mother, std::uint32_t father);

// `base` (a threshold or a pause, in updates) for a creature with `trait`:
// chattier creatures need less urge and pause less.  Never below 1.
int apply_talk_trait(int base, int trait);

}  // namespace creatures1::creatures::speech
