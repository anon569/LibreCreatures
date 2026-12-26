// sound/pitch and the sound manager's use of it: row 130, the female norn
// voice's "boh" (docs/original-bugs.md).
//
//   c1_female_boh_test [<game folder>]
//
// Without an argument it needs no game files: it raises made-up sounds and
// loads made-up files through the sound manager.  With a game folder it
// checks the defect itself (boh1.wav and Beh1.wav hold the same bytes, and
// no other two syllables of the norn voices do) and the sound that the fix
// makes from that game's Boh0.wav.
//
// The default build checks the fix, the native build (-DLC_NATIVE_MODE) the
// original's way, and the runtime build (-DLC_COMPAT_RUNTIME) switches the
// row while running.
#include "common/compat.hpp"
#include "sound/pitch.hpp"
#include "sound/sound.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace sound = creatures1::sound;
using Bytes = std::vector<std::uint8_t>;

namespace {

void check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAILED: %s\n", what);
        std::exit(1);
    }
}

std::uint64_t fnv1a(const Bytes& bytes) {
    std::uint64_t hash = 0xcbf29ce484222325ull;
    for (const std::uint8_t byte : bytes) {
        hash = (hash ^ byte) * 0x100000001b3ull;
    }
    return hash;
}

Bytes raised(const Bytes& samples) {
    return sound::raise_pitch_half_octave(samples.data(), samples.size());
}

// A made-up voiced sound, in whole numbers only: a triangle wave whose
// pitch climbs, under a rise and a fall.  A loudness over 127 cuts its
// peaks off at full scale; a stretch of it can be silent.
Bytes made_up_voice(std::size_t count, std::uint32_t step, int loudness = 90,
                    std::size_t silent_from = 0, std::size_t silent_to = 0) {
    Bytes samples(count);
    std::uint32_t phase = 0;
    for (std::size_t i = 0; i < count; ++i) {
        phase = (phase + step + static_cast<std::uint32_t>(i / 8)) & 0xffff;
        const int triangle = phase < 0x8000 ? static_cast<int>(phase) - 0x4000
                                            : 0xc000 - static_cast<int>(phase);
        const int level = (std::min)({64, static_cast<int>(i / 4),
                                      static_cast<int>((count - 1 - i) / 8)});
        const int sample =
            i >= silent_from && i < silent_to
                ? 128
                : 128 + triangle * level * loudness / (16384 * 64);
        samples[i] = static_cast<std::uint8_t>((std::clamp)(sample, 0, 255));
    }
    return samples;
}

// A made-up sound of two levels, in runs of uneven length.
Bytes two_levels(std::uint32_t seed, std::size_t count) {
    Bytes samples(count);
    std::size_t at = 0;
    bool high = false;
    while (at < count) {
        seed = seed * 1664525u + 1013904223u;
        for (std::size_t run = 1 + (seed >> 16) % 120; run > 0 && at < count;
             --run) {
            samples[at++] = high ? 136 : 128;
        }
        high = !high;
    }
    return samples;
}

// How often the sound rises through its middle between two samples.
int rising_crossings(const Bytes& samples, std::size_t from, std::size_t to) {
    int count = 0;
    for (std::size_t i = from + 1; i < to; ++i) {
        if (samples[i - 1] < 128 && samples[i] >= 128) ++count;
    }
    return count;
}

int peak(const Bytes& samples) {
    int highest = 0;
    for (const std::uint8_t sample : samples) {
        highest = (std::max)(highest, std::abs(static_cast<int>(sample) - 128));
    }
    return highest;
}

