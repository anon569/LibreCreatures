// Function-level equivalence: CInstinct::Serialize @00407070 (CE 10.3),
// against creatures1::brain::Instinct::serialize.
//
//   instinct_equivalence.exe <Creatures.exe> -cases <n>
//
// An instinct waiting to be dreamed is saved with its creature, in a world
// save and in an exported creature, so the two sides must write the same
// bytes and read each other's.  Each case:
// - store: a random instinct is written by both sides; the bytes must be
//   the same;
// - load: random bytes are read by both sides; every field must be the
//   same;
// - cross: the bytes LC writes are read by the original, and the bytes the
//   original writes by LC; the instinct must come back unchanged.
// Half the cases use gene-sized values (a lobe 0-7, neurons and the
// chemical 0-255), the other half any 32-bit value, so a field read into
// the wrong place cannot hide behind an equal value.
//
// The native archive is a CArchive-shaped block with only the fields the
// function reads: the mode at +0x18 (bit 0 set: loading), the buffer cursor
// at +0x28 and the buffer end at +0x2c.  The buffer always has room, so
// the archive's fill and flush imports are never called.  The native
// instinct is a 44-byte block: vptr, lobes[3] at +4, neurons[3] at +0x10,
// decision neuron +0x1c, dream chemical +0x20, concentration +0x24, dream
// step +0x28 (the offsets the dreaming test proves through
// CInstinct::RunDreamStep).

#include "native_image.hpp"

#include "brain/instinct.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

using creatures1::brain::Instinct;
using creatures1::brain::InstinctArchive;

constexpr std::uint32_t kNativeSerialize = 0x00407070;
constexpr std::size_t kInstinctSize = 44;
constexpr std::size_t kLobes = 4, kNeurons = 0x10, kDecision = 0x1c, kChemical = 0x20,
                      kConcentration = 0x24, kStep = 0x28;
constexpr std::size_t kArchiveSize = 0x40, kMode = 0x18, kCursor = 0x28, kEnd = 0x2c;
constexpr std::size_t kRecordSize = 40;  // ten 32-bit values

using NativeSerialize = void(__attribute__((thiscall)) *)(void* instinct, void* archive);

class Random {
public:
    explicit Random(std::uint32_t seed) : state_(seed) {}
    std::uint32_t next() {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        return state_;
    }
    std::uint32_t below(std::uint32_t n) { return next() % n; }

private:
    std::uint32_t state_;
};

class BufferArchive final : public InstinctArchive {
public:
    explicit BufferArchive(bool loading) : loading_(loading) {}
    bool is_loading() const override { return loading_; }
    std::uint32_t read_u32() override {
        std::uint32_t value = 0;
        std::memcpy(&value, bytes.data() + cursor, 4);
        cursor += 4;
        return value;
    }
    void write_u32(std::uint32_t value) override {
        const std::size_t at = bytes.size();
        bytes.resize(at + 4);
        std::memcpy(bytes.data() + at, &value, 4);
    }
    std::vector<std::uint8_t> bytes;
    std::size_t cursor = 0;

private:
    bool loading_;
};

std::uint32_t& u32(std::uint8_t* p) { return *reinterpret_cast<std::uint32_t*>(p); }

// The original's Serialize on `instinct` over `buffer` (kRecordSize bytes);
// returns the number of bytes it moved the cursor.  noipa: GCC would
// otherwise propagate the constant function address into this function and
// fold the call to it away as unreachable.
__attribute__((noipa)) std::size_t native_serialize(NativeSerialize serialize, std::uint8_t* instinct, std::uint8_t* buffer,
                             bool loading) {
    alignas(8) std::uint8_t archive[kArchiveSize] = {};
    u32(archive + kMode) = loading ? 1 : 0;
    u32(archive + kCursor) = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(buffer));
    u32(archive + kEnd) = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(buffer + kRecordSize));
    serialize(instinct, archive);
    return u32(archive + kCursor) - static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(buffer));
}

void to_native(const Instinct& instinct, std::uint8_t* p) {
    for (std::size_t i = 0; i < 3; ++i) {
        u32(p + kLobes + 4 * i) = instinct.replay_lobe_indices[i];
        u32(p + kNeurons + 4 * i) = instinct.replay_neuron_indices[i];
    }
    u32(p + kDecision) = instinct.decision_lobe_neuron_index;
    u32(p + kChemical) = instinct.dream_chemical_index;
    u32(p + kConcentration) = instinct.dream_chemical_concentration;
    u32(p + kStep) = instinct.dream_step_index;
}

bool same_fields(const Instinct& instinct, std::uint8_t* p) {
    bool same = true;
    for (std::size_t i = 0; i < 3; ++i) {
        same = same && u32(p + kLobes + 4 * i) == instinct.replay_lobe_indices[i] &&
               u32(p + kNeurons + 4 * i) == instinct.replay_neuron_indices[i];
    }
    return same && u32(p + kDecision) == instinct.decision_lobe_neuron_index &&
           u32(p + kChemical) == instinct.dream_chemical_index &&
           u32(p + kConcentration) == instinct.dream_chemical_concentration &&
           u32(p + kStep) == instinct.dream_step_index;
}

bool same_instinct(const Instinct& a, const Instinct& b) {
    return a.replay_lobe_indices == b.replay_lobe_indices && a.replay_neuron_indices == b.replay_neuron_indices &&
           a.decision_lobe_neuron_index == b.decision_lobe_neuron_index &&
           a.dream_chemical_index == b.dream_chemical_index &&
           a.dream_chemical_concentration == b.dream_chemical_concentration &&
           a.dream_step_index == b.dream_step_index;
}

