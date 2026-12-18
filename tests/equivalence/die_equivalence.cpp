// Function-level equivalence: Creature::Die @0040dc30 (CE 10.3) against
// creatures::Creature::die.
//
//   die_equivalence.exe <Creatures.exe> [-cases N] [-seed S]
//
// The original's function does nothing but its debug log for a creature
// whose death byte (+0x2ccc) is set.  Otherwise, in this order, it
//   - releases the sleep indicator object (+0x2c14) if there is one: event 0
//     through the object's vtable (+0x88), its initialize slot (+0x40), then
//     the pointer is cleared.  The asleep byte (+0x11f) is not written;
//   - calls NotifyDependentsOnRemoval @00408420;
//   - clears the dream countdown (+0x2cbc);
//   - calls PurgeDestroyWhenFinishedMacrosForOwner @00419d50;
//   - dispatches event 0x48 to the creature through its own vtable (+0x88);
//   - stores 0xff in the death byte and 0 in the eyes-open byte (+0x11e);
//   - calls RebuildCreatureSelectionMenu @00422250.
// The three callees are redirected to recorders, and the two vtable slots
// are recorders, so the order of the steps is compared with LC's host calls.
// The recorder of NotifyDependentsOnRemoval also notes the asleep byte it
// sees: ApplyStimulus @0040b8a0 tests that byte for the stimulus the callee
// gives a creature that carries nothing.
//
// LC's host releases the indicator through
// Creature::release_sleep_indicator_object, as the Windows host does.
//
// Not generated: the selected creature (the branch at 0040dccb closes its
// eye view and broadcasts the control state) and an open debug console
// (the log calls).
#include "native_image.hpp"

#include "common/compat.hpp"
#include "creatures/creature.hpp"
#include "objects/object.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

namespace creatures1::creatures {
// Declared a friend in creature.hpp: the sleep indicator and the death byte.
class CreatureTestAccess {
public:
    static objects::Object*& sleep_indicator(Creature& c) { return c.sleep_indicator_object_; }
    static std::uint8_t& death_state(Creature& c) { return c.death_state_; }
};
}  // namespace creatures1::creatures

