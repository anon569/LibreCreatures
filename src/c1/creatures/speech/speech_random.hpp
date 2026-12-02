#pragma once

#include <cstdint>

namespace creatures1::creatures::speech {

// The speech extension's own random numbers (SplitMix64).  The native game
// draws everything from the C runtime's rand(), and the order of those
// draws is part of what makes LibreCreatures match the original step for
// step.  The extension never calls rand(): with every speech row off, the
// CRT sequence stays exactly the native one.
class SpeechRandom {
public:
    SpeechRandom() = default;
    explicit SpeechRandom(std::uint64_t seed) : state_(seed) {}

    void seed(std::uint64_t value) { state_ = value; }

    std::uint64_t next() {
        std::uint64_t z = (state_ += 0x9e3779b97f4a7c15ull);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
        return z ^ (z >> 31);
    }

    // 0 .. bound-1; 0 when bound is 0.
    std::uint32_t below(std::uint32_t bound) {
        return bound == 0 ? 0u
                          : static_cast<std::uint32_t>(next() % bound);
    }

    // True with probability numerator / denominator.
    bool chance(std::uint32_t numerator, std::uint32_t denominator) {
        return denominator != 0 && below(denominator) < numerator;
    }

private:
    std::uint64_t state_ = 0x5eec4ull;
};

}  // namespace creatures1::creatures::speech