void pitch_checks() {
    check(sound::raise_pitch_half_octave(nullptr, 0).empty(),
          "no samples in, none out");

    // The length is kept, whatever it is, and silence stays silence.
    for (std::size_t count = 1; count <= 700; ++count) {
        check(raised(made_up_voice(count, 3327)).size() == count,
              "the sample count is kept");
        check(raised(Bytes(count, 128)) == Bytes(count, 128),
              "silence stays silence");
    }

    // The gain is exactly one: a constant comes back as itself, but for
    // the samples at the two ends, where the silence outside is felt.
    for (const std::size_t count : {384u, 385u, 511u, 512u, 513u, 2085u}) {
        const Bytes level = raised(Bytes(count, 140));
        check(std::all_of(level.begin() + 2, level.end() - 3,
                          [](std::uint8_t sample) { return sample == 140; }),
              "a constant stays what it is");
    }

    // Half an octave: 2^(1/2) times as many waves in the same stretch, as
    // loud as before.
    const Bytes voice = made_up_voice(8000, 2400);
    const Bytes higher = raised(voice);
    const int waves = rising_crossings(voice, 300, 7700);
    const int higher_waves = rising_crossings(higher, 300, 7700);
    check(waves == 328, "the made-up voice is what the test expects");
    check(higher_waves * 1000 > waves * 1400 &&
              higher_waves * 1000 < waves * 1428,
          "the sound comes back half an octave higher");
    check(peak(voice) == 89 && std::abs(peak(higher) - peak(voice)) <= 4,
          "and as loud as it was");

    // The arithmetic is all integer: every build gives these bytes.
    check(fnv1a(made_up_voice(2085, 3327)) == 0xee2428e3fe307dfeull &&
              fnv1a(voice) == 0x8d668fe42ca5588bull,
          "the made-up voices are what the test expects");
    check(fnv1a(raised(made_up_voice(2085, 3327))) == 0x5303535f98b6da0bull,
          "the raised sound, byte for byte (2085 samples)");
    check(fnv1a(higher) == 0x9a4dceee790bbe9eull,
          "the raised sound, byte for byte (8000 samples)");
    check(fnv1a(raised(made_up_voice(384, 3327))) == 0xc64d645807a13985ull,
          "the raised sound, byte for byte (the shortest that is cut up)");

    // A voice at full scale with a silence in it.  It shows the roundings
    // and the limit at full scale.  In the silence every start fits
    // equally well: the one at the even place is taken.
    const Bytes loud = made_up_voice(3000, 4500, 200, 900, 1200);
    check(fnv1a(loud) == 0xc4627a1a9d1682edull && peak(loud) == 128,
          "the loud made-up voice is what the test expects");
    check(fnv1a(raised(loud)) == 0xcc60c9f3adceda9aull,
          "the raised sound, byte for byte (loud, with a silence)");

    // Of two starts that fit equally well and are equally far from the
    // even place, the earlier one is taken.  That is rare: this sound was
    // found by search.
    check(fnv1a(two_levels(3741, 1000)) == 0x3e672da399d38f65ull,
          "the sound of two levels is what the test expects");
    check(fnv1a(raised(two_levels(3741, 1000))) == 0x183fd6e31cc51eedull,
          "the raised sound, byte for byte (two equal starts)");

    // A sound too short to be cut into pieces is only read faster.
    const Bytes brief = raised(Bytes(383, 140));
    check(brief[10] == 140 && brief[260] == 140 && brief[300] == 128 &&
              brief[382] == 128,
          "a very short sound is read faster and ends in silence");
    check(fnv1a(raised(made_up_voice(383, 3327))) == 0xa91f9ca4c6b49f54ull,
          "the raised sound, byte for byte (too short to cut up)");
}

sound::SoundId lower_case(sound::SoundId id) {
    sound::SoundId folded = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        std::uint32_t letter = (id >> shift) & 0xff;
        if (letter >= 'A' && letter <= 'Z') letter += 'a' - 'A';
        folded |= letter << shift;
    }
    return folded;
}

// The platform as the sound manager sees it: files by sound id (found in
// any case, as on Windows) and sound buffers that keep what is written.
class Host final : public sound::SoundSystemHost {
public:
    struct Buffer {
        sound::SoundFormat format;
        Bytes samples;
        bool playing = false;
    };

    std::map<sound::SoundId, Bytes> files;
    std::vector<sound::SoundId> reads;
    std::vector<std::string> traces;
    std::vector<std::unique_ptr<Buffer>> buffers;
    int cached_bytes = 0;

    int playing() const {
        return static_cast<int>(
            std::count_if(buffers.begin(), buffers.end(),
                          [](const auto& buffer) { return buffer->playing; }));
    }

