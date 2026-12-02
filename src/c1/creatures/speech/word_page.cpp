#include "word_page.hpp"

#include "speech_types.hpp"

#include <cstdio>

namespace creatures1::creatures::speech {

static_assert(kSpokenWordCount == kExtraWordRecordEnd);
static_assert(kWantSlot == extra_word_record(ExtraWord::want));
static_assert(kBabySlot == extra_word_record(ExtraWord::baby));
static_assert(kWhoSlot == extra_word_record(ExtraWord::who));
static_assert(kBuddySlot == extra_word_record(ExtraWord::buddy));

const std::array<const char*, kExtraWordCount> kExtraWordTexts{{
    "want", "more", "very", "like", "hate", "happy", "help", "hello",
    "thanks", "buddy", "who", "where", "play", "baby",
}};

namespace {

// The vocabulary class of each word (VocabularyWordBank::word_N): the
// actions, objects, drives and the rest, as the native records are split.
constexpr std::array<std::uint8_t, kExtraWordCount> kExtraWordClass{{
    0,  // want: an action
    3,  // more
    3,  // very
    2,  // like: a feeling, as the drives
    2,  // hate
    2,  // happy
    0,  // help
    3,  // hello
    3,  // thanks
    1,  // buddy: a thing, as the objects
    3,  // who
    3,  // where
    0,  // play
    1,  // baby
}};

// A well-mixed 32-bit hash (the finalizer of MurmurHash3).
std::uint32_t mix(std::uint32_t value) {
    value ^= value >> 16;
    value *= 0x85ebca6bu;
    value ^= value >> 13;
    value *= 0xc2b2ae35u;
    value ^= value >> 16;
    return value;
}

const char* bank_word(const VocabularyWordBank& bank, int word_class) {
    switch (word_class) {
    case 0:
        return bank.word_0;
    case 1:
        return bank.word_1;
    case 2:
        return bank.word_2;
    case 3:
        return bank.word_3;
    default:
        return bank.word_4;
    }
}

}  // namespace

void babble_extra_words(ExtraWordRecords& records, std::uint32_t moniker,
                        std::uint32_t classifier_base) {
    // The same split as the native initializer.
    const std::size_t partition =
        (classifier_base & 0xffff0000u) != 0x04010000u ? 4u : 0u;
    for (std::size_t i = 0; i < kExtraWordCount; ++i) {
        const std::uint32_t h =
            mix(moniker ^ (0x9e3779b9u * static_cast<std::uint32_t>(i + 1)));
        const VocabularyWordBank& bank =
            kRandomizedVocabularyBanks[partition + (h & 3u)];
        const char* word = bank_word(bank, kExtraWordClass[i]);
        LearnedWordRecord& record = records[i];
        record = LearnedWordRecord{};
        std::snprintf(record.recognized_word, sizeof record.recognized_word,
                      "%s", word != nullptr ? word : "");
        std::snprintf(record.response_word, sizeof record.response_word, "%s",
                      word != nullptr ? word : "");
        record.reinforcement = 0x1eu + (h >> 8) % 0x15u;
    }
}

}  // namespace creatures1::creatures::speech
