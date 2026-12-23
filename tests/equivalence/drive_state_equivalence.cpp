// Function-level equivalence: Creature::UpdateDriveThresholdState @00409110
// (CE 10.3) against creatures::Creature::update_drive_threshold_state.
//
//   drive_state_equivalence.exe <Creatures.exe> [-cases N] [-seed S]
//
// The original's function reads the death byte (+0x2ccc), the 16 drive
// levels (+0x2c56) and the asleep byte (+0x11f) of the creature, and its two
// threshold tables (lower @004547b0, upper @00454770, 16 dwords each).  It
// writes the drive state (+0x11d), the always-on and asleep signals
// (+0x2c24, +0x2c25) and the pose transition count (+0x800).  A dead
// creature is left as it is.
//
// The state starts at 1; the first drive above its lower threshold makes it
// 0, and any drive above its upper threshold makes it 2 (00409120..00409165).
//
// Each case gives an LC creature and a native Creature-shaped block the same
// values at those places, with drive levels drawn around the thresholds, and
// the fields the function writes preset to the same random values.  After
// the call the four written fields must match.  LC's two tables are also
// checked against the original's.  The original calls nothing here.
#include "native_image.hpp"

#include "common/compat.hpp"
#include "creatures/creature.hpp"
#include "creatures/update.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

namespace creatures1::creatures {
// Declared a friend in creature.hpp: the death byte.
class CreatureTestAccess {
public:
    static std::uint8_t& death_state(Creature& c) { return c.death_state_; }
};
}  // namespace creatures1::creatures

