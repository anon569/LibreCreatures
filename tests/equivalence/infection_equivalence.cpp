// Function-level equivalence: the infection attempt of the world's bacterium
// phase, the original's function @00433250 (CE 10.3), against
// world::advance_bacterium_service_phase in its infection_attempt phase.
//
//   infection_equivalence.exe <Creatures.exe> [-cases N] [-seed S]
//
// The original's function returns at once in a world with no creature
// (count @004704c0).  Otherwise it rolls rand % 251, or % 501 while the
// idle measure (@00468d90) is 100 or more and fewer than 25 creatures are
// in the selection list (count @004704d4), and goes on only at 0.  It then
// takes two more rolls, the target creature (rand % count, 00433296) and
// the environment bacterium (rand % 100, 004332af), and only after both
// tests the target's bacterium state (creature +0x2cd4, 004332c0): below 2,
// the environment bacterium replicates into the creature's
// (Bacterium::ReplicateAndMutate @00401c70).
//
// Each case gives both sides the same creature count, bacterium states,
// idle measure, selection count and rand seed (the MSVC formula, one state
// per side).  The original's ReplicateAndMutate is redirected to a recorder
// of the source and target; LC's host records the same from its
// environment_bacterium call.  The rand state after the call (so the number
// of rolls) and the recorded replication must match.  In half of the cases
// the seed is chosen so that the first roll passes.
#include "native_image.hpp"

#include "creatures/bacterium.hpp"
#include "world/tick.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

using namespace creatures1;

constexpr std::uint32_t kNativeInfectionAttempt = 0x00433250;
constexpr std::uint32_t kNativeReplicateAndMutate = 0x00401c70, kNativeDebugLog = 0x00418000;
constexpr std::uint32_t kNativeWorld = 0x00468d64, kNativeIdleMeasure = 0x00468d90;
constexpr std::uint32_t kNativeCreatures = 0x004704bc, kNativeCreatureCount = 0x004704c0;
constexpr std::uint32_t kNativeSelectedCount = 0x004704d4, kNativeDebugConsole = 0x00467d28;
constexpr std::size_t kCreatureSize = 0x2d00, kBacterium = 0x2cd0, kBacteriumState = 4;
// The environment's bacteria: 12 bytes each from world +0x740 (004332c7..d7).
constexpr std::size_t kWorldSize = 0x1000, kWorldBacteria = 0x740, kBacteriumSize = 12;

std::uint32_t g_native_rand_state = 1;
extern "C" int __cdecl native_rand() {
    g_native_rand_state = g_native_rand_state * 214013u + 2531011u;
    return static_cast<int>((g_native_rand_state >> 16) & 0x7fff);
}

std::vector<std::uint8_t> g_world(kWorldSize, 0);
std::vector<std::vector<std::uint8_t>> g_native_creatures;
int g_native_source = -1, g_native_target = -1;
void __attribute__((thiscall)) native_replicate(void* source, void* offspring) {
    g_native_source = static_cast<int>(
        (static_cast<std::uint8_t*>(source) - g_world.data() - kWorldBacteria) / kBacteriumSize);
    g_native_target = -2;
    for (std::size_t i = 0; i < g_native_creatures.size(); ++i) {
        if (offspring == g_native_creatures[i].data() + kBacterium) g_native_target = static_cast<int>(i);
    }
}

class QuietRandomSource final : public creatures::BacteriumRandomSource {
public:
    std::uint32_t next() override { return 0; }
    bool debug_logging_enabled() const override { return false; }
    void log_replication(const creatures::Bacterium&) override {}
};

class Host final : public world::BacteriumServiceHost {
public:
    world::BacteriumServicePhase phase = world::BacteriumServicePhase::infection_attempt;
    std::vector<creatures::Bacterium> bacteria;
    std::vector<creatures::Bacterium> environment = std::vector<creatures::Bacterium>(100);
    std::size_t selected = 0;
    int idle = 0;
    std::uint32_t rand_state = 1;
    int source = -1, target = -1, last_target = -1;
    QuietRandomSource quiet;

