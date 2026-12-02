#include "memories.hpp"

#include <algorithm>
#include <cstring>

namespace creatures1::creatures::speech {

namespace {

constexpr std::size_t kPain = 0;
constexpr std::size_t kFear = 9;

// Word priorities, as the planner's: the name and the event's own words
// stay longest.
constexpr std::uint8_t kName = 4;
constexpr std::uint8_t kAbout = 5;
constexpr std::uint8_t kEvent = 6;

// Each telling takes this much off what is left of a memory.
constexpr int kToldWear = 0x20;

constexpr const char* kKindNames[kMemoryKindCount] = {
    "hurt", "praised", "scolded", "frightened", "learned", "baby"};

bool same_event(const Memory& a, const Memory& b) {
    return a.kind == b.kind && a.category == b.category &&
           a.moniker == b.moniker && a.slot == b.slot;
}

void add(Utterance& u, std::size_t slot, std::uint8_t priority,
         std::uint32_t name_of = 0) {
    PlannedWord word;
    word.slot = static_cast<std::uint8_t>(slot);
    word.priority = priority;
    word.name_of = name_of;
    u.words.push_back(word);
}

// "like" and "hate" stand in for "yes" and "no" once the creature can say
// them; never both, as one could be taken for the other.
bool knows(const SpeechSnapshot& snapshot, std::size_t slot) {
    return snapshot.word_strength[slot] >= kKnownWord;
}

bool has_category(int category) {
    return category > 0 && category < static_cast<int>(kCategoryCount);
}

}  // namespace

const char* memory_kind_name(MemoryKind kind) {
    const auto index = static_cast<std::size_t>(kind);
    return index < kMemoryKindCount ? kKindNames[index] : "?";
}

bool memory_kind_from_name(const char* name, MemoryKind& kind) {
    for (std::size_t i = 0; i < kMemoryKindCount; ++i) {
        if (name != nullptr && std::strcmp(name, kKindNames[i]) == 0) {
            kind = static_cast<MemoryKind>(i);
            return true;
        }
    }
    return false;
}

int memory_weight(const Memory& memory) {
    return std::max(
        static_cast<int>(memory.strength) - kToldWear * memory.told, 0);
}

void fade_memories(std::vector<Memory>& memories) {
    for (Memory& memory : memories) {
        if (memory.strength > 0) {
            --memory.strength;
        }
    }
    memories.erase(std::remove_if(memories.begin(), memories.end(),
                                  [](const Memory& memory) {
                                      return memory.strength == 0;
                                  }),
                   memories.end());
}

bool remember_event(std::vector<Memory>& memories, const Memory& memory) {
    if (memory.strength == 0) {
        return false;
    }
    for (Memory& kept : memories) {
        if (same_event(kept, memory)) {
            // Again: as strong as the stronger of the two, and untold.
            kept.strength = std::max(kept.strength, memory.strength);
            kept.told = 0;
            return true;
        }
    }
    if (memories.size() < kMemoryLimit) {
        memories.push_back(memory);
        return true;
    }
    auto faintest = std::min_element(
        memories.begin(), memories.end(),
        [](const Memory& a, const Memory& b) {
            return memory_weight(a) < memory_weight(b);
        });
    if (memory_weight(*faintest) >= memory.strength) {
        return false;
    }
    *faintest = memory;
    return true;
}

std::vector<Memory> notice_events(const SpeechSnapshot& snapshot,
                                  const PlannerMemory& before,
                                  std::uint32_t attended_moniker) {
    std::vector<Memory> events;
    if (!before.valid || snapshot.dead || snapshot.asleep) {
        return events;
    }
    const int attended = snapshot.attended_category;
    if (!has_category(attended)) {
        // Every memory is about something it attended to.
        return events;
    }
    const std::uint32_t who =
        is_creature_category(attended) ? attended_moniker : 0;
    auto note = [&](MemoryKind kind, int strength) {
        if (strength < kMemorable) {
            return;
        }
        Memory m;
        m.kind = kind;
        m.category = attended;
        m.moniker = who;
        m.strength = static_cast<std::uint8_t>(std::min(strength, 0xff));
        events.push_back(m);
    };
    const int pain_rise =
        static_cast<int>(snapshot.drives[kPain]) - before.drives[kPain];
    if (pain_rise >= kPainJump) {
        note(MemoryKind::hurt, pain_rise);
    }
    const int fear_rise =
        static_cast<int>(snapshot.drives[kFear]) - before.drives[kFear];
    if (fear_rise >= kFearJump && is_creature_category(attended)) {
        note(MemoryKind::frightened, fear_rise);
    }
    if (snapshot.reinforcement_known) {
        if (snapshot.punishment >= kSignalLevel &&
            snapshot.punishment >= before.punishment + kSignalRise) {
            note(MemoryKind::scolded, snapshot.punishment);
        } else if (snapshot.reward >= kSignalLevel &&
                   snapshot.reward >= before.reward + kSignalRise) {
            note(MemoryKind::praised, snapshot.reward);
        }
    }
    return events;
}

bool calm_enough(const SpeechSnapshot& snapshot) {
    return !snapshot.dead && !snapshot.asleep &&
           snapshot.drives[dominant_drive(snapshot)] < kPressingDrive;
}

const Memory* memory_to_tell(const std::vector<Memory>& memories) {
    const Memory* best = nullptr;
    int best_weight = 0;
    for (const Memory& memory : memories) {
        if (memory.told >= kTellLimit) {
            continue;
        }
        const int weight = memory_weight(memory);
        if (weight > best_weight) {
            best = &memory;
            best_weight = weight;
        }
    }
    return best;
}

Utterance plan_recall(const Memory& memory, const SpeechSnapshot& snapshot) {
    Utterance u;
    const bool extra = snapshot.extra_words;
    const bool about = has_category(memory.category);
    auto add_about = [&]() {
        if (about) {
            add(u, category_word_slot(static_cast<std::size_t>(memory.category)),
                kAbout, memory.moniker);
            u.object_category = memory.category;
        }
    };
    switch (memory.kind) {
    case MemoryKind::hurt:
        add(u, kNameSlot, kName);
        add(u, kFirstFeelingSlot + kPain, kEvent);
        add_about();
        u.drive = static_cast<int>(kPain);
        break;
    case MemoryKind::praised:
        add(u, kNameSlot, kName);
        add(u, extra && knows(snapshot, kLikeSlot) ? kLikeSlot : kYesSlot,
            kEvent);
        add_about();
        break;
    case MemoryKind::scolded:
        add(u, kNameSlot, kName);
        add(u, extra && knows(snapshot, kHateSlot) ? kHateSlot : kNoSlot,
            kEvent);
        add_about();
        break;
    case MemoryKind::frightened:
        add(u, kNameSlot, kName);
        add(u, kFirstFeelingSlot + kFear, kEvent);
        add_about();
        u.drive = static_cast<int>(kFear);
        break;
    case MemoryKind::learned:
        // Not "like" or "hate": "Fred like yes" would put one beside "yes".
        if (memory.slot >= kSpokenWordCount || memory.slot == kNameSlot ||
            (memory.slot >= kWordCount && !extra) ||
            memory.slot == kLikeSlot || memory.slot == kHateSlot) {
            return Utterance{};
        }
        add(u, kNameSlot, kName);
        add(u, memory.slot, kAbout);
        add(u, kYesSlot, kEvent);
        break;
    case MemoryKind::baby:
        if (!extra) {
            return Utterance{};
        }
        add(u, kNameSlot, kName);
        add(u, kBabySlot, kEvent);
        add_about();
        break;
    }
    u.frame = Frame::recall;
    u.score = 0x40;
    return u;
}

}  // namespace creatures1::creatures::speech
