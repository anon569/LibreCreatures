#pragma once

#include "../learned_words.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace creatures1::creatures::speech {

// Row 11: a second page of words on the learning computer.  The native
// computer teaches fourteen words (sleep .. right) into records 0x00..0x4f;
// the second page teaches fourteen more, each into a record of its own
// after the native 80 (kFirstExtraWordRecord onwards).  Those records are
// not in the world file: they live in the speech store (<world>.lcx).

constexpr std::size_t kExtraWordCount = 14;
constexpr std::size_t kFirstExtraWordRecord = 0x50;
constexpr std::size_t kExtraWordRecordEnd =
    kFirstExtraWordRecord + kExtraWordCount;

enum class ExtraWord : std::uint8_t {
    want,
    more,
    very,
    like,
    hate,
    happy,
    help,
    hello,
    thanks,
    buddy,
    who,
    where,
    play,
    baby,
};

constexpr bool is_extra_word_record(std::size_t record_index) {
    return record_index >= kFirstExtraWordRecord &&
           record_index < kExtraWordRecordEnd;
}

constexpr std::size_t extra_word_record(ExtraWord word) {
    return kFirstExtraWordRecord + static_cast<std::size_t>(word);
}

// What the second page shows, in page order (at most ten characters, the
// learning computer's word slot).
extern const std::array<const char*, kExtraWordCount> kExtraWordTexts;

using ExtraWordRecords = std::array<LearnedWordRecord, kExtraWordCount>;

// A newborn's first sounds for the fourteen words, as the native
// initializer gives the native 80 (Creature::initialize_learned_word_records):
// a word of the vocabulary banks of the creature's sex, of the class the
// word belongs to, at a weak strength (0x1e..0x32).  The bank and strength
// come from the moniker, so every creature has its own, the same each time.
void babble_extra_words(ExtraWordRecords& records, std::uint32_t moniker,
                        std::uint32_t classifier_base);

}  // namespace creatures1::creatures::speech
