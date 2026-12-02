#pragma once

#include "../../world/geometry.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace creatures1::creatures::speech {

// Row 14 (docs/extensions.md): a speech or thought bubble stays up long
// enough to read.  Natively a spoken bubble lives as long as its voice
// plus 5 ticks, and that voice is only measured while creature voices are
// on: with them muted every bubble is gone after 5 ticks (0.45 s).  The
// reading time is 20 ticks (1.8 s) plus 2 ticks a character, at most
// 70 ticks (6.3 s); a bubble already longer than that keeps its own time.

constexpr std::uint8_t kReadingBaseTicks = 20;
constexpr std::uint8_t kReadingTicksPerCharacter = 2;
constexpr std::uint8_t kReadingLimitTicks = 70;

constexpr std::uint8_t reading_ticks(std::size_t characters) {
    return static_cast<std::uint8_t>((std::min<std::size_t>)(
        kReadingBaseTicks + kReadingTicksPerCharacter * characters,
        kReadingLimitTicks));
}

// The lifetime to give a bubble showing `characters` characters whose
// native lifetime is `native_ticks` (0 lives for ever, and stays so).
constexpr std::uint8_t readable_bubble_ticks(std::uint8_t native_ticks,
                                             std::size_t characters) {
    return native_ticks == 0
               ? 0
               : (std::max)(native_ticks, reading_ticks(characters));
}

// Row 14, where the bubble goes.  Natively a bubble goes on the side of
// its creature toward the middle of the view.  Bubbles that stay up longer
// meet more often: a reply comes while the first sentence is still up, and
// covers it when the two creatures stand close.  So a creature's bubble
// goes to its other side when the usual side would cover another bubble,
// and the other side does not and lies inside the view.  (A creature's own
// older bubble is ended by its new one, so it is not in `others`.)
constexpr int kBubbleWidth = 164;  // syst.spr frames 9 to 12
constexpr int kBubbleHeight = 25;

inline bool bubbles_overlap(const world::WorldRect& a,
                            const world::WorldRect& b) {
    return a.min_x <= b.max_x && b.min_x <= a.max_x && a.min_y <= b.max_y &&
           b.min_y <= a.max_y;
}

// The box of a bubble whose top left corner is (`x`, `y`).
inline world::WorldRect bubble_box(int x, int y) {
    return {x, y, x + kBubbleWidth - 1, y + kBubbleHeight - 1};
}

// Whether the bubble goes on the right: `native_right` is the native
// choice; `right` and `left` the two places; `others` the bubbles up now.
inline bool readable_bubble_on_right(
    bool native_right, const world::WorldRect& right,
    const world::WorldRect& left, const std::vector<world::WorldRect>& others,
    int view_left, int view_right) {
    const auto covers = [&others](const world::WorldRect& box) {
        return std::any_of(others.begin(), others.end(),
                           [&box](const world::WorldRect& other) {
                               return bubbles_overlap(box, other);
                           });
    };
    const world::WorldRect& usual = native_right ? right : left;
    const world::WorldRect& other = native_right ? left : right;
    if (!covers(usual) || covers(other) || other.min_x < view_left ||
        other.max_x > view_right) {
        return native_right;
    }
    return !native_right;
}

}  // namespace creatures1::creatures::speech