    world::BacteriumServicePhase& service_phase() override { return phase; }
    std::size_t creature_count() const override { return bacteria.size(); }
    std::size_t selected_creature_count() const override { return selected; }
    int smoothed_idle_cycle_index() const override { return idle; }
    std::uint32_t next_random() override {
        rand_state = rand_state * 214013u + 2531011u;
        return (rand_state >> 16) & 0x7fff;
    }
    creatures::BacteriumRandomSource& bacterium_random_source() override { return quiet; }
    bool creature_tick_enabled(std::size_t) const override { return true; }
    creatures::Bacterium& creature_bacterium(std::size_t index) override {
        last_target = static_cast<int>(index);
        return bacteria.at(index);
    }
    creatures::Bacterium& environment_bacterium(std::size_t index) override {
        source = static_cast<int>(index);
        target = last_target;
        return environment.at(index);
    }
    void update_creature_bacterium_and_environment(std::size_t) override {
        std::fprintf(stderr, "the creature update phase was not expected\n");
        std::exit(5);
    }
    void log_environment_infection() override {}
};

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
};

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <Creatures.exe> [-cases N] [-seed S]\n", argv[0]);
        return 2;
    }
    long cases = 20000;
    std::uint64_t seed = 0x1fec7u;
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
    if (!image.bind_import("!rand", reinterpret_cast<void*>(&native_rand))) {
        std::fprintf(stderr, "the exe imports no rand\n");
        return 2;
    }
    image.make_return(kNativeDebugLog);
    image.redirect(kNativeReplicateAndMutate, reinterpret_cast<const void*>(&native_replicate));
    *image.at<std::uint32_t*>(kNativeDebugConsole) = 0;
    *image.at<void**>(kNativeWorld) = g_world.data();
    const auto native_attempt = image.at<void (*)()>(kNativeInfectionAttempt);

    Random random{seed};
    long differing = 0, attempts = 0, replications = 0, already_infected = 0, no_creature = 0;
    for (long index = 0; index < cases; ++index) {
        const std::size_t count = random.chance(10) ? 0 : 1 + random.below(6);
        static const int kIdle[] = {0, 99, 100, 500};
        static const std::size_t kSelected[] = {0, 24, 25, 30};
        const int idle = kIdle[random.below(4)];
        const std::size_t selected = kSelected[random.below(4)];
        Host host;
        host.idle = idle;
        host.selected = selected;
        host.bacteria.resize(count);
        g_native_creatures.assign(count, std::vector<std::uint8_t>(kCreatureSize, 0));
        std::vector<void*> native_pointers(count + 1, nullptr);
        std::string states;
        for (std::size_t c = 0; c < count; ++c) {
            const std::uint8_t state = static_cast<std::uint8_t>(random.below(4));
            host.bacteria[c].set_activity_state(static_cast<creatures::BacteriumActivityState>(state));
            g_native_creatures[c][kBacterium + kBacteriumState] = state;
            native_pointers[c] = g_native_creatures[c].data();
            states += static_cast<char>('0' + state);
        }
        *image.at<void***>(kNativeCreatures) = native_pointers.data();
        *image.at<std::int32_t*>(kNativeCreatureCount) = static_cast<std::int32_t>(count);
        *image.at<std::int32_t*>(kNativeIdleMeasure) = idle;
        *image.at<std::int32_t*>(kNativeSelectedCount) = static_cast<std::int32_t>(selected);

        // In half of the cases a seed whose first roll passes.
        const std::uint32_t limit = (idle < 100 || selected > 0x18) ? 0xfa : 500;
        const bool want_pass = random.chance(2);
        std::uint32_t rand_seed = random.next();
        auto first_roll_passes = [limit](std::uint32_t state) {
            state = state * 214013u + 2531011u;
            return ((state >> 16) & 0x7fff) % (limit + 1) == 0;
        };
        while (want_pass && !first_roll_passes(rand_seed)) rand_seed = random.next();
        const bool passes = first_roll_passes(rand_seed);
        if (count == 0) {
            ++no_creature;
        } else if (passes) {
            ++attempts;
        }

        g_native_rand_state = rand_seed;
        host.rand_state = rand_seed;
        g_native_source = g_native_target = -1;
        native_attempt();
        world::advance_bacterium_service_phase(host);

        if (g_native_source >= 0) {
            ++replications;
        } else if (count != 0 && passes) {
            ++already_infected;
        }
        const char* first = nullptr;
        if (g_native_rand_state != host.rand_state) {
            first = "rand rolls";
        } else if (g_native_source != host.source) {
            first = "source bacterium";
        } else if (g_native_target != host.target) {
            first = "target creature";
        }
        if (first != nullptr) {
            ++differing;
            std::printf("case %ld: creatures %u states %s idle %d selected %u seed %08x: %s: native source %d "
                        "target %d, lc source %d target %d\n",
                        index, static_cast<unsigned>(count), states.c_str(), idle,
                        static_cast<unsigned>(selected), static_cast<unsigned>(rand_seed), first,
                        g_native_source, g_native_target, host.source, host.target);
        }
    }
    std::printf("covered: %ld worlds with no creature, %ld attempts past the first roll: %ld replications, "
                "%ld on a creature already infected\n",
                no_creature, attempts, replications, already_infected);
    std::printf("%ld cases: %ld differ -> %s\n", cases, differing, differing == 0 ? "OK" : "FAILED");
    return differing == 0 ? 0 : 1;
}