namespace {

using namespace creatures1;
using creatures::CreatureTestAccess;

constexpr std::uint32_t kNativeDie = 0x0040dc30;
constexpr std::uint32_t kNativeNotifyDependents = 0x00408420;
constexpr std::uint32_t kNativePurgeMacros = 0x00419d50;
constexpr std::uint32_t kNativeRebuildMenu = 0x00422250;
constexpr std::uint32_t kNativeDebugLog = 0x00418000;
constexpr std::uint32_t kNativeDebugConsole = 0x00467d28, kNativeSelectedCreature = 0x00468d6c;
constexpr std::size_t kCreatureSize = 0x2d00, kObjectSize = 0x200;
constexpr std::size_t kEyesOpen = 0x11e, kAsleep = 0x11f;
constexpr std::size_t kSleepIndicatorObject = 0x2c14, kDreamCountdown = 0x2cbc, kDeathState = 0x2ccc;

using NativeDie = void(__attribute__((thiscall)) *)(void* creature);

std::vector<std::string> g_native_trace, g_lc_trace;
void* g_native_creature = nullptr;

void __attribute__((thiscall)) native_event(void* self, std::uint32_t event, void* source,
                                            std::uint32_t argument) {
    char text[80];
    std::snprintf(text, sizeof text, "%s: event %u source %s arg %u",
                  self == g_native_creature ? "creature" : "indicator", event,
                  source == self ? "self" : "other", argument);
    g_native_trace.push_back(text);
}
void __attribute__((thiscall)) native_initialize(void* self) {
    g_native_trace.push_back(self == g_native_creature ? "creature: initialize" : "indicator: initialize");
}
void __attribute__((thiscall)) native_notify_dependents(void* self) {
    g_native_trace.push_back(static_cast<std::uint8_t*>(self)[kAsleep] != 0 ? "notify dependents, asleep"
                                                                            : "notify dependents, awake");
}
void __attribute__((thiscall)) native_purge_macros(void*) { g_native_trace.push_back("purge macros"); }
void native_rebuild_menu() { g_native_trace.push_back("rebuild menu"); }
void __attribute__((thiscall)) native_unexpected_virtual(void*) {
    std::fprintf(stderr, "an unexpected virtual was called on a native object\n");
    std::exit(5);
}
void* g_vtable[64];

[[noreturn]] void unexpected(const char* what) {
    std::fprintf(stderr, "%s was not expected\n", what);
    std::exit(5);
}

// Only the two sleep indicator calls are reached.
class AttentionHost final : public creatures::CreatureAttentionHost {
public:
    objects::Object& object_for_creature(creatures::Creature& c) const override { return c.skeleton(); }
    void queue_immediate_event(objects::Object&, objects::Object&, objects::ObjectEventId,
                               std::uint32_t) override {
        unexpected("queue_immediate_event");
    }
    std::uint32_t classifier_base(const creatures::Creature& c) const override {
        return c.skeleton().classifier_base();
    }
    int execute_script_for_classifier(creatures::Creature&, objects::Object*, std::uint32_t,
                                      bool) override {
        unexpected("execute_script_for_classifier");
    }
    objects::Object* create_sleep_indicator(creatures::Creature&, int) override {
        unexpected("create_sleep_indicator");
    }
    bool action_event_target_is_live(const objects::Object&) const override {
        unexpected("action_event_target_is_live");
    }
    std::uint32_t classifier_base(const objects::Object& object) const override {
        return object.classifier_base();
    }
    creatures::ActionTargetRequirement action_target_requirement(std::size_t index) const override {
        return creatures::action_target_requirement_for(index);
    }
    creatures::AttentionClassifier classify_object(const objects::Object&) const override {
        unexpected("classify_object");
    }
    void dispatch_sleep_indicator_event(objects::Object& indicator, objects::ObjectEventId event_id,
                                        objects::Object* source, std::uint32_t argument) override {
        char text[80];
        std::snprintf(text, sizeof text, "indicator: event %u source %s arg %u",
                      static_cast<unsigned>(event_id), source == &indicator ? "self" : "other",
                      argument);
        g_lc_trace.push_back(text);
    }
    void initialize_sleep_indicator(objects::Object&) override {
        g_lc_trace.push_back("indicator: initialize");
    }
    bool debug_console_visible() const override { return false; }
    bool is_selected_creature(const creatures::Creature&) const override { return false; }
    void log_attention_shift(const creatures::Creature&, const objects::Object*) override {}
    void log_override_action_script_selected(const creatures::Creature&, std::uint32_t) override {}
    void log_no_action_script(const creatures::Creature&, std::uint32_t) override {}
    void log_involuntary_action(const creatures::Creature&, int) override {}
    void log_action_selection(const creatures::Creature&, const objects::Object*,
                              std::uint32_t) override {}
};

class DeathHost final : public creatures::CreatureDeathHost {
public:
    AttentionHost attention;
    void release_sleep_indicator(creatures::Creature& creature) override {
        creature.release_sleep_indicator_object(attention);
    }
    void notify_dependents_on_death(creatures::Creature& creature) override {
        g_lc_trace.push_back(creature.skeleton().sleep_indicator_active ? "notify dependents, asleep"
                                                                        : "notify dependents, awake");
    }
    void purge_destroy_when_finished_macros(creatures::Creature&) override {
        g_lc_trace.push_back("purge macros");
    }
    void log_death_message(const creatures::Creature&) override {}
    void dispatch_death_event(creatures::Creature&) override {
        g_lc_trace.push_back("creature: event 72 source self arg 0");
    }
    void rebuild_creature_selection_menu() override { g_lc_trace.push_back("rebuild menu"); }
    bool is_selected_creature(const creatures::Creature&) const override { return false; }
    void persist_and_close_selected_eye_view() override { unexpected("the eye view"); }
    void broadcast_embedded_control_state() override { unexpected("the control state broadcast"); }
    void log_goal_drive_table(const creatures::Creature&) override {}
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

template <typename T>
T& field(std::vector<std::uint8_t>& block, std::size_t offset) {
    return *reinterpret_cast<T*>(block.data() + offset);
}

std::string join(const std::vector<std::string>& trace) {
    std::string s;
    for (const auto& t : trace) s += t + "; ";
    return s;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <Creatures.exe> [-cases N] [-seed S]\n", argv[0]);
        return 2;
    }
    long cases = 20000;
    std::uint64_t seed = 0xd1e0u;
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
    image.make_return(kNativeDebugLog);
    image.redirect(kNativeNotifyDependents, reinterpret_cast<const void*>(&native_notify_dependents));
    image.redirect(kNativePurgeMacros, reinterpret_cast<const void*>(&native_purge_macros));
    image.redirect(kNativeRebuildMenu, reinterpret_cast<const void*>(&native_rebuild_menu));
    *image.at<std::uint32_t*>(kNativeDebugConsole) = 0;
    *image.at<std::uint32_t*>(kNativeSelectedCreature) = 0;
    const auto native_die = image.at<NativeDie>(kNativeDie);
    for (auto& slot : g_vtable) slot = reinterpret_cast<void*>(&native_unexpected_virtual);
    g_vtable[0x88 / 4] = reinterpret_cast<void*>(&native_event);
    g_vtable[0x40 / 4] = reinterpret_cast<void*>(&native_initialize);

