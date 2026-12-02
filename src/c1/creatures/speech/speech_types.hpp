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
};

const char* occasion_name(Occasion occasion);

}  // namespace creatures1::creatures::speech
