#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace creatures1::sound {

// Unsigned 8-bit mono samples raised by half an octave (six semitones, a
// frequency ratio of 2^(1/2)), with the sample count and so the length
// and the speed kept.  This is how the game's female norn syllables relate
// to the male ones (docs/original-bugs.md row 130).
//
// The sound is read 2^(1/2) times faster, which raises it and shortens it,
// and is then laid out again over its first length in overlapping pieces,
// each started where its waveform best continues the one before.  The
// arithmetic is all integer, so every build gives the same bytes.
//
// A sound of fewer than 384 samples (35 ms at 11025 Hz) is too short to be
// cut into pieces: it comes back read faster, with silence after it.
std::vector<std::uint8_t> raise_pitch_half_octave(const std::uint8_t* samples,
                                                  std::size_t count);

}  // namespace creatures1::sound
