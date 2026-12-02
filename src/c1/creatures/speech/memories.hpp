#pragma once

#include "planner.hpp"
#include "snapshot.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace creatures1::creatures::speech {

// Row 12 (docs/extensions.md): a creature remembers what strongly happened
// to it and, now and then when it is calm and someone is near, tells it.
// Plain data and pure functions, so the rules are table tests; the creature
// keeps its memories in the speech store (speech_store.hpp).

enum class MemoryKind : std::uint8_t {
    hurt,        // a sudden pain from what it attended: "Fred pain Bob"
    praised,     // a reward beside something: "Fred like ball" ("yes")
    scolded,     // a punishment beside something: "Fred hate hand" ("no")
    frightened,  // a sudden fear of a creature: "Fred scared Bob"
    learned,     // a word it now says exactly: "Fred ball yes"
    baby,        // its own child, first seen: "Fred baby Bob"
};
constexpr std::size_t kMemoryKindCount = 6;

// The word of a kind in the speech store's file ("hurt", ...).
const char* memory_kind_name(MemoryKind kind);
bool memory_kind_from_name(const char* name, MemoryKind& kind);

struct Memory {
    MemoryKind kind = MemoryKind::hurt;
    // What it is about: an attention category (-1 for none), and the
    // creature's moniker when it was a creature (0 otherwise).  For
    // `learned`, `slot` is the word.
    int category = -1;
    std::uint32_t moniker = 0;
    std::uint8_t slot = 0;
    std::uint8_t strength = 0;  // how strong it is now, 1..255 (it fades)
    std::uint8_t told = 0;      // how many times it was told
};

// The memories a creature keeps; beyond them the faintest goes.
constexpr std::size_t kMemoryLimit = 8;
// A memory is told at most this many times.
constexpr std::uint8_t kTellLimit = 2;
// Every this many updates each memory loses a point of strength (about
// 70 s of world time at 1x: a memory of 0x60 fades in about two hours).
constexpr std::uint32_t kFadeUpdates = 200;
// The weakest event remembered.
constexpr std::uint8_t kMemorable = 0x30;
// A sudden rise of fear that counts.
constexpr std::uint8_t kFearJump = 0x30;
// Between two memories told: this many times the urge's pause, at least.
constexpr std::uint32_t kRecallPauseFactor = 10;

// How much a memory still matters: its strength, less for each time it
// was told.  0 when nothing is left.
int memory_weight(const Memory& memory);

// One step of fading (every kFadeUpdates): each memory loses a point, and
// one with nothing left is forgotten.
void fade_memories(std::vector<Memory>& memories);

// Keeps `memory`: the same event again (same kind, about the same) is
// strengthened and may be told again; a new one takes a free place, or
// the place of the faintest when it is stronger.  False when it was not
// kept.
bool remember_event(std::vector<Memory>& memories, const Memory& memory);

// The memorable events between the last snapshot (`before`) and this one.
// `attended_moniker` is the creature it attends to, 0 for none.  A first
// sight of its own child is not here (the caller knows parents).
std::vector<Memory> notice_events(const SpeechSnapshot& snapshot,
                                  const PlannerMemory& before,
                                  std::uint32_t attended_moniker);

// Calm enough to tell a memory: awake, alive, nothing pressing, unafraid.
bool calm_enough(const SpeechSnapshot& snapshot);

// The memory to tell now (the strongest left), nullptr for none.
const Memory* memory_to_tell(const std::vector<Memory>& memories);

// The sentence that tells `memory`, in the creature's own words; empty
// when it cannot be said (a baby without row 11's "baby").
Utterance plan_recall(const Memory& memory, const SpeechSnapshot& snapshot);

}  // namespace creatures1::creatures::speech