    Random random{seed};
    long differing = 0, already_dead = 0, asleep_deaths = 0, with_indicator = 0;
    for (long index = 0; index < cases; ++index) {
        auto creature = std::make_unique<creatures::Creature>();
        objects::Object lc_indicator;
        std::vector<std::uint8_t> native(kCreatureSize, 0), native_indicator(kObjectSize, 0);
        field<void*>(native, 0) = g_vtable;
        field<void*>(native_indicator, 0) = g_vtable;
        g_native_creature = native.data();

        static const std::uint8_t kDeathValues[] = {1, 0xff, 0x80};
        const std::uint8_t death = random.chance(8) ? kDeathValues[random.below(3)] : 0;
        CreatureTestAccess::death_state(*creature) = death;
        native[kDeathState] = death;
        const bool asleep = random.chance(2);
        creature->skeleton().sleep_indicator_active = asleep;
        native[kAsleep] = asleep ? 1 : 0;
        const bool indicator = random.chance(2);
        CreatureTestAccess::sleep_indicator(*creature) = indicator ? &lc_indicator : nullptr;
        field<void*>(native, kSleepIndicatorObject) = indicator ? native_indicator.data() : nullptr;
        const bool eyes = !random.chance(3);
        creature->skeleton().eyes_open = eyes;
        native[kEyesOpen] = eyes ? 1 : 0;
        const std::uint32_t dream = random.chance(2) ? 0 : 1 + random.below(40);
        creature->instinct_runtime_state().dream_countdown = dream;
        field<std::uint32_t>(native, kDreamCountdown) = dream;
        if (death != 0) {
            ++already_dead;
        } else {
            if (asleep) ++asleep_deaths;
            if (indicator) ++with_indicator;
        }

        g_native_trace.clear();
        g_lc_trace.clear();
        native_die(native.data());
        DeathHost host;
        creature->die(host);

        std::string first;
        char text[96];
        if (g_native_trace != g_lc_trace) {
            first = "steps: native " + join(g_native_trace) + "lc " + join(g_lc_trace);
        } else if (native[kDeathState] != creature->death_state()) {
            std::snprintf(text, sizeof text, "death byte: native %02x lc %02x", native[kDeathState],
                          creature->death_state());
            first = text;
        } else if ((native[kEyesOpen] != 0) != creature->skeleton().eyes_open) {
            first = "eyes open";
        } else if ((native[kAsleep] != 0) != creature->skeleton().sleep_indicator_active) {
            first = "asleep";
        } else if (field<std::uint32_t>(native, kDreamCountdown) !=
                   creature->instinct_runtime_state().dream_countdown) {
            first = "dream countdown";
        } else if ((field<void*>(native, kSleepIndicatorObject) != nullptr) !=
                   (CreatureTestAccess::sleep_indicator(*creature) != nullptr)) {
            first = "sleep indicator object";
        }
        if (!first.empty()) {
            ++differing;
            std::printf("case %ld: dead %u asleep %d indicator %d eyes %d dream %u: %s\n", index, death,
                        asleep ? 1 : 0, indicator ? 1 : 0, eyes ? 1 : 0, dream, first.c_str());
        }
        CreatureTestAccess::sleep_indicator(*creature) = nullptr;
    }
    std::printf("covered: %ld creatures already dead, %ld deaths asleep, %ld with a sleep indicator "
                "object\n",
                already_dead, asleep_deaths, with_indicator);
    std::printf("%ld cases: %ld differ -> %s\n", cases, differing, differing == 0 ? "OK" : "FAILED");
    return differing == 0 ? 0 : 1;
}
