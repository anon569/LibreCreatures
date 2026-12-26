#include "pitch.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>

namespace creatures1::sound {
namespace {

// Working samples are centred on zero and scaled by kUnit.
constexpr std::int64_t kUnit = 4096;

// One step of the faster reading: 2^(1/2) samples, in 16.16 fixed point.
constexpr std::int64_t kStep = 92682;

// The low-pass that goes before the faster reading, which would otherwise
// fold everything above the new Nyquist rate (0.354 of the sample rate)
// back into the sound.  23 symmetric taps that sum to kUnit: this is the
// first half with the centre tap last.  Its pass band rises slightly to
// make up for the droop of the cubic reading that follows.
constexpr std::array<std::int64_t, 12> kLowPassHalf = {
    -59, 65, 16, -122, 131, 29, -246, 274, 62, -645, 1095, 2896};

// The faster sound is laid out again in pieces of kPiece samples.  A piece
// starts within kSearch samples of its even place in the source, and its
// first kCrossfade samples are mixed with what would have followed the
// piece before.  A sound of fewer than kShortest samples is too short to
// be cut into pieces.
constexpr std::int64_t kPiece = 128;
constexpr std::int64_t kCrossfade = 32;
constexpr std::int64_t kSearch = 24;
constexpr std::int64_t kShortest = 3 * kPiece;

std::int64_t floor_divide(std::int64_t value, std::int64_t divisor) {
    std::int64_t quotient = value / divisor;
    if (value % divisor < 0) {
        --quotient;
    }
    return quotient;
}

// Outside the sound there is silence.
std::int64_t sample_at(const std::vector<std::int64_t>& samples,
                       std::int64_t index) {
    return index >= 0 && index < static_cast<std::int64_t>(samples.size())
               ? samples[static_cast<std::size_t>(index)]
               : 0;
}

std::vector<std::int64_t> low_pass(const std::uint8_t* samples,
                                   std::size_t count) {
    const std::int64_t total = static_cast<std::int64_t>(count);
    const auto centred = [&](std::int64_t index) -> std::int64_t {
        return index >= 0 && index < total
                   ? static_cast<std::int64_t>(
                         samples[static_cast<std::size_t>(index)]) - 128
                   : 0;
    };
    const std::int64_t centre =
        static_cast<std::int64_t>(kLowPassHalf.size()) - 1;
    std::vector<std::int64_t> filtered(count);
    for (std::int64_t index = 0; index < total; ++index) {
        std::int64_t sum =
            kLowPassHalf[static_cast<std::size_t>(centre)] * centred(index);
        for (std::int64_t offset = 1; offset <= centre; ++offset) {
            sum += kLowPassHalf[static_cast<std::size_t>(centre - offset)] *
                   (centred(index - offset) + centred(index + offset));
        }
        filtered[static_cast<std::size_t>(index)] = sum;
    }
    return filtered;
}

// Catmull-Rom reading at every kStep; the fraction is cut to eight bits.
std::vector<std::int64_t> read_faster(const std::vector<std::int64_t>& source) {
    if (source.empty()) {
        return {};
    }
    const std::int64_t count =
        ((static_cast<std::int64_t>(source.size()) - 1) * 65536) / kStep + 1;
    std::vector<std::int64_t> faster(static_cast<std::size_t>(count));
    for (std::int64_t index = 0; index < count; ++index) {
        const std::int64_t position = index * kStep;
        const std::int64_t whole = position / 65536;
        const std::int64_t t = (position % 65536) / 256;
        const std::int64_t t2 = t * t;
        const std::int64_t t3 = t2 * t;
        // The four weights sum to 2^25 for every t.
        const std::int64_t before = -t3 + 512 * t2 - 65536 * t;
        const std::int64_t here = 3 * t3 - 1280 * t2 + 33554432;
        const std::int64_t next = -3 * t3 + 1024 * t2 + 65536 * t;
        const std::int64_t after = t3 - 256 * t2;
        const std::int64_t sum = before * sample_at(source, whole - 1) +
                                 here * sample_at(source, whole) +
                                 next * sample_at(source, whole + 1) +
                                 after * sample_at(source, whole + 2);
        faster[static_cast<std::size_t>(index)] =
            floor_divide(sum + 16777216, 33554432);
    }
    return faster;
}

// Lays `source` out over `count` samples without changing its pitch.
std::vector<std::int64_t> stretch(const std::vector<std::int64_t>& source,
                                  std::size_t count) {
    const std::int64_t source_count = static_cast<std::int64_t>(source.size());
    const std::int64_t total = static_cast<std::int64_t>(count);
    std::vector<std::int64_t> stretched(count);
    if (total < kShortest) {
        for (std::int64_t index = 0; index < total; ++index) {
            stretched[static_cast<std::size_t>(index)] =
                sample_at(source, index);
        }
        return stretched;
    }

    // The first piece is the short one, so that every later piece is whole.
    const std::int64_t first_length = total - kPiece * ((total - 1) / kPiece);
    for (std::int64_t index = 0; index < first_length; ++index) {
        stretched[static_cast<std::size_t>(index)] = sample_at(source, index);
    }

    // What would follow the piece before.
    std::int64_t continuation = first_length;
    for (std::int64_t base = first_length; base < total; base += kPiece) {
        // The start that puts the middle of the piece at its even place in
        // the source.
        const std::int64_t ideal =
            (2 * base + kPiece) * source_count / (2 * total) - kPiece / 2;
        // A piece does not run past the end of the source; the last one
        // looks further back instead.
        const std::int64_t last =
            (std::min)(ideal + kSearch, source_count - kPiece);
        const std::int64_t first = (std::max)(
            std::int64_t{0}, (std::min)(ideal - kSearch, last - 2 * kSearch));

        // The start whose waveform is nearest to the continuation; of equal
        // ones the nearest to the even place, then the earliest.
        std::int64_t start = first;
        std::int64_t best_difference = -1;
        std::int64_t best_distance = 0;
        for (std::int64_t candidate = first; candidate <= last; ++candidate) {
            std::int64_t difference = 0;
            for (std::int64_t index = 0; index < kCrossfade; ++index) {
                difference += std::abs(sample_at(source, candidate + index) -
                                       sample_at(source, continuation + index));
            }
            const std::int64_t distance = std::abs(candidate - ideal);
            if (best_difference < 0 || difference < best_difference ||
                (difference == best_difference && distance < best_distance)) {
                best_difference = difference;
                best_distance = distance;
                start = candidate;
            }
        }

        for (std::int64_t index = 0; index < kPiece; ++index) {
            std::int64_t value = sample_at(source, start + index);
            if (index < kCrossfade) {
                const std::int64_t weight = index * 65536 / kCrossfade;
                value = floor_divide(
                    (65536 - weight) * sample_at(source, continuation + index) +
                        weight * value + 32768,
                    65536);
            }
            stretched[static_cast<std::size_t>(base + index)] = value;
        }
        continuation = start + kPiece;
    }
    return stretched;
}

}  // namespace

std::vector<std::uint8_t> raise_pitch_half_octave(const std::uint8_t* samples,
                                                  std::size_t count) {
    const std::vector<std::int64_t> raised =
        stretch(read_faster(low_pass(samples, count)), count);
    std::vector<std::uint8_t> result(count);
    for (std::size_t index = 0; index < count; ++index) {
        const std::int64_t value =
            128 + floor_divide(raised[index] + kUnit / 2, kUnit);
        result[index] = static_cast<std::uint8_t>(
            (std::clamp)(value, std::int64_t{0}, std::int64_t{255}));
    }
    return result;
}

}  // namespace creatures1::sound
