#pragma once

#include "blackboard.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

namespace creatures1::brain {

// Not native (docs/extensions.md, row 11): the second page of the learning
// computer.  The computer is the world's Blackboard whose first fourteen
// slots teach the native words (sleep .. right); its second page teaches
// the fourteen of speech::kExtraWordTexts into records 0x50..0x5d, and a
// "1|2" key under its lamps turns the page.  This file holds what does not
// depend on Windows: which board is the computer, the second page's words,
// its pictures and the key.

constexpr std::size_t kComputerWordCount = 14;
constexpr std::uint32_t kFirstSecondPageWordValue = 0x50;

// The record values of the native computer's fourteen slots.
extern const std::array<std::uint32_t, kComputerWordCount>
    kComputerFirstPageValues;

// Whether `board` is the learning computer, as the world file has it: the
// first page shown and its fourteen slots teaching the native words.
bool is_learning_computer(const Blackboard& board);

// The second page's words: `texts` (empty ones take the default word) in
// slots 0..13 with the values 0x50.., and the first page's last two slots
// (unused by the computer) unchanged.
void second_page_words(const Blackboard& board,
                       const std::array<std::string, kComputerWordCount>& texts,
                       std::array<BlackboardWord, Blackboard::kWordCount>& words,
                       std::array<std::uint32_t, Blackboard::kWordCount>& values);

// --- Pictures ---------------------------------------------------------------

// The screen pictures are frames 1..56 of the computer's sprite file
// (comp.spr): four per word, 36 x 35 pixels.
constexpr int kPictureWidth = 36;
constexpr int kPictureHeight = 35;
constexpr std::size_t kFirstPictureFrame = 1;
constexpr std::size_t kWordPagePictureCount = kComputerWordCount * 4;
// The computer's sprite file has at least this many frames.
constexpr std::size_t kComputerFrameCount = 70;

// A rectangle of one of the computer's own frames, copied first.
struct WordPagePart {
    std::uint8_t frame = 0;      // comp.spr frame
    bool mirror = false;         // left to right, about the picture's middle
    bool over = false;           // its ground left out (another figure behind)
    std::int8_t dx = 0;
    std::int8_t dy = 0;
    std::uint8_t left = 0;
    std::uint8_t top = 0;
    std::uint8_t right = 0;
    std::uint8_t bottom = 0;
};

struct WordPagePicture {
    std::array<WordPagePart, 2> parts{};
    std::uint8_t part_count = 0;
    const char* const* rows = nullptr;  // "RR pixels", see the pictures file
    std::size_t row_count = 0;
};

extern const std::array<WordPagePicture, kWordPagePictureCount>
    kWordPagePictures;

// The pixels (kPictureWidth x kPictureHeight palette indices) of a frame of
// the computer's sprite file, or nullptr when it cannot be read.
using ComputerFrame = std::function<const std::uint8_t*(std::size_t frame)>;

// Draws picture `index` (0..55: word * 4 + frame) into `out`
// (kPictureWidth x kPictureHeight).  False when a frame it copies could not
// be read.
bool draw_word_page_picture(std::size_t index, const ComputerFrame& frame,
                            std::uint8_t* out);

// --- The page key -------------------------------------------------------------

// The "1|2" key on the stone under the lamps: its place in the computer's
// body picture (part 0) and size, without its shadow.
constexpr int kPageKeyLeft = 33;
constexpr int kPageKeyTop = 118;
constexpr int kPageKeyWidth = 28;
constexpr int kPageKeyHeight = 11;
// The key with its shadow, as drawn.
constexpr int kPageKeyDrawnWidth = kPageKeyWidth + 1;
constexpr int kPageKeyDrawnHeight = kPageKeyHeight + 1;

// Draws the key into `out` (kPageKeyDrawnWidth x kPageKeyDrawnHeight, 0 is
// clear): the shown page's number red, the other's grey; `pressed` sinks it
// by a pixel for the moment it is clicked.
void draw_page_key(int shown_page, bool pressed, std::uint8_t* out);

// Whether a point of the computer's body picture is on the key.
constexpr bool on_page_key(int x, int y) {
    return x >= kPageKeyLeft && x < kPageKeyLeft + kPageKeyWidth &&
           y >= kPageKeyTop && y < kPageKeyTop + kPageKeyHeight;
}

}  // namespace creatures1::brain
