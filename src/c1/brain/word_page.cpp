#include "word_page.hpp"

#include "../creatures/speech/word_page.hpp"

#include <algorithm>
#include <cstring>

namespace creatures1::brain {

const std::array<std::uint32_t, kComputerWordCount> kComputerFirstPageValues{{
    0x09,  // sleep
    0x4a,  // look
    0x01,  // push
    0x02,  // pull
    0x03,  // stop
    0x48,  // yes
    0x49,  // no
    0x04,  // come
    0x05,  // run
    0x06,  // get
    0x07,  // drop
    0x4b,  // what
    0x0a,  // left
    0x0b,  // right
}};

static_assert(kComputerWordCount == creatures::speech::kExtraWordCount);
static_assert(kFirstSecondPageWordValue ==
              creatures::speech::kFirstExtraWordRecord);

bool is_learning_computer(const Blackboard& board) {
    if (board.second_page_shown()) {
        return false;
    }
    for (std::size_t i = 0; i < kComputerWordCount; ++i) {
        if (board.word_value(i) != kComputerFirstPageValues[i]) {
            return false;
        }
    }
    return true;
}

void second_page_words(const Blackboard& board,
                       const std::array<std::string, kComputerWordCount>& texts,
                       std::array<BlackboardWord, Blackboard::kWordCount>& words,
                       std::array<std::uint32_t, Blackboard::kWordCount>& values) {
    for (std::size_t i = 0; i < Blackboard::kWordCount; ++i) {
        words[i] = board.word(i);
        values[i] = board.word_value(i);
    }
    for (std::size_t i = 0; i < kComputerWordCount; ++i) {
        const std::string& text = texts[i].empty()
                                      ? std::string(creatures::speech::kExtraWordTexts[i])
                                      : texts[i];
        BlackboardWord& word = words[i];
        word.text.fill('\0');
        std::memcpy(word.text.data(), text.data(),
                    std::min(text.size(), word.text.size() - 1));
        values[i] = kFirstSecondPageWordValue + static_cast<std::uint32_t>(i);
    }
}

namespace {

// The inks of the pictures' rows (the screen's greens, and the reds of the
// native "stop" picture).
std::uint8_t picture_ink(char code) {
    switch (code) {
    case 'B':
        return 26;  // the screen's ground
    case ',':
        return 25;
    case '-':
        return 30;
    case '+':
        return 52;
    case '#':
        return 87;
    case 'o':
        return 84;
    case '~':
        return 28;
    case 'r':
        return 102;
    case 'R':
        return 108;
    case 'X':
        return 126;
    default:
        return 0;
    }
}

constexpr int kDrawnWidth = 34;   // the last two columns stay clear
constexpr int kDrawnHeight = 34;  // the last row stays ground

}  // namespace

bool draw_word_page_picture(std::size_t index, const ComputerFrame& frame,
                            std::uint8_t* out) {
    if (index >= kWordPagePictures.size() || out == nullptr) {
        return false;
    }
    for (int y = 0; y < kPictureHeight; ++y) {
        for (int x = 0; x < kPictureWidth; ++x) {
            out[y * kPictureWidth + x] = x < kDrawnWidth ? 26 : 0;
        }
    }
    const WordPagePicture& picture = kWordPagePictures[index];
    for (std::size_t p = 0; p < picture.part_count && p < picture.parts.size();
         ++p) {
        const WordPagePart& part = picture.parts[p];
        const std::uint8_t* source = frame ? frame(part.frame) : nullptr;
        if (source == nullptr) {
            return false;
        }
        for (int y = part.top; y < part.bottom; ++y) {
            for (int x = part.left; x < part.right; ++x) {
                const int source_x = part.mirror ? kDrawnWidth - 1 - x : x;
                std::uint8_t value = source[y * kPictureWidth + source_x];
                if (value == 0) {
                    value = 26;  // a clear pixel inside the picture: ground
                }
                if (part.over && value == 26) {
                    continue;
                }
                const int to_x = x + part.dx;
                const int to_y = y + part.dy;
                if (to_x >= 0 && to_x < kDrawnWidth && to_y >= 0 &&
                    to_y < kDrawnHeight) {
                    out[to_y * kPictureWidth + to_x] = value;
                }
            }
        }
    }
    for (std::size_t r = 0; r < picture.row_count; ++r) {
        const char* row = picture.rows[r];
        const int y = (row[0] - '0') * 10 + (row[1] - '0');
        if (y < 0 || y >= kDrawnHeight) {
            continue;
        }
        const char* pixels = row + 3;
        for (int x = 0; x < kDrawnWidth && pixels[x] != '\0'; ++x) {
            if (pixels[x] == '.') {
                continue;
            }
            out[y * kPictureWidth + x] = picture_ink(pixels[x]);
        }
    }
    return true;
}

namespace {

// The key's paint: the stone buttons above the screen (light face, dark
// rim), and the red of their arrows.
constexpr std::uint8_t kKeyRim = 156;
constexpr std::uint8_t kKeyHighlight = 241;
constexpr std::uint8_t kKeyFace = 227;
constexpr std::uint8_t kKeyFaceFleck = 240;
constexpr std::uint8_t kKeyShade = 198;
constexpr std::uint8_t kKeyDeepShade = 62;
constexpr std::uint8_t kKeyLit = 126;
constexpr std::uint8_t kStoneShadow = 121;

constexpr const char* kOne[] = {"..#.", ".##.", "..#.", "..#.", "..#.", ".###"};
constexpr const char* kTwo[] = {".##.", "#..#", "...#", "..#.", ".#..", "####"};

}  // namespace

void draw_page_key(int shown_page, bool pressed, std::uint8_t* out) {
    constexpr int w = kPageKeyWidth;
    constexpr int h = kPageKeyHeight;
    constexpr int stride = kPageKeyDrawnWidth;
    std::fill(out, out + kPageKeyDrawnWidth * kPageKeyDrawnHeight, 0);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            std::uint8_t c = 0;
            if (y == 0 || x == 0) {
                c = pressed ? kKeyDeepShade : kKeyRim;
            } else if (y == h - 1 || x == w - 1) {
                c = pressed ? kKeyRim : kKeyDeepShade;
            } else if (y == h - 2 || x == w - 2) {
                c = pressed ? kKeyFace : kKeyShade;
            } else if (y == 1 || x == 1) {
                c = pressed ? kKeyShade : kKeyHighlight;
            } else {
                c = (x + y) % 7 != 0 ? kKeyFace : kKeyFaceFleck;
            }
            out[y * stride + x] = c;
        }
    }
    // Rounded corners.
    out[0] = 0;
    out[w - 1] = 0;
    out[(h - 1) * stride] = 0;
    out[(h - 1) * stride + w - 1] = 0;
    const int sink = pressed ? 1 : 0;
    auto glyph = [&](const char* const* rows, int left, bool lit) {
        for (int yy = 0; yy < 6; ++yy) {
            for (int xx = 0; xx < 4; ++xx) {
                if (rows[yy][xx] == '#') {
                    out[(2 + sink + yy) * stride + left + sink + xx] =
                        lit ? kKeyLit : kKeyShade;
                }
            }
        }
    };
    glyph(kOne, 5, shown_page == 1);
    glyph(kTwo, 18, shown_page == 2);
    // The groove between the halves.
    for (int y = 2; y < h - 2; ++y) {
        out[y * stride + 13] = kKeyShade;
        out[y * stride + 14] = kKeyHighlight;
    }
    if (!pressed) {
        // Its shadow on the stone.
        for (int x = 2; x <= w; ++x) {
            out[h * stride + x] = kStoneShadow;
        }
        for (int y = 2; y < h; ++y) {
            out[y * stride + w] = kStoneShadow;
        }
    }
}

}  // namespace creatures1::brain