    int create_direct_sound(void*& device) override {
        device = this;
        return sound::kSoundSuccess;
    }
    void* main_window() const override { return nullptr; }
    int set_cooperative_level(void*, void*, std::uint32_t) override {
        return sound::kSoundSuccess;
    }
    int create_primary_buffer(void*, std::uint32_t, void*& buffer) override {
        buffer = &primary_;
        return sound::kSoundSuccess;
    }
    int read_primary_format(void*, sound::SoundFormat&) override {
        return sound::kSoundSuccess;
    }
    int set_primary_format(void*, const sound::SoundFormat&) override {
        return sound::kSoundSuccess;
    }

    bool read_sound_file(sound::SoundId id, Bytes& bytes) override {
        reads.push_back(id);
        const auto file = files.find(lower_case(id));
        if (file == files.end()) return false;
        bytes = file->second;
        return true;
    }
    std::uint32_t sound_file_length(sound::SoundId id) const override {
        const auto file = files.find(lower_case(id));
        return file == files.end()
                   ? 0
                   : static_cast<std::uint32_t>(file->second.size());
    }
    int create_pcm_buffer(void*, std::uint32_t,
                          const sound::SoundFormat& format,
                          std::uint32_t byte_size, void*& buffer) override {
        buffers.push_back(std::make_unique<Buffer>());
        buffers.back()->format = format;
        buffers.back()->samples.assign(byte_size, 0);
        buffer = buffers.back().get();
        return sound::kSoundSuccess;
    }
    int lock_audio_buffer(void* buffer, std::uint32_t byte_size,
                          sound::LockedAudioRegions& regions) override {
        regions.first = static_cast<Buffer*>(buffer)->samples.data();
        regions.first_size = byte_size;
        return sound::kSoundSuccess;
    }
    bool restore_audio_buffer(void*) override { return true; }
    void unlock_audio_buffer(void*,
                             const sound::LockedAudioRegions&) override {}
    int duplicate_audio_buffer(void*, void* source, void*& duplicate) override {
        buffers.push_back(
            std::make_unique<Buffer>(*static_cast<Buffer*>(source)));
        buffers.back()->playing = false;
        duplicate = buffers.back().get();
        return sound::kSoundSuccess;
    }
    int get_audio_buffer_status(void* buffer, std::uint32_t& status) override {
        status = static_cast<Buffer*>(buffer)->playing ? 1 : 0;
        return sound::kSoundSuccess;
    }
    int set_audio_buffer_volume(void*, int) override {
        return sound::kSoundSuccess;
    }
    int set_audio_buffer_pan(void*, int) override {
        return sound::kSoundSuccess;
    }
    int play_audio_buffer(void* buffer, bool) override {
        static_cast<Buffer*>(buffer)->playing = true;
        return sound::kSoundSuccess;
    }
    bool audio_buffer_is_playing(void* buffer) const override {
        return static_cast<Buffer*>(buffer)->playing;
    }
    void stop_audio_buffer(void* buffer) override {
        static_cast<Buffer*>(buffer)->playing = false;
    }
    void release_audio_buffer(void* buffer) override {
        std::erase_if(buffers, [&](const auto& owned) {
            return owned.get() == buffer;
        });
    }
    void release_direct_sound(void*) override {}
    int compact_direct_sound(void*) override { return sound::kSoundSuccess; }

    bool read_effect_volume(std::int32_t&) override { return false; }
    void write_default_effect_volume(std::int32_t) override {}
    bool read_sonic_preference(std::string&) override { return false; }
    void write_default_sonic_preference(std::string_view) override {}

    void log(std::uint32_t, std::string_view) override {}
    void log_channel_stop(std::uint32_t) override {}
    void log_cache_inventory(const std::vector<const sound::CachedSound*>&,
                             int total_bytes) override {
        cached_bytes = total_bytes;
    }

    bool trace_enabled() const override { return true; }
    void trace(std::string_view line) override { traces.emplace_back(line); }

private:
    int primary_ = 0;
};

void append(Bytes& bytes, std::string_view text) {
    bytes.insert(bytes.end(), text.begin(), text.end());
}

void append(Bytes& bytes, std::uint32_t value, int count) {
    for (int i = 0; i < count; ++i) {
        bytes.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
    }
}

