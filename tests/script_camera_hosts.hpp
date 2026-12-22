#pragma once

// Hosts that run the camera commands of CAOS (`sys: cmra`, `sys: camt`)
// against a view state, for tests/c1_view_navigation_test.cpp and
// tests/equivalence/view_equivalence.cpp.

#include "objects/object.hpp"
#include "scripting/macro.hpp"
#include "ui/views.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace script_camera {

namespace scripting = creatures1::scripting;
namespace ui = creatures1::ui;
using creatures1::objects::Object;

// Literal operands need no world: every query answers nothing.
class NullMacroRuntime final : public scripting::MacroRuntimeHost {
public:
    bool is_live_object(const Object*) const override { return false; }
    bool is_creature_object(const Object&) const override { return false; }
    bool is_simple_object(const Object&) const override { return false; }
    bool is_compound_object(const Object&) const override { return false; }
    bool is_vehicle_object(const Object&) const override { return false; }
    std::int32_t vehicle_movement_vector_x(const Object&) const override {
        return 0;
    }
    std::int32_t vehicle_movement_vector_y(const Object&) const override {
        return 0;
    }
    void set_vehicle_movement_vector_x(Object&, std::int32_t) override {}
    void set_vehicle_movement_vector_y(Object&, std::int32_t) override {}
    std::uint32_t creature_value(const Object&, scripting::MacroCreatureValue,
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
    std::uint32_t viewport_value(scripting::MacroViewportValue) const override {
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
        const scripting::MacroClassifierPattern&) const override {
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
    void set_viewport_value(scripting::MacroViewportValue, std::uint32_t) override {}
    void set_creature_value(Object&, scripting::MacroCreatureAssignment,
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
    void drive_presentation_for_bound_creatures(Object&) override {}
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
    void set_compound_part_bounds(Object&, std::uint32_t, std::int32_t,
                                  std::int32_t, std::int32_t,
                                  std::int32_t) override {}
    void set_compound_knob_function(Object&, std::uint32_t,
                                    std::uint32_t) override {}
    void set_vehicle_creature_event_bounds(Object&, std::int32_t,
                                           std::int32_t, std::int32_t,
                                           std::int32_t) override {}
    void grab_vehicle_passengers(Object&) override {}
    void set_object_bounds_mode(Object&, std::uint32_t) override {}
    void update_object_movement_bounds(Object&) override {}
    void note_egg_state_change() override {}
};

// The game's host (WindowsMacroHost) hands the mode to the world view and
// the origin to the renderer.  Here the view is `state` and the origin is
// recorded with the view host's own calls, so their order shows too.
class SystemHost final : public scripting::MacroSystemHost {
public:
    SystemHost(ui::SfcViewState& state, ui::SfcViewHost& view,
               std::vector<std::string>& calls)
        : state_(state), view_(view), calls_(calls) {}

    void report_syntax_error(scripting::Macro&,
                             const scripting::MacroSyntaxDiagnostic&) override {
        calls_.push_back("syntax error");
    }
    void set_manual_viewport_navigation() override {
        ui::set_viewport_navigation_mode(state_, view_, true);
    }
    void set_viewport_origin(int x, int y) override {
        calls_.push_back("origin " + std::to_string(x) + " " +
                         std::to_string(y));
    }
    void follow_macro_target(scripting::Macro& macro) override {
        calls_.push_back(macro.object_context.target_object != nullptr
                             ? "target"
                             : "no target");
    }

    void move_main_window(int, int, int, int) override { unexpected(); }
    void send_main_frame_command(std::uint32_t) override { unexpected(); }
    void open_world_file(std::string_view) override { unexpected(); }
    void set_ground_height(std::uint32_t, std::uint32_t) override {
        unexpected();
    }
    void set_room_definition(std::uint32_t, int, int, int, int,
                             std::uint32_t) override {
        unexpected();
    }
    void bring_main_window_to_front() override { calls_.push_back("front"); }
    void report_unsupported_language_version(scripting::Macro&, std::uint32_t,
                                             std::uint32_t) override {
        unexpected();
    }
    void set_dirty_world_rect(int, int, int, int) override { unexpected(); }
    void remove_script_definition(scripting::ScriptClassifier) override {
        unexpected();
    }

private:
    void unexpected() { calls_.push_back("unexpected system call"); }

    ui::SfcViewState& state_;
    ui::SfcViewHost& view_;
    std::vector<std::string>& calls_;
};

// Runs what follows `sys: ` in a script, e.g. "cmra 1000 300".
inline void run_system_command(std::string_view command, Object* target,
                               ui::SfcViewState& state, ui::SfcViewHost& view,
                               std::vector<std::string>& calls) {
    scripting::Macro macro;
    macro.load_script_text(command);
    macro.object_context.target_object = target;
    SystemHost system(state, view, calls);
    NullMacroRuntime runtime;
    macro.execute_system_caos_command(system, runtime);
}

}  // namespace script_camera