namespace {

using namespace creatures1;
using creatures::CreatureTestAccess;

constexpr std::uint32_t kNativeUpdateDriveThresholdState = 0x00409110;
constexpr std::uint32_t kNativeLowerThresholds = 0x004547b0, kNativeUpperThresholds = 0x00454770;
constexpr std::size_t kCreatureSize = 0x2d00;
constexpr std::size_t kDriveState = 0x11d, kAsleep = 0x11f, kPoseTransitionCount = 0x800;
constexpr std::size_t kAlwaysOnSignal = 0x2c24, kAsleepSignal = 0x2c25, kDrives = 0x2c56;
constexpr std::size_t kDeathState = 0x2ccc;

using NativeUpdate = void(__attribute__((thiscall)) *)(void* creature);

struct Random {
    std::uint64_t state;
    std::uint32_t next() {
        state ^= state << 13;
        state ^= state >> 7;
        state ^= state << 17;
        return static_cast<std::uint32_t>(state >> 16);
    }
    std::uint32_t below(std::uint32_t n) { return next() % n; }
    bool chance(std::uint32_t n) { return below(n) == 0; }
    std::uint8_t byte() { return static_cast<std::uint8_t>(next()); }
};

// A drive level: mostly low, sometimes at or next to a threshold (0x80,
// 0xc0, 0xff), sometimes any byte.
std::uint8_t drive_level(Random& random) {
    static const std::uint8_t kEdges[] = {0x7f, 0x80, 0x81, 0xbf, 0xc0, 0xc1, 0xfe, 0xff, 0};
    switch (random.below(8)) {
        case 0: return kEdges[random.below(sizeof kEdges)];
        case 1: return random.byte();
        default: return static_cast<std::uint8_t>(random.below(0x81));
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <Creatures.exe> [-cases N] [-seed S]\n", argv[0]);
        return 2;
    }
    long cases = 20000;
    std::uint64_t seed = 0xd21e5u;
    for (int i = 2; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "-cases" && i + 1 < argc) {
            cases = std::atol(argv[++i]);
        } else if (arg == "-seed" && i + 1 < argc) {
            seed = std::strtoull(argv[++i], nullptr, 0);
        } else if (i == 2) {
            cases = std::atol(argv[i]);
        }
    }
    equivalence::NativeImage image;
    std::string error;
    if (!image.load(argv[1], error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 2;
    }
    const auto native_update = image.at<NativeUpdate>(kNativeUpdateDriveThresholdState);

    // LC's threshold tables must be the original's.
    const auto* native_lower = image.at<const std::int32_t*>(kNativeLowerThresholds);
    const auto* native_upper = image.at<const std::int32_t*>(kNativeUpperThresholds);
    for (std::size_t d = 0; d < 16; ++d) {
        if (native_lower[d] != creatures::kDriveLowerThresholds[d] ||
            native_upper[d] != creatures::kDriveUpperThresholds[d]) {
            std::printf("threshold tables differ at drive %u: native %d/%d\n",
                        static_cast<unsigned>(d), native_lower[d], native_upper[d]);
            return 1;
        }
    }

#if defined(LC_NATIVE_MODE) && !defined(EQUIVALENCE_EXPECT)
    const bool all_native = true;
#else
    const bool all_native = false;
#endif
    Random random{seed};
    long differing = 0, dead = 0;
    long native_states[3] = {0, 0, 0};
    for (long index = 0; index < cases; ++index) {
        auto creature = std::make_unique<creatures::Creature>();
        std::vector<std::uint8_t> native(kCreatureSize, 0);

        static const std::uint8_t kDeathValues[] = {1, 0xff, 0x80};
        const std::uint8_t death = random.chance(10) ? kDeathValues[random.below(3)] : 0;
        CreatureTestAccess::death_state(*creature) = death;
        native[kDeathState] = death;
        const bool asleep = random.chance(3);
        creature->skeleton().sleep_indicator_active = asleep;
        native[kAsleep] = asleep ? 1 : 0;
        auto& control = creature->instinct_runtime_state().control_state;
        unsigned char levels[16];
        for (std::size_t d = 0; d < 16; ++d) {
            levels[d] = drive_level(random);
            control.goal_direction_drive_levels[d] = levels[d];
            native[kDrives + d] = levels[d];
        }
        // What the function writes starts out the same on both sides.
        const std::uint8_t old_state = static_cast<std::uint8_t>(random.below(4));
        creature->skeleton().drive_threshold_state = old_state;
        native[kDriveState] = old_state;
        const std::uint8_t old_always = random.byte(), old_asleep = random.byte();
        control.always_on_signal = old_always;
        native[kAlwaysOnSignal] = old_always;
        control.asleep_signal = old_asleep;
        native[kAsleepSignal] = old_asleep;
        const std::uint8_t old_count = static_cast<std::uint8_t>(random.below(16));
        creature->skeleton().pose_transition_component_count = old_count;
        native[kPoseTransitionCount] = old_count;

        native_update(native.data());
        creature->update_drive_threshold_state(creatures::kDriveLowerThresholds,
                                               creatures::kDriveUpperThresholds);

        if (death != 0) {
            ++dead;
        } else if (native[kDriveState] < 3) {
            ++native_states[native[kDriveState]];
        }
        const char* first = nullptr;
        if (native[kDriveState] != creature->skeleton().drive_threshold_state) {
            first = "drive state";
        } else if (native[kAlwaysOnSignal] != control.always_on_signal) {
            first = "always-on signal";
        } else if (native[kAsleepSignal] != control.asleep_signal) {
            first = "asleep signal";
        } else if (native[kPoseTransitionCount] != creature->skeleton().pose_transition_component_count) {
            first = "pose transition count";
        }
        if (first != nullptr) {
            ++differing;
            std::printf("case %ld: dead %u asleep %d drives", index, death, asleep ? 1 : 0);
            for (std::size_t d = 0; d < 16; ++d) std::printf(" %02x", levels[d]);
            std::printf(": %s: native state %u signals %02x %02x count %u, lc state %u signals %02x %02x "
                        "count %u\n",
                        first, native[kDriveState], native[kAlwaysOnSignal], native[kAsleepSignal],
                        native[kPoseTransitionCount], creature->skeleton().drive_threshold_state,
                        control.always_on_signal, control.asleep_signal,
                        creature->skeleton().pose_transition_component_count);
        }
    }
    std::printf("covered: %ld dead creatures; the original's state 0 (a drive above its lower "
                "threshold) %ld, 1 (none) %ld, 2 (a drive above its upper threshold) %ld\n",
                dead, native_states[0], native_states[1], native_states[2]);
    std::printf("%ld cases: %ld differ%s\n", cases, differing,
                all_native ? " (native build: must be 0)" : "");
    return all_native && differing != 0 ? 1 : 0;
}