struct WaveShape {
    std::uint16_t format_tag = 1;
    std::uint16_t channels = 1;
    std::uint32_t rate = 11025;
    std::uint16_t bits = 8;
    // Two more bytes in the format chunk and a "fact" chunk before the
    // samples, as some wave files have.
    bool long_header = false;
};

Bytes wave_file(const Bytes& samples, const WaveShape& shape = {}) {
    const std::uint32_t block = shape.channels * shape.bits / 8u;
    Bytes file;
    append(file, "RIFF");
    append(file, 0, 4);  // the game does not read this size
    append(file, "WAVEfmt ");
    append(file, shape.long_header ? 18 : 16, 4);
    append(file, shape.format_tag, 2);
    append(file, shape.channels, 2);
    append(file, shape.rate, 4);
    append(file, shape.rate * block, 4);
    append(file, block, 2);
    append(file, shape.bits, 2);
    if (shape.long_header) {
        append(file, 0, 2);
        append(file, "fact");
        append(file, 4, 4);
        append(file, static_cast<std::uint32_t>(samples.size()), 4);
    }
    append(file, "data");
    append(file, static_cast<std::uint32_t>(samples.size()), 4);
    file.insert(file.end(), samples.begin(), samples.end());
    return file;
}

constexpr sound::SoundId kOtherFemale = 0x31686f6e;  // "noh1"

// The three files as the game ships them: the female "boh" a copy of the
// female "beh", the male "boh" a sound of its own.
struct Voices {
    Bytes male = made_up_voice(2085, 3327);
    Bytes female_beh = made_up_voice(2820, 3900);
    Host host;
    Voices() {
        host.files[sound::kMaleBohSound] = wave_file(male);
        host.files[sound::kFemaleBehSound] = wave_file(female_beh);
        host.files[sound::kFemaleBohSound] = wave_file(female_beh);
        host.files[kOtherFemale] = wave_file(made_up_voice(3795, 4500));
    }
};

const Host::Buffer& loaded(sound::SoundManager& manager, sound::SoundId id) {
    sound::CachedSound* entry = manager.find_or_load_cache_entry(id);
    check(entry != nullptr && entry->directsound_buffer != nullptr,
          "the sound loads");
    const auto& buffer =
        *static_cast<const Host::Buffer*>(entry->directsound_buffer);
    check(entry->byte_size == static_cast<int>(buffer.samples.size()),
          "the cache counts the sound's own size");
    return buffer;
}

bool traced(const Host& host, std::string_view line) {
    return std::find(host.traces.begin(), host.traces.end(), line) !=
           host.traces.end();
}

using Ids = std::vector<sound::SoundId>;