Instinct random_instinct(Random& random, bool gene_sized) {
    Instinct instinct;
    for (std::size_t i = 0; i < 3; ++i) {
        instinct.replay_lobe_indices[i] = gene_sized ? random.below(8) : random.next();
        instinct.replay_neuron_indices[i] = gene_sized ? random.below(256) : random.next();
    }
    instinct.decision_lobe_neuron_index = gene_sized ? random.below(16) : random.next();
    instinct.dream_chemical_index = gene_sized ? random.below(256) : random.next();
    instinct.dream_chemical_concentration = gene_sized ? random.below(256) : random.next();
    instinct.dream_step_index = gene_sized ? random.below(90) : random.next();
    return instinct;
}

std::string describe(const Instinct& instinct) {
    char text[200];
    std::snprintf(text, sizeof text, "lobes %u %u %u neurons %u %u %u decision %u chemical %u %u step %u",
                  instinct.replay_lobe_indices[0], instinct.replay_lobe_indices[1], instinct.replay_lobe_indices[2],
                  instinct.replay_neuron_indices[0], instinct.replay_neuron_indices[1],
                  instinct.replay_neuron_indices[2], instinct.decision_lobe_neuron_index,
                  instinct.dream_chemical_index, instinct.dream_chemical_concentration,
                  instinct.dream_step_index);
    return text;
}

// The record as its 32-bit values.
std::string values(const std::uint8_t* bytes, std::size_t size) {
    std::string text;
    for (std::size_t i = 0; i + 4 <= size; i += 4) {
        std::uint32_t v = 0;
        std::memcpy(&v, bytes + i, 4);
        char value[12];
        std::snprintf(value, sizeof value, "%u", v);
        text += (i == 0 ? "" : " ");
        text += value;
    }
    return text;
}

}  // namespace

int main(int argc, char** argv) {
    long cases = 100000;
    if (argc < 2) {
        std::fprintf(stderr, "usage: instinct_equivalence <Creatures.exe> [-cases <n>]\n");
        return 2;
    }
    for (int i = 2; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "-cases") == 0) cases = std::atol(argv[i + 1]);
    }
    equivalence::NativeImage image;
    std::string error;
    if (!image.load(argv[1], error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 2;
    }
    const auto serialize = image.at<NativeSerialize>(kNativeSerialize);

    Random random(0x1a57c7u);
    long differing = 0;
    for (long c = 0; c < cases; ++c) {
        const bool gene_sized = (c & 1) == 0;
        std::string why;

        // Store.
        const Instinct stored = random_instinct(random, gene_sized);
        alignas(8) std::uint8_t native_instinct[kInstinctSize] = {};
        to_native(stored, native_instinct);
        alignas(8) std::uint8_t native_bytes[kRecordSize] = {};
        const std::size_t native_written = native_serialize(serialize, native_instinct, native_bytes, false);
        BufferArchive lc_store(false);
        Instinct lc_stored = stored;
        lc_stored.serialize(lc_store);
        if (native_written != kRecordSize || lc_store.bytes.size() != kRecordSize ||
            std::memcmp(native_bytes, lc_store.bytes.data(), kRecordSize) != 0) {
            why += " store: native [" + values(native_bytes, native_written) + "] lc [" +
                   values(lc_store.bytes.data(), lc_store.bytes.size()) + "]";
        }

        // Load.
        alignas(8) std::uint8_t loaded_bytes[kRecordSize];
        for (std::size_t i = 0; i < kRecordSize; i += 4) {
            const std::uint32_t v = gene_sized ? random.below(256) : random.next();
            std::memcpy(loaded_bytes + i, &v, 4);
        }
        alignas(8) std::uint8_t native_loaded[kInstinctSize] = {};
        std::uint8_t native_buffer[kRecordSize];
        std::memcpy(native_buffer, loaded_bytes, kRecordSize);
        const std::size_t native_read = native_serialize(serialize, native_loaded, native_buffer, true);
        BufferArchive lc_load(true);
        lc_load.bytes.assign(loaded_bytes, loaded_bytes + kRecordSize);
        Instinct lc_loaded;
        lc_loaded.serialize(lc_load);
        if (native_read != kRecordSize || lc_load.cursor != kRecordSize || !same_fields(lc_loaded, native_loaded)) {
            why += " load [" + values(loaded_bytes, kRecordSize) + "]: lc " + describe(lc_loaded);
        }

        // Cross: LC's bytes read by the original, the original's by LC.
        alignas(8) std::uint8_t native_from_lc[kInstinctSize] = {};
        std::uint8_t lc_bytes[kRecordSize] = {};
        std::memcpy(lc_bytes, lc_store.bytes.data(), (std::min)(lc_store.bytes.size(), kRecordSize));
        native_serialize(serialize, native_from_lc, lc_bytes, true);
        if (!same_fields(stored, native_from_lc)) {
            why += " original reads LC's save of " + describe(stored) + " wrongly";
        }
        BufferArchive lc_from_native(true);
        lc_from_native.bytes.assign(native_bytes, native_bytes + kRecordSize);
        Instinct lc_reloaded;
        lc_reloaded.serialize(lc_from_native);
        if (!same_instinct(stored, lc_reloaded)) {
            why += " LC reads the original's save of " + describe(stored) + " as " + describe(lc_reloaded);
        }

        if (!why.empty() && ++differing <= 20) std::printf("case %ld:%s\n", c, why.c_str());
    }
    std::printf("%ld cases, %ld differ\n", cases, differing);
    return differing == 0 ? 0 : 1;
}
