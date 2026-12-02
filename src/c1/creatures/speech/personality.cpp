#include "personality.hpp"

#include <algorithm>

namespace creatures1::creatures::speech {

namespace {

// A well-mixed 32-bit hash (the finalizer of MurmurHash3).
std::uint32_t mix(std::uint32_t value) {
    value ^= value >> 16;
    value *= 0x85ebca6bu;
    value ^= value >> 13;
    value *= 0xc2b2ae35u;
    value ^= value >> 16;
    return value;
}

int parent_trait(SpeechStore& store, std::uint32_t parent) {
    if (const CreatureRecord* known = store.find(parent)) {
        if (known->has_talk) {
            return known->talk;
        }
    }
    return talk_trait_from_moniker(parent);
}

}  // namespace

int talk_trait_from_moniker(std::uint32_t moniker) {
    const std::uint32_t h = mix(moniker ^ 0x7a1c5e3du);
    // Two dice from 0 to 10: most creatures near the middle.
    return static_cast<int>(h % 11u) + static_cast<int>((h >> 8) % 11u) - 10;
}

int inherited_talk_trait(int mother, int father, std::uint32_t child) {
    int trait = mother + father;
    // Halved toward zero either way.
    trait = trait >= 0 ? trait / 2 : -((-trait) / 2);
    const std::uint32_t h = mix(child ^ 0x3c6ef372u);
    switch (h % 16u) {
    case 0:
        trait -= 5;
        break;
    case 1:
        trait += 5;
        break;
    case 2:
    case 3:
        trait -= 2;
        break;
    case 4:
    case 5:
        trait += 2;
        break;
    default:
        break;
    }
    return std::clamp(trait, -kTalkTraitLimit, kTalkTraitLimit);
}

int talk_trait(SpeechStore& store, std::uint32_t moniker, std::uint32_t mother,
               std::uint32_t father) {
    if (moniker == 0) {
        return 0;
    }
    if (const CreatureRecord* known = store.find(moniker)) {
        if (known->has_talk) {
            return known->talk;
        }
    }
    int trait = 0;
    if (mother == 0 && father == 0) {
        trait = talk_trait_from_moniker(moniker);
    } else {
        trait = inherited_talk_trait(
            mother != 0 ? parent_trait(store, mother)
                        : talk_trait_from_moniker(moniker),
            father != 0 ? parent_trait(store, father)
                        : talk_trait_from_moniker(moniker),
            moniker);
    }
    CreatureRecord& record = store.record(moniker);
    record.has_talk = true;
    record.talk = trait;
    return trait;
}

int apply_talk_trait(int base, int trait) {
    trait = std::clamp(trait, -kTalkTraitLimit, kTalkTraitLimit);
    return std::max(1, base * (100 - trait) / 100);
}

}  // namespace creatures1::creatures::speech