void manager_checks(bool fixed) {
    {
        // The shipped fault.  The fix makes the female "boh" from the male
        // one; native plays the copy of "beh".
        Voices voices;
        auto manager = sound::initialize_sound_system(voices.host);
        const Host::Buffer& boh = loaded(*manager, sound::kFemaleBohSound);
        check(boh.samples == (fixed ? raised(voices.male) : voices.female_beh),
              fixed ? "the female boh is the male one, raised"
                    : "native plays the copy of beh");
        check(boh.format.samples_per_second == 11025 &&
                  boh.format.channel_count == 1 &&
                  boh.format.bits_per_sample == 8,
              "in the files' own format");
        check(voices.host.reads ==
                  (fixed ? Ids{sound::kFemaleBohSound, sound::kFemaleBehSound,
                               sound::kMaleBohSound}
                         : Ids{sound::kFemaleBohSound}),
              fixed ? "the fix reads the three files"
                    : "native reads the one file");
        check(traced(voices.host, "MADE boh1 from boh0 (row 130)") == fixed,
              "the sound log says what was done");

        // From the cache the second time; the other sounds are their files.
        const std::size_t reads = voices.host.reads.size();
        check(&loaded(*manager, sound::kFemaleBohSound) == &boh &&
                  voices.host.reads.size() == reads,
              "the sound is made once");
        check(loaded(*manager, sound::kFemaleBehSound).samples ==
                      voices.female_beh &&
                  loaded(*manager, sound::kMaleBohSound).samples ==
                      voices.male &&
                  voices.host.reads.size() == reads + 2,
              "beh and the male boh are their own files");
    }
    {
        // Any other sound reads its own file and nothing else.
        Voices voices;
        auto manager = sound::initialize_sound_system(voices.host);
        loaded(*manager, kOtherFemale);
        check(voices.host.reads == Ids{kOtherFemale},
              "another sound looks at no other file");
    }
    {
        // The id names a file, whatever its case.
        constexpr sound::SoundId kUpperCase = 0x31484f42;  // "BOH1"
        Voices voices;
        auto manager = sound::initialize_sound_system(voices.host);
        check(loaded(*manager, kUpperCase).samples ==
                  (fixed ? raised(voices.male) : voices.female_beh),
              "the name in capitals");
    }
    {
        // A male file with a longer header and another rate: the samples
        // are raised where they are, the format is the file's.
        Voices voices;
        WaveShape shape;
        shape.long_header = true;
        shape.rate = 22050;
        voices.host.files[sound::kMaleBohSound] = wave_file(voices.male, shape);
        auto manager = sound::initialize_sound_system(voices.host);
        const Host::Buffer& boh = loaded(*manager, sound::kFemaleBohSound);
        check(boh.samples ==
                      (fixed ? raised(voices.male) : voices.female_beh) &&
                  boh.format.samples_per_second == (fixed ? 22050u : 11025u),
              "a male file with a longer header");
    }

    // Only the fault itself is repaired.  In each of these the female
    // "boh" stays the file it is.
    const auto left_alone = [&](const char* what, auto change) {
        Voices voices;
        change(voices);
        const Bytes own = voices.host.files[sound::kFemaleBohSound];
        auto manager = sound::initialize_sound_system(voices.host);
        const Host::Buffer& boh = loaded(*manager, sound::kFemaleBohSound);
        check(std::equal(boh.samples.begin(), boh.samples.end(),
                         own.end() - static_cast<std::ptrdiff_t>(
                                         boh.samples.size())) &&
                  !traced(voices.host, "MADE boh1 from boh0 (row 130)"),
              what);
        return voices.host.reads;
    };
    Ids reads = left_alone("a female boh of its own (one byte)", [](Voices& v) {
        v.host.files[sound::kFemaleBohSound].back() ^= 1;
    });
    check(reads == (fixed ? Ids{sound::kFemaleBohSound, sound::kFemaleBehSound}
                          : Ids{sound::kFemaleBohSound}),
          "a female boh of its own leaves the male file unread");
    left_alone("a female boh of its own (another length)", [](Voices& v) {
        v.host.files[sound::kFemaleBohSound] =
            wave_file(made_up_voice(2085, 4700));
    });
    left_alone("no female beh", [](Voices& v) {
        v.host.files.erase(sound::kFemaleBehSound);
    });
    left_alone("no male boh", [](Voices& v) {
        v.host.files.erase(sound::kMaleBohSound);
    });
    left_alone("a male boh that is no wave file", [](Voices& v) {
        v.host.files[sound::kMaleBohSound] = Bytes(2130, 128);
    });
    left_alone("a male boh with no samples", [](Voices& v) {
        v.host.files[sound::kMaleBohSound] = wave_file({});
    });
    left_alone("a 16-bit male boh", [](Voices& v) {
        WaveShape shape;
        shape.bits = 16;
        v.host.files[sound::kMaleBohSound] = wave_file(v.male, shape);
    });
    left_alone("a stereo male boh", [](Voices& v) {
        WaveShape shape;
        shape.channels = 2;
        v.host.files[sound::kMaleBohSound] = wave_file(v.male, shape);
    });
    left_alone("a packed male boh", [](Voices& v) {
        WaveShape shape;
        shape.format_tag = 2;
        v.host.files[sound::kMaleBohSound] = wave_file(v.male, shape);
    });

    // A male file longer than the female one, in a cache with little room.
    // The cache has made room for the file it was asked for; the fix asks
    // for the rest, and leaves the file as it is where there is none.
    const auto long_male = [&](const char* what, int capacity, bool other_plays,
                               bool made, std::size_t buffers_left,
                               std::size_t native_buffers_left) {
        Voices voices;
        voices.male = made_up_voice(5000, 3327);
        voices.host.files[sound::kMaleBohSound] = wave_file(voices.male);
        auto manager = sound::initialize_sound_system(voices.host);
        manager->set_cache_capacity(capacity);
        if (other_plays) {
            check(manager->play_or_queue(kOtherFemale, 0, 0, 0) ==
                      sound::kSoundOk,
                  "another sound plays");
        } else {
            loaded(*manager, kOtherFemale);
        }
        const Host::Buffer& boh = loaded(*manager, sound::kFemaleBohSound);
        check(boh.samples == (fixed && made ? raised(voices.male)
                                            : voices.female_beh) &&
                  traced(voices.host, "MADE boh1 from boh0 (row 130)") ==
                      (fixed && made),
              what);
        check(voices.host.cached_bytes <= capacity &&
                  voices.host.buffers.size() ==
                      (fixed ? buffers_left : native_buffers_left),
              "the cache keeps to its size");
    };
    // 3795 bytes are cached; the female file takes 2864, the male 5044.
    long_male("room for the longer male file", 9000, false, true, 2, 2);
    long_male("room made for the longer male file", 8000, false, true, 1, 2);
    long_male("no room for the longer male file", 8000, true, false, 2, 2);
    long_male("a male file longer than the cache", 5000, false, false, 1, 1);

    {
        // Forgetting a sound: it is stopped, its buffer goes, and its next
        // use loads the file again.
        Voices voices;
        auto manager = sound::initialize_sound_system(voices.host);
        manager->forget_cached_sound(sound::kFemaleBohSound);
        check(voices.host.reads.empty() && voices.host.buffers.empty(),
              "forgetting a sound that is not cached does nothing");
        loaded(*manager, kOtherFemale);
        check(manager->play_or_queue(sound::kFemaleBohSound, 0, 0, 0) ==
                      sound::kSoundOk &&
                  manager->play_or_queue(sound::kFemaleBohSound, 0, 0, 0) ==
                      sound::kSoundOk &&
                  voices.host.playing() == 2 && voices.host.buffers.size() == 3,
              "the sound plays, twice at once");
        const std::size_t reads = voices.host.reads.size();
        manager->forget_cached_sound(sound::kFemaleBohSound);
        check(voices.host.playing() == 0 && voices.host.buffers.size() == 1,
              "forgetting it stops it and frees its buffers");
        check(loaded(*manager, sound::kFemaleBohSound).samples ==
                      (fixed ? raised(voices.male) : voices.female_beh) &&
                  voices.host.reads.size() > reads &&
                  voices.host.buffers.size() == 2,
              "its next use loads it again");
        check(voices.host.cached_bytes ==
                  3795 + (fixed ? 2085 : 2820),
              "and the cache counts it once");
        check(&loaded(*manager, kOtherFemale) == voices.host.buffers[0].get(),
              "the other sounds stay cached");
    }
}

