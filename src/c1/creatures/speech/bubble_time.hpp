#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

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
    return static_cast<std::uint8_t>(std::min<std::size_t>(
        kReadingBaseTicks + kReadingTicksPerCharacter * characters,
        kReadingLimitTicks));
}

// The lifetime to give a bubble showing `characters` characters whose
// native lifetime is `native_ticks` (0 lives for ever, and stays so).
constexpr std::uint8_t readable_bubble_ticks(std::uint8_t native_ticks,
                                             std::size_t characters) {
    return native_ticks == 0
               ? 0
               : std::max(native_ticks, reading_ticks(characters));
}

}  // namespace creatures1::creatures::speech
