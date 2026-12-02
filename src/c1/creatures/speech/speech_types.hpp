#pragma once

#include <cstddef>
#include <cstdint>

namespace creatures1::creatures::speech {

// The native learned-word bank (docs/creatures.md, "Words"): 80 records,
// grouped by meaning.
constexpr std::size_t kWordCount = 0x50;
constexpr std::size_t kDriveCount = 16;
constexpr std::size_t kCategoryCount = 40;

constexpr std::size_t kFirstVerbSlot = 0x00;     // 0x00..0x0f
constexpr std::size_t kNameSlot = 0x10;          // the creature's own name
constexpr std::size_t kFirstNounSlot = 0x11;     // 0x11..0x37
constexpr std::size_t kLastNounSlot = 0x37;
constexpr std::size_t kFirstFeelingSlot = 0x38;  // 0x38 + drive
constexpr std::size_t kYesSlot = 0x48;
constexpr std::size_t kNoSlot = 0x49;
constexpr std::size_t kLookSlot = 0x4a;
constexpr std::size_t kWhatSlot = 0x4b;

// Row 11: the learning computer's second page of words, in records after
// the native 80 (word_page.hpp).  A sentence says them only when its
// snapshot has them (SpeechSnapshot::extra_words).
constexpr std::size_t kSpokenWordCount = 0x5e;
constexpr std::size_t kWantSlot = 0x50;
constexpr std::size_t kMoreSlot = 0x51;
constexpr std::size_t kVerySlot = 0x52;
constexpr std::size_t kLikeSlot = 0x53;
constexpr std::size_t kHateSlot = 0x54;
constexpr std::size_t kHappySlot = 0x55;
constexpr std::size_t kHelpSlot = 0x56;
constexpr std::size_t kHelloSlot = 0x57;
constexpr std::size_t kThanksSlot = 0x58;
constexpr std::size_t kBuddySlot = 0x59;
constexpr std::size_t kWhoSlot = 0x5a;
constexpr std::size_t kWhereSlot = 0x5b;
constexpr std::size_t kPlaySlot = 0x5c;
constexpr std::size_t kBabySlot = 0x5d;

// The word of attention category `category` (0..39); category 0 reads the
// name slot, as native does.
constexpr std::size_t category_word_slot(std::size_t category) {
    return kNameSlot + category;
}

// Why a creature speaks.  The native occasions keep their native phrase
// unless a speech extension row says otherwise.
enum class Occasion : std::uint8_t {
    script,       // a CAOS script: `sayn` (the Say Need scripts)
    spontaneous,  // native: the 1-in-6 roll when the action changes
    asked_what,   // native: it heard "what"
    echo,         // native: it repeats a word it was just taught
    urge,         // extension: its own urge to speak
    answer,       // extension: it answers what the hand said
    conversation, // extension: it asks, answers or corrects another creature
    recall,       // extension: it tells something that happened to it
    dream,        // extension: words it thinks in its sleep (row 13)
};

const char* occasion_name(Occasion occasion);

}  // namespace creatures1::creatures::speech
