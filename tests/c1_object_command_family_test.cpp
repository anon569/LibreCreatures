// Admission of the compound and vehicle commands (`knob`, `spot`, `cabn`,
// `gpas`, `dpas`) and the compound object's six creature-event mappings.
//
// The original admits these commands by the family byte of the target's
// classifier word (+4), not by the object's class: `setv clas` rewrites that
// word, so a compound object scripted into family 2 ignores `knob`
// (ExecuteInterpreter, token 0x626f6e6b, compares the byte with 3).
// CompoundObject::InitializePartStorage @0042a5a0 stores -1 in all six
// creature-event mappings (+0x12c to +0x140).

#include "objects/compound_object.hpp"
#include "scripting/macro.hpp"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace c1 = creatures1;
using c1::objects::CompoundObject;
using c1::objects::Object;
using c1::scripting::Macro;
using c1::scripting::MacroClassifierPattern;
using c1::scripting::MacroCommandHost;
using c1::scripting::MacroControlFlowResult;
using c1::scripting::MacroCreatureAssignment;
using c1::scripting::MacroCreatureValue;
using c1::scripting::MacroRuntimeHost;
using c1::scripting::MacroSyntaxDiagnostic;
using c1::scripting::MacroViewportValue;

namespace {

class RecordingRuntime final : public MacroRuntimeHost {
public:
    bool compound = false;
    bool vehicle = false;
    std::vector<std::string> calls;