#if defined(LC_COMPAT_RUNTIME)
// What the LibreFixes window does when the row is switched in play.
void switching_checks() {
    Voices voices;
    auto manager = sound::initialize_sound_system(voices.host);
    creatures1::common::set_compat_fixed(130, false);
    check(loaded(*manager, sound::kFemaleBohSound).samples == voices.female_beh,
          "row off: the copy of beh");
    creatures1::common::set_compat_fixed(130, true);
    check(loaded(*manager, sound::kFemaleBohSound).samples == voices.female_beh,
          "the cached sound stays until it is forgotten");
    manager->forget_cached_sound(sound::kFemaleBohSound);
    check(loaded(*manager, sound::kFemaleBohSound).samples ==
              raised(voices.male),
          "row on: the male boh, raised");
    creatures1::common::set_compat_fixed(130, false);
    manager->forget_cached_sound(sound::kFemaleBohSound);
    check(loaded(*manager, sound::kFemaleBohSound).samples == voices.female_beh,
          "row off again: the copy of beh");
    creatures1::common::set_compat_fixed(130, true);
}
#endif

Bytes read_file(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return Bytes((std::istreambuf_iterator<char>(in)), {});
}

// A sound's id: the four characters of its file name, the first lowest.
sound::SoundId sound_id(std::string_view name) {
    sound::SoundId id = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        id |= static_cast<sound::SoundId>(static_cast<unsigned char>(name[i]))
              << (8 * i);
    }
    return id;
}

