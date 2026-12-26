// Function-level equivalence: one idle cycle of the main loop, the
// original's SFCApp::OnIdle @0043f360 (CE 10.3), against
// application::run_idle_cycle.
//
//   idle_equivalence.exe <Creatures.exe> [-cases N] [-seed S]
//
// The original keeps the idle measure in two numbers.  A positive idle count
// is stored as the current one (@00472eb8); any other count takes that into
// the average (@00468d90), which the infection roll reads.  Both ways it then
// calls CWinApp::OnIdle (import 10383 of mfc140) with the count and returns
// TRUE whatever that answers, so the main loop never waits for a message.
//
// Same counts: each case starts both sides from the same two numbers and
// gives them the same counts, as MFC's main loop makes them: idle periods of
// 0, 1, 2, ... (some with a jump, for the large counts of a paused world) and
// now and then the -1 of a socket's loop.  The framework is a recorder with
// one answer for both sides: more work up to 0 and none above, as MFC's, or
// any answer in a quarter of the cycles.  After every cycle the two numbers
// and the framework's call (once, with the count, and the numbers as they
// were at that moment) must match, and the original must have returned TRUE.
//
// Same free time: both sides run MFC's loop on a machine that takes the same
// time for every cycle, 0.1 to 50 microseconds, through 80 idle periods that
// end when a message comes: worlds with plenty of free time, with next to
// none and in between.  The original runs a cycle after the other.  With row
// 114 (docs/original-bugs.md) LC sleeps until the message, except where the
// average could come near 100, the infection roll's limit, and counts the
// cycles that would have fit.  After every period the two numbers must match.
// A sleep must never come with framework work left, in a cycle that starts a
// period, or in a period that leaves the original's average under 200.
#include "native_image.hpp"

#include "application/application.hpp"
#include "common/compat.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {

using namespace creatures1;

constexpr std::uint32_t kNativeOnIdle = 0x0043f360;
constexpr std::uint32_t kNativeCurrent = 0x00472eb8, kNativeAverage = 0x00468d90;
constexpr std::int32_t kInfectionLimit = 100, kSafeAverage = 200;

#if defined(LC_NATIVE_MODE) && !defined(EQUIVALENCE_EXPECT)
constexpr bool kAllNative = true;
#else
constexpr bool kAllNative = false;
#endif

// What the framework was given, and the two numbers as it would find them.
struct FrameworkCall {
    int times = 0;
    std::int32_t count = 0, current = 0, average = 0;

    bool operator==(const FrameworkCall& other) const {
        return times == other.times && count == other.count && current == other.current &&
               average == other.average;
    }
};

// The framework's answer in this cycle, for both sides.
bool g_more_work = false;

// ---- the original's side ----
std::uint8_t g_native_app[16];
bool g_native_app_passed = true;
std::int32_t* g_native_current = nullptr;
std::int32_t* g_native_average = nullptr;
FrameworkCall g_native_call;

int __attribute__((thiscall)) native_framework_idle(void* app, long count) {
    ++g_native_call.times;
    g_native_call.count = static_cast<std::int32_t>(count);
    g_native_call.current = *g_native_current;
    g_native_call.average = *g_native_average;
    g_native_app_passed = g_native_app_passed && app == g_native_app;
    return g_more_work ? 1 : 0;
}

// ---- LC's side: the framework, the clock and the message queue ----
class Host final : public application::IdleCycleHost {
public:
    explicit Host(const application::IdleCadenceState& state) : state_(state) {}

    bool run_framework_idle_work(std::int32_t count) override {
        ++call.times;
        call.count = count;
        call.current = state_.current_idle_cycle;
        call.average = state_.smoothed_idle_cycle;
        now += cycle_time;
        return g_more_work;
    }
    std::int64_t read_clock() override { return now; }
    void sleep_until_message() override {
        ++sleeps;
        if (g_more_work || call.times != 1 || call.count <= 0) ++wrong_sleeps;
        now = std::max(now, message);
    }