    bool is_live_object(const Object* object) const override {
        return object != nullptr;
    }
    bool is_creature_object(const Object&) const override { return false; }
    bool is_simple_object(const Object&) const override { return false; }
    bool is_compound_object(const Object&) const override { return compound; }
    bool is_vehicle_object(const Object&) const override { return vehicle; }
    std::int32_t vehicle_movement_vector_x(const Object&) const override {
        return 0;
    }
    std::int32_t vehicle_movement_vector_y(const Object&) const override {
        return 0;
    }
    void set_vehicle_movement_vector_x(Object&, std::int32_t) override {}
    void set_vehicle_movement_vector_y(Object&, std::int32_t) override {}
    std::uint32_t creature_value(const Object&, MacroCreatureValue,
                                 std::uint32_t) const override {
        return 0;
    }
    std::uint32_t attention_record_index(const Object&) const override {
        return 0;
    }
    std::int32_t ground_height(std::uint32_t) const override { return 0; }
    std::uint32_t room_count() const override { return 0; }
    std::int32_t room_value(std::uint32_t, std::uint32_t) const override {
        return 0;
    }
    std::int32_t ambient_temperature_at(const Object&) const override {
        return 0;
    }
    std::int8_t ambient_wind() const override { return 0; }
    std::uint32_t score_value(std::uint32_t) const override { return 0; }
    std::uint32_t world_tick_count() const override { return 0; }
    std::uint32_t language_version() const override { return 0; }
    std::uint32_t sound_settings() const override { return 0; }
    std::uint32_t viewport_value(MacroViewportValue) const override {
        return 0;
    }
    Object* selected_creature() const override { return nullptr; }
    Object* pointer_tool() const override { return nullptr; }
    Object* edit_object() const override { return nullptr; }
    Object* topmost_pointer_object() const override { return nullptr; }
    std::uint32_t enabled_object_count_matching(
        std::uint32_t, std::uint32_t, std::uint32_t) const override {
        return 0;
    }
    std::size_t non_scenery_object_count() const override { return 0; }
    Object* non_scenery_object_at(std::size_t) const override {
        return nullptr;
    }
    Object* random_non_scenery_object(
        const MacroClassifierPattern&) const override {
        return nullptr;
    }
    std::uint32_t select_creature_target_pose_for_motion(
        Object&, bool) override {
        return 0;
    }
    void clear_creature_selected_decision_neuron(Object&) override {}
    void select_creature_walk_gait(Object&) override {}
    bool creature_approach_is_ready(const Object&) const override {
        return false;
    }
    void reset_creature_animation_sequence(Object&) override {}
    void set_selected_creature(Object*, bool) override {}
    void set_edit_object(Object*) override {}
    void set_viewport_value(MacroViewportValue, std::uint32_t) override {}
    void set_creature_value(Object&, MacroCreatureAssignment,
                            std::uint32_t) override {}
    void add_creature_chemical_moles(Object&, std::uint32_t,
                                     std::uint32_t) override {}
    void fire_creature_neuron(Object&, std::int32_t, std::int32_t,
                              std::int32_t) override {}
    void set_creature_brain_neuron_activation(Object&, std::uint32_t,
                                              std::uint32_t,
                                              std::uint8_t) override {}
    void set_object_image_index(Object&, std::uint8_t,
                                std::int32_t) override {}
    void configure_simple_object_behavior(Object&, std::uint32_t,
                                          std::uint32_t) override {}
    bool set_object_relative_image_index(Object&, std::uint32_t,
                                          std::int32_t) override {
        return true;
    }
    char* preload_object_image_sequence(Object&, char*, const char*,
                                        std::int32_t) override {
        return nullptr;
    }
    void teleport_target_and_refresh_selection(Object*, std::int32_t,
                                               std::int32_t) override {}
    void drive_presentation_for_bound_creatures(Object&) override {
        calls.push_back("dpas");
    }
    void process_creature_insemination(Object&) override {}
    void die_creature(Object&) override {}
    void initialize_object_runtime_state(Object&) override {}
    void set_creature_sleep_indicator(Object&, std::uint32_t) override {}
    void set_creature_dream_countdown(Object&, std::uint32_t) override {}
    void notify_creature_dependents_on_removal(Object&, bool) override {}
    void remove_object_from_event_bar(Object&, bool) override {}
    void add_object_to_event_bar(Object*) override {}
    void stop_creature_involuntary_action(Object&) override {}
    void set_creature_action_activation_boost(Object&,
                                              std::uint32_t) override {}
    void set_creature_involuntary_action_cooldown(Object&, std::uint32_t,
                                                  std::uint8_t) override {}
    void update_creature_bacterium(Object&) override {}
    void initialize_creature_default_vocabulary(Object&) override {}
    void set_compound_part_bounds(Object&, std::uint32_t index, std::int32_t,
                                  std::int32_t, std::int32_t,
                                  std::int32_t) override {
        calls.push_back("spot " + std::to_string(index));
    }
    void set_compound_knob_function(Object&, std::uint32_t function_index,
                                    std::uint32_t hotspot_index) override {
        calls.push_back("knob " + std::to_string(function_index) + " " +
                        std::to_string(hotspot_index));
    }
    void set_vehicle_creature_event_bounds(Object&, std::int32_t,
                                           std::int32_t, std::int32_t,
                                           std::int32_t) override {
        calls.push_back("cabn");
    }
    void grab_vehicle_passengers(Object&) override { calls.push_back("gpas"); }
    void set_object_bounds_mode(Object&, std::uint32_t) override {}
    void update_object_movement_bounds(Object&) override {}
    void note_egg_state_change() override {}
};

class Events final : public c1::scripting::MacroObjectEventHost {
public:
    void report_syntax_error(Macro&, const MacroSyntaxDiagnostic&) override {
        ++syntax_errors;
    }
    void queue_immediate_object_event(Object&, Object&,
                                      c1::objects::ObjectEventId) override {}
    int syntax_errors = 0;
};

// Runs `script` with `target` as TARG and returns the host calls it made.
std::vector<std::string> run(const std::string& script, Object& target,
                             bool compound, bool vehicle) {
    RecordingRuntime runtime;
    runtime.compound = compound;
    runtime.vehicle = vehicle;
    Events events;
    Macro macro;
    macro.load_script_text(script);
    macro.object_context.target_object = &target;

    c1::scripting::MacroInterpreterBindings bindings;
    bindings.runtime = &runtime;
    bindings.diagnostics = &events;
    bindings.object_events = &events;
    const MacroControlFlowResult result = macro.execute_interpreter(bindings);
    assert(result != MacroControlFlowResult::execution_terminated ||
           events.syntax_errors == 0);
    assert(events.syntax_errors == 0);
    return runtime.calls;
}

constexpr std::uint32_t kFridgeClassifier = 0x02086400u;   // 2 8 100
constexpr std::uint32_t kFamilyThreeClassifier = 0x03086400u;

const std::string kCompoundScript = "knob 0 7,spot 1 1 2 3 4,endm";
const std::string kVehicleScript = "cabn 1 2 3 4,gpas,dpas,endm";

void initial_mappings() {
    CompoundObject compound;
    for (int value : compound.creature_event_config.event_config_value) {
        assert(value == -1);
    }
    for (int value : compound.click_event_bounds_index.part_bounds_index) {
        assert(value == -1);
    }
    assert(compound.classifier_base() >> 24 ==
           CompoundObject::kClassifierFamily);

    // Entries 3..5 also feed the click-hotspot view; the others stay -1.
    compound.set_knob_function(4, 2);
    const std::vector<int> expected{-1, -1, -1, -1, 2, -1};
    for (std::size_t index = 0; index < expected.size(); ++index) {
        assert(compound.creature_event_config.event_config_value[index] ==
               expected[index]);
    }
    assert(compound.click_event_bounds_index.part_bounds_index[1] == 2);
    std::printf("object_command_family case=initial_mappings ok\n");
}

void compound_commands() {
    CompoundObject compound;
    // Fresh compound object: family 3, both commands land.
    assert((run(kCompoundScript, compound, true, false) ==
            std::vector<std::string>{"knob 0 7", "spot 1"}));
    // `setv clas` to family 2 (the Refrigerator COB): both are ignored.
    compound.set_classifier_base(kFridgeClassifier);
    assert(run(kCompoundScript, compound, true, false).empty());
    // Back to family 3 by script: admitted again.
    compound.set_classifier_base(kFamilyThreeClassifier);
    assert((run(kCompoundScript, compound, true, false) ==
            std::vector<std::string>{"knob 0 7", "spot 1"}));
    // Family 3 on an object that is not a compound: the original would
    // write past the object; nothing is written here.
    assert(run(kCompoundScript, compound, false, false).empty());
    // Index 6 is outside the six mappings and bounds in either case.
    assert(run("knob 6 7,spot 6 1 2 3 4,endm", compound, true, false).empty());
    std::printf("object_command_family case=compound_commands ok\n");
}

void vehicle_commands() {
    CompoundObject vehicle;  // stands in for the target; the host says Vehicle
    assert((run(kVehicleScript, vehicle, true, true) ==
            std::vector<std::string>{"cabn", "gpas", "dpas"}));
    vehicle.set_classifier_base(kFridgeClassifier);
    assert(run(kVehicleScript, vehicle, true, true).empty());
    // A family-3 compound object that is not a Vehicle: the original reads
    // and writes Vehicle fields past the object; nothing happens here.
    vehicle.set_classifier_base(kFamilyThreeClassifier);
    assert(run(kVehicleScript, vehicle, true, false).empty());
    std::printf("object_command_family case=vehicle_commands ok\n");
}

} // namespace

int main() {
    initial_mappings();
    compound_commands();
    vehicle_commands();
    return 0;
}