// The game's own files: the defect, and what the fix makes of it.
void game_folder(const std::filesystem::path& game) {
    // The 28 syllables of the norn voices; "0" is the male file, "1" the
    // female one.
    static const char* const kSyllables[] = {
        "boh", "noh", "mah", "chn", "weh", "yau", "do_", "bee", "pah", "zyo",
        "niy", "ha_", "cah", "koh", "beh", "ber", "dah", "ee_", "foo", "kah",
        "ke_", "mno", "poh", "rah", "ras", "sei", "wah", "wee"};
    const std::filesystem::path sounds = game / "Sounds";
    check(std::filesystem::is_directory(sounds),
          "the game folder has a Sounds folder");
    Host host;
    for (const auto& entry : std::filesystem::directory_iterator(sounds)) {
        std::string name = entry.path().filename().string();
        std::transform(name.begin(), name.end(), name.begin(), [](char c) {
            return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
        });
        if (name.size() == 8 && name.substr(4) == ".wav") {
            host.files[sound_id(name)] = read_file(entry.path());
        }
    }

    std::vector<sound::SoundId> voice_files;
    for (const char* syllable : kSyllables) {
        for (const char* sex : {"0", "1"}) {
            const sound::SoundId id = sound_id(std::string(syllable) + sex);
            check(host.files.count(id) == 1, "every syllable file is there");
            voice_files.push_back(id);
        }
    }
    for (std::size_t one = 0; one < voice_files.size(); ++one) {
        for (std::size_t other = one + 1; other < voice_files.size(); ++other) {
            const bool same =
                host.files[voice_files[one]] == host.files[voice_files[other]];
            const bool the_defect =
                (voice_files[one] == sound::kFemaleBohSound &&
                 voice_files[other] == sound::kFemaleBehSound) ||
                (voice_files[one] == sound::kFemaleBehSound &&
                 voice_files[other] == sound::kFemaleBohSound);
            check(same == the_defect,
                  the_defect ? "boh1.wav and Beh1.wav hold the same bytes"
                             : "no other two syllable files are the same");
        }
    }

#if defined(LC_COMPAT_RUNTIME)
    creatures1::common::set_compat_fixed(130, true);
#endif
    auto manager = sound::initialize_sound_system(host);
    const Bytes female = loaded(*manager, sound::kFemaleBohSound).samples;
    const Bytes male = loaded(*manager, sound::kMaleBohSound).samples;
    if (!LC_FIX(130)) {
        check(female == loaded(*manager, sound::kFemaleBehSound).samples,
              "native plays the copy of beh");
        std::puts("game folder: the defect is there, PASS");
        return;
    }
    check(female.size() == male.size(),
          "the made sound is as long as the male one");
    if (fnv1a(host.files[sound::kMaleBohSound]) != 0x4f4a9ed66fdc490aull) {
        std::puts("game folder: the defect is there; Boh0.wav is not the "
                  "shipped file, so the sound made from it was not "
                  "compared, PASS");
        return;
    }
    const int waves = rising_crossings(male, 300, male.size() - 300);
    const int higher_waves = rising_crossings(female, 300, female.size() - 300);
    check(waves == 149 && higher_waves == 212,
          "the shipped male boh comes back half an octave higher");
    check(fnv1a(female) == 0x3a5efc50186455ccull,
          "the female boh made from the shipped male one, byte for byte");
    std::puts("game folder: the defect is there, the sound made is as "
              "expected, PASS");
}

}  // namespace

int main(int argc, char** argv) {
    pitch_checks();
#if defined(LC_COMPAT_RUNTIME)
    creatures1::common::set_compat_fixed(130, false);
    manager_checks(false);
    creatures1::common::set_compat_fixed(130, true);
    manager_checks(true);
    switching_checks();
#else
    manager_checks(LC_FIX(130));
#endif
    if (argc > 1) game_folder(argv[1]);
    std::puts("female boh: PASS");
    return 0;
}