    FrameworkCall call;
    std::int64_t now = 0, message = 0, cycle_time = 0;
    long sleeps = 0, wrong_sleeps = 0;

private:
    const application::IdleCadenceState& state_;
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

// A number of the measure: around the infection roll's limit, or anything up
// to 50 million, minutes of a paused world.
std::int32_t measure_number(Random& random) {
    static const std::int32_t kEdges[] = {0, 1, 4, 99, 100, 101, 495, 499, 500, 501};
    if (random.chance(2)) return kEdges[random.below(10)];
    return static_cast<std::int32_t>(random.below(50'000'001));
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <Creatures.exe> [-cases N] [-seed S]\n", argv[0]);
        return 2;
    }
    long cases = 20000;
    std::uint64_t seed = 0x1d1eu;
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
    if (!image.bind_import("!#10383", reinterpret_cast<void*>(&native_framework_idle))) {
        std::fprintf(stderr, "the exe does not import CWinApp::OnIdle\n");
        return 2;
    }
    g_native_current = image.at<std::int32_t*>(kNativeCurrent);
    g_native_average = image.at<std::int32_t*>(kNativeAverage);
    const auto native_on_idle =
        image.at<int(__attribute__((thiscall)) *)(void*, long)>(kNativeOnIdle);

    Random random{seed};
    long differing = 0, cycles = 0, starts = 0, more_work_above_zero = 0;
    long periods = 0, periods_slept = 0, unsafe_sleeps = 0, wrong_sleeps = 0;
    long native_under = 0, lc_under = 0;
    long long native_cycles = 0, lc_cycles = 0;
    for (long index = 0; index < cases; ++index) {
        std::string mismatch;
        char text[400];

        // The same counts on both sides.
        {
            application::IdleCadenceState state;
            Host host(state);
            state.current_idle_cycle = *g_native_current = measure_number(random);
            state.smoothed_idle_cycle = *g_native_average = measure_number(random);
            const std::uint32_t idle_periods = 1 + random.below(5);
            for (std::uint32_t period = 0; period < idle_periods; ++period) {
                std::int32_t count = random.chance(8) ? -1 : 0;
                const std::uint32_t length = count < 0 ? 1 : 1 + random.below(8);
                for (std::uint32_t cycle = 0; cycle < length; ++cycle) {
                    g_more_work = random.chance(4) ? random.chance(2) : count <= 0;
                    g_native_call = FrameworkCall{};
                    host.call = FrameworkCall{};
                    const int returned = native_on_idle(g_native_app, count);
                    application::run_idle_cycle(state, count, host);

                    ++cycles;
                    if (count <= 0) ++starts;
                    if (count > 0 && g_more_work) ++more_work_above_zero;
                    if (mismatch.empty() &&
                        (!(host.call == g_native_call) || g_native_call.times != 1 ||
                         g_native_call.count != count || !g_native_app_passed || returned != 1 ||
                         state.current_idle_cycle != *g_native_current ||
                         state.smoothed_idle_cycle != *g_native_average)) {
                        std::snprintf(text, sizeof text,
                                      "count %d, %s: native returned %d, current %d average %d, framework %d "
                                      "times with %d at %d/%d; lc current %d average %d, framework %d times "
                                      "with %d at %d/%d",
                                      count, g_more_work ? "more work" : "no more work", returned,
                                      *g_native_current, *g_native_average, g_native_call.times,
                                      g_native_call.count, g_native_call.current, g_native_call.average,
                                      state.current_idle_cycle, state.smoothed_idle_cycle, host.call.times,
                                      host.call.count, host.call.current, host.call.average);
                        mismatch = text;
                    }
                    count = count > 0 && random.chance(6)
                                ? count + static_cast<std::int32_t>(random.below(5'000'000))
                                : count + 1;
                }
            }
            wrong_sleeps += host.wrong_sleeps;
        }

        // The same free time on both sides, in tenths of a microsecond.
        application::IdleCadenceState state;
        Host host(state);
        state.current_idle_cycle = *g_native_current = measure_number(random);
        state.smoothed_idle_cycle = *g_native_average = measure_number(random);
        static const std::int64_t kCycleTimes[] = {1, 3, 6, 10, 50, 160, 500};
        host.cycle_time = kCycleTimes[random.below(7)];
        std::uint32_t most_cycles = 0;
        for (int period = 0; period < 80; ++period) {
            if (period % 16 == 0) {
                static const std::uint32_t kMostCycles[] = {2, 80, 120, 250, 600, 4'000, 100'000};
                most_cycles = kMostCycles[random.below(7)];
            }
            const std::int64_t free_time =
                static_cast<std::int64_t>(random.next() * std::uint64_t{0x10000} + random.below(0x10000)) %
                (most_cycles * host.cycle_time + 1);
            const std::int64_t fit = (free_time + host.cycle_time - 1) / host.cycle_time;

            // While a side polls, the cycles between the first few and the
            // last leave no trace, so they are only counted.
            for (std::int64_t count = 0; count < fit; ++count) {
                if (count == 200) count = fit - 1;
                g_more_work = count <= 0;
                native_on_idle(g_native_app, static_cast<long>(count));
            }
            host.message = host.now + free_time;
            const long sleeps_before = host.sleeps;
            for (std::int32_t count = 0; host.now < host.message; ++count) {
                if (kAllNative && count == 200) {
                    host.now += (fit - 1 - count) * host.cycle_time;
                    lc_cycles += fit - 1 - count;
                    count = static_cast<std::int32_t>(fit - 1);
                }
                g_more_work = count <= 0;
                host.call = FrameworkCall{};
                application::run_idle_cycle(state, count, host);
                ++lc_cycles;
            }

            ++periods;
            native_cycles += fit;
            if (*g_native_average < kInfectionLimit) ++native_under;
            if (state.smoothed_idle_cycle < kInfectionLimit) ++lc_under;
            if (host.sleeps != sleeps_before) {
                ++periods_slept;
                if ((std::int64_t{*g_native_current} + std::int64_t{4} * *g_native_average) / 5 < kSafeAverage) {
                    ++unsafe_sleeps;
                }
            }
            if (mismatch.empty() && (state.current_idle_cycle != *g_native_current ||
                                     state.smoothed_idle_cycle != *g_native_average)) {
                std::snprintf(text, sizeof text,
                              "idle period %d, %lld cycles of %lld tenths of a microsecond: native current %d "
                              "average %d; lc current %d average %d",
                              period, static_cast<long long>(fit), static_cast<long long>(host.cycle_time),
                              *g_native_current, *g_native_average, state.current_idle_cycle,
                              state.smoothed_idle_cycle);
                mismatch = text;
            }
        }
        wrong_sleeps += host.wrong_sleeps;
        if (!mismatch.empty() && ++differing <= 10) {
            std::printf("case %ld: %s\n", index, mismatch.c_str());
        } else if (!mismatch.empty()) {
            std::printf("case %ld\n", index);
        }
    }

    std::printf("same counts: %ld cycles, %ld of them with a count of 0 or -1, %ld above with more work\n", cycles,
                starts, more_work_above_zero);
    std::printf("same free time: %ld idle periods, %lld cycles in the original, %lld in LC; average under %d in "
                "%ld periods of the original, in %ld of LC\n",
                periods, native_cycles, lc_cycles, kInfectionLimit, native_under, lc_under);
    std::printf("LC slept in %ld periods, in %ld of them near the limit; %ld sleeps at the wrong time\n",
                periods_slept, unsafe_sleeps, wrong_sleeps);
    const bool slept_as_expected = kAllNative ? periods_slept == 0 : periods_slept > 0;
    const bool matches = differing == 0 && unsafe_sleeps == 0 && wrong_sleeps == 0 && slept_as_expected;
    std::printf("%ld cases: %ld differ -> %s\n", cases, differing, matches ? "OK" : "FAILED");
    return matches ? 0 : 1;
}
