#include "common/compat.hpp"
#include "scripting/macro.hpp"
#include "scripting/classifier_scripts.hpp"
#include "scripting/tables.hpp"
#include "objects/object.hpp"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace c1 = creatures1;
using c1::objects::Object;
using c1::scripting::CaosToken;
using c1::scripting::Macro;
using c1::scripting::MacroClassifierPattern;
using c1::scripting::MacroCommandHost;
using c1::scripting::MacroControlFlowResult;
using c1::scripting::MacroCreatureAssignment;
using c1::scripting::MacroCreatureValue;
using c1::scripting::MacroInterpreterFinalization;
using c1::scripting::MacroInterpreterTrace;
using c1::scripting::MacroRuntimeHost;
using c1::scripting::MacroSyntaxDiagnostic;
using c1::scripting::MacroViewportValue;

namespace {

// This is deliberately a test-only null adapter. It proves that the outer
// interpreter and trace seam execute without smuggling a fake application or
// scheduler implementation into the clean source lane.
class NullRuntime : public MacroRuntimeHost {
public:
    // The trace host has no world, so every object value is refused; the
    // trace scripts pass objects only through context fields.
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

class NullDiagnostics final : public MacroCommandHost {
public:
    void report_syntax_error(Macro&, const MacroSyntaxDiagnostic&) override {}
};

class ThrowingDiagnostics final : public MacroCommandHost {
public:
    void report_syntax_error(Macro&, const MacroSyntaxDiagnostic&) override {
        throw std::runtime_error("test syntax exception");
    }
};

class RecordingExceptions final : public c1::scripting::MacroExceptionHost {
public:
    void report_execution_exception(
        Macro&, const c1::scripting::MacroExecutionExceptionDiagnostic& diagnostic)
        override {
        ++reports;
        last_token = diagnostic.offending_token;
    }

    std::size_t reports = 0;
    CaosToken last_token = 0;
};

class NullExecutionHost final : public c1::scripting::MacroExecutionHost {
public:
    Object* selected_creature() const override { return nullptr; }
    Object* initial_auxiliary_object() const override { return nullptr; }
    Object* resolve_it_object(Object*) const override { return nullptr; }
};

class TestInterpreterHost final : public c1::scripting::MacroInterpreterHost {
public:
    c1::scripting::MacroInterpreterBindings bindings;

    c1::scripting::MacroInterpreterBindings interpreter_bindings() override {
        ++binding_requests;
        return bindings;
    }
    void report_too_many_macros(Macro&, std::size_t) override {
        ++too_many_reports;
    }

    std::size_t binding_requests = 0;
    std::size_t too_many_reports = 0;
};

class Trace final : public MacroInterpreterTrace {
public:
    void command_fetched(Macro&, CaosToken token,
                         std::size_t command_start) override {
        ++fetches;
        last_token = token;
        last_command_start = command_start;
    }
    void command_result(Macro&, CaosToken token, MacroControlFlowResult result,
                        std::size_t cursor_after_dispatch) override {
        ++results;
        last_token = token;
        last_result = result;
        last_cursor = cursor_after_dispatch;
    }
    void iteration_finalized(Macro&, MacroInterpreterFinalization finalization,
                             std::size_t cursor_after_finalization) override {
        ++finalizations;
        last_finalization = finalization;
        last_cursor = cursor_after_finalization;
    }
    void execution_exception(Macro&) override { ++exceptions; }
    void scheduler_action(Macro&, MacroInterpreterFinalization action) override {
        ++scheduler_actions;
        last_scheduler_action = action;
    }

    std::size_t fetches = 0;
    std::size_t results = 0;
    std::size_t finalizations = 0;
    std::size_t exceptions = 0;
    std::size_t scheduler_actions = 0;
    CaosToken last_token = 0;
    std::size_t last_command_start = 0;
    std::size_t last_cursor = 0;
    MacroControlFlowResult last_result =
        MacroControlFlowResult::execution_terminated;
    MacroInterpreterFinalization last_finalization =
        MacroInterpreterFinalization::continue_dispatch;
    MacroInterpreterFinalization last_scheduler_action =
        MacroInterpreterFinalization::continue_dispatch;
};

void run_endm_trace_probe() {
    NullRuntime runtime;
    NullDiagnostics diagnostics;
    Trace trace;
    Macro macro;
    macro.capture_output_enabled = true;
    macro.load_script_text("endm");

    c1::scripting::MacroInterpreterBindings bindings;
    bindings.runtime = &runtime;
    bindings.diagnostics = &diagnostics;
    bindings.trace = &trace;
    const MacroControlFlowResult result = macro.execute_interpreter(bindings);

    assert(result == MacroControlFlowResult::scheduler_cleanup_required);
    assert(trace.fetches == 1);
    assert(trace.results == 1);
    assert(trace.finalizations == 0);
    assert(trace.exceptions == 0);
    assert(trace.scheduler_actions == 1);
    assert(trace.last_command_start == 0);
    assert(trace.last_result ==
           MacroControlFlowResult::scheduler_cleanup_required);
    assert(trace.last_scheduler_action ==
           MacroInterpreterFinalization::remove_from_scheduler_and_retain);
    std::printf("trace_probe case=endm fetches=%zu results=%zu finalizations=%zu exceptions=%zu scheduler_actions=%zu result=%u\n",
                trace.fetches, trace.results, trace.finalizations,
                trace.exceptions, trace.scheduler_actions,
                static_cast<unsigned>(result));
}

void run_wait_trace_probe() {
    NullRuntime runtime;
    NullDiagnostics diagnostics;
    Trace trace;
    Macro macro;
    macro.capture_output_enabled = true;

    // The clean source stores one five-byte command record at a time: four
    // command bytes followed by its separator/record byte.  Install the
    // exact packed bytes so this probe measures wait's native cursor rewind;
    // the existing endm probe separately covers scheduler termination.
    macro.script_buffer = "wait,2";
    macro.script_capacity_bytes =
        static_cast<std::uint32_t>(macro.script_buffer.size());

    c1::scripting::MacroInterpreterBindings bindings;
    bindings.runtime = &runtime;
    bindings.diagnostics = &diagnostics;
    bindings.trace = &trace;
    const MacroControlFlowResult result = macro.execute_interpreter(bindings);

    // A completed wait ends the command with cursor_changed (it jumps past
    // the iteration-complete join), and a capturing macro carries on.  With
    // no endm the cursor then runs past the script buffer, which takes the
    // interpreter's release path: execution_terminated, with no scheduler
    // finalization recorded.
    assert(result == MacroControlFlowResult::execution_terminated);
    assert(trace.fetches == 2);
    assert(trace.results == 2);
    assert(trace.finalizations == 2);
    assert(trace.exceptions == 0);
    assert(trace.scheduler_actions == 0);
    assert(trace.last_command_start == 0);
    assert(trace.last_result == MacroControlFlowResult::cursor_changed);
    assert(trace.last_finalization ==
           MacroInterpreterFinalization::continue_dispatch);
    std::printf("trace_probe case=wait_rewind fetches=%zu results=%zu finalizations=%zu exceptions=%zu scheduler_actions=%zu result=%u\n",
                trace.fetches, trace.results, trace.finalizations,
                trace.exceptions, trace.scheduler_actions,
                static_cast<unsigned>(result));
}

void run_anim_scheduler_boundary_probe() {
    NullRuntime runtime;
    NullDiagnostics diagnostics;
    Trace trace;
    Macro macro;
    macro.load_script_text("anim [01R]");

    c1::scripting::MacroInterpreterBindings bindings;
    bindings.runtime = &runtime;
    bindings.diagnostics = &diagnostics;
    bindings.trace = &trace;
    const MacroControlFlowResult result = macro.execute_interpreter(bindings);

    // ANIM has a target-independent parser path even with the null target
    // used by this test. Native finalization returns to the world scheduler
    // after installing the sequence; it must not dispatch another command in
    // this same interpreter pass.
    assert(result == MacroControlFlowResult::interpreter_returned);
    assert(trace.fetches == 1);
    assert(trace.results == 1);
    assert(trace.last_result == MacroControlFlowResult::cursor_changed);
    assert(trace.finalizations == 1);
    assert(trace.last_finalization ==
           MacroInterpreterFinalization::return_to_caller);
    std::printf("trace_probe case=anim_scheduler_boundary fetches=%zu results=%zu finalizations=%zu result=%u\n",
                trace.fetches, trace.results, trace.finalizations,
                static_cast<unsigned>(result));
}

void run_exception_trace_probe() {
    NullRuntime runtime;
    ThrowingDiagnostics diagnostics;
    RecordingExceptions exceptions;
    Trace trace;
    Macro macro;
    macro.capture_output_enabled = true;
    macro.script_buffer = "xxxx";
    macro.script_capacity_bytes = 5;

    c1::scripting::MacroInterpreterBindings bindings;
    bindings.runtime = &runtime;
    bindings.diagnostics = &diagnostics;
    bindings.exceptions = &exceptions;
    bindings.trace = &trace;
    const MacroControlFlowResult result = macro.execute_interpreter(bindings);

    assert(result == MacroControlFlowResult::scheduler_cleanup_required);
    assert(trace.fetches == 1);
    assert(trace.results == 1);
    assert(trace.finalizations == 1);
    assert(trace.exceptions == 1);
    assert(trace.scheduler_actions == 1);
    assert(trace.last_result ==
           MacroControlFlowResult::execution_terminated);
    assert(trace.last_finalization ==
           MacroInterpreterFinalization::remove_from_scheduler_and_retain);
    assert(exceptions.reports == 1);
    assert(exceptions.last_token != 0);
    std::printf("trace_probe case=exception_cleanup fetches=%zu results=%zu finalizations=%zu exceptions=%zu scheduler_actions=%zu result=%u reports=%zu\n",
                trace.fetches, trace.results, trace.finalizations,
                trace.exceptions, trace.scheduler_actions,
                static_cast<unsigned>(result), exceptions.reports);
}

void run_scheduler_adapter_output_probe() {
    NullRuntime runtime;
    NullDiagnostics diagnostics;
    Trace trace;
    NullExecutionHost execution_host;
    TestInterpreterHost interpreter_host;
    interpreter_host.bindings.runtime = &runtime;
    interpreter_host.bindings.diagnostics = &diagnostics;
    interpreter_host.bindings.trace = &trace;
    c1::scripting::MacroSchedulerHostAdapter scheduler_host(
        execution_host, interpreter_host);

    Macro macro;
    macro.load_script_text("endm");
    std::string output = "stale output";
    const std::size_t output_length =
        macro.execute_to_output_buffer(scheduler_host, output);

    assert(output_length == 0);
    assert(output.empty());
    assert(interpreter_host.binding_requests == 1);
    assert(trace.fetches == 1);
    assert(trace.scheduler_actions == 1);
    std::printf("trace_probe case=scheduler_adapter_output fetches=%zu results=%zu finalizations=%zu exceptions=%zu scheduler_actions=%zu output_length=%zu\n",
                trace.fetches, trace.results, trace.finalizations,
                trace.exceptions, trace.scheduler_actions, output_length);
}

// `repe` ends the loop when the decremented count is not above zero as a
// signed value (native 0041e764..0041e769), so the body of `reps` runs once
// for a count of one, zero or anything negative.  The trace counts the
// commands fetched: `setv`, `reps`, the body's `setv` and `repe` once per
// pass, and `endm`.
void run_counted_repeat_probe() {
    struct Case {
        const char* count;
        std::size_t passes;
    };
    const Case cases[] = {
        {"3", 3},  {"2", 2},  {"1", 1},           {"0", 1},
        {"-1", 1}, {"-5", 1}, {"-2147483647", 1},
    };
    for (const Case& test : cases) {
        NullRuntime runtime;
        NullDiagnostics diagnostics;
        Trace trace;
        Macro macro;
        const std::string script = std::string("setv var1 ") + test.count +
                                   ",reps var1,setv var0 0,repe,endm";
        macro.load_script_text(script.c_str());

        c1::scripting::MacroInterpreterBindings bindings;
        bindings.runtime = &runtime;
        bindings.diagnostics = &diagnostics;
        bindings.trace = &trace;
        const MacroControlFlowResult result = macro.execute_interpreter(bindings);

        const std::size_t expected = 3 + 2 * test.passes;
        if (result != MacroControlFlowResult::scheduler_cleanup_required ||
            trace.fetches != expected) {
            std::printf("counted repeat: reps %s fetched %zu commands, expected %zu\n",
                        test.count, trace.fetches, expected);
            std::fflush(stdout);
            assert(false);
        }
    }
    std::printf("trace_probe case=counted_repeat ok\n");
}

void run_scheduler_adapter_start_probe() {
    NullRuntime runtime;
    NullDiagnostics diagnostics;
    Trace trace;
    NullExecutionHost execution_host;
    TestInterpreterHost interpreter_host;
    interpreter_host.bindings.runtime = &runtime;
    interpreter_host.bindings.diagnostics = &diagnostics;
    interpreter_host.bindings.trace = &trace;
    c1::scripting::MacroSchedulerHostAdapter scheduler_host(
        execution_host, interpreter_host);

    Macro* macro = new Macro;
    macro->load_script_text("endm");
    const bool started = macro->start_execution(scheduler_host);

    assert(started);
    assert(c1::scripting::g_running_macros.empty());
    assert(interpreter_host.binding_requests == 1);
    assert(trace.fetches == 1);
    assert(trace.scheduler_actions == 1);
    std::printf("trace_probe case=scheduler_adapter_start fetches=%zu results=%zu finalizations=%zu exceptions=%zu scheduler_actions=%zu started=%u\n",
                trace.fetches, trace.results, trace.finalizations,
                trace.exceptions, trace.scheduler_actions,
                started ? 1u : 0u);
    // A finished script that was not marked destroy-when-finished is taken
    // off the scheduler and retained, so the caller still owns it.
    delete macro;
}

// A runtime whose one target object is a live Creature, counting how many
// times the interpreter hands it to insemination.
class InseminationRuntime final : public NullRuntime {
public:
    explicit InseminationRuntime(const Object& creature) : creature_(creature) {}
    bool is_live_object(const Object* object) const override {
        return object == &creature_;
    }
    bool is_creature_object(const Object& object) const override {
        return &object == &creature_;
    }
    void process_creature_insemination(Object& object) override {
        assert(&object == &creature_);
        ++inseminations;
    }
    std::size_t inseminations = 0;

private:
    const Object& creature_;
};

// MATE and its hidden F**K synonym share one native handler
// (ExecuteInterpreter @ 0x0041f0b6).  This goes through the full interpreter
// with the literal token, because F**K was once classified into a command
// family with no handler for it: every world mating script died at F**K
// before insemination, and a direct execute_mate_command() test could not
// see that.
void run_mate_synonym_dispatch_probe(const char* script_text) {
    Object creature;
    creature.set_classifier_base(0x04010000u);   // a norn
    InseminationRuntime runtime(creature);
    NullDiagnostics diagnostics;
    Trace trace;
    Macro macro;
    macro.capture_output_enabled = true;
    macro.load_script_text(script_text);
    macro.object_context.target_object = &creature;

    c1::scripting::MacroInterpreterBindings bindings;
    bindings.runtime = &runtime;
    bindings.diagnostics = &diagnostics;
    bindings.trace = &trace;
    const MacroControlFlowResult result = macro.execute_interpreter(bindings);

    assert(result == MacroControlFlowResult::scheduler_cleanup_required);
    assert(runtime.inseminations == 1);
    std::printf("trace_probe case=mate_synonym script=%s inseminations=%zu result=%u\n",
                script_text, runtime.inseminations,
                static_cast<unsigned>(result));
}

// A runtime whose one target is a live Creature; records whether each
// `drop` asked for the empty-handed Disappointment fallback.
class DropRuntime final : public NullRuntime {
public:
    explicit DropRuntime(const Object& creature) : creature_(creature) {}
    bool is_live_object(const Object* object) const override {
        return object == &creature_;
    }
    bool is_creature_object(const Object& object) const override {
        return &object == &creature_;
    }
    void notify_creature_dependents_on_removal(Object& object,
                                               bool disappoint_when_empty) override {
        assert(&object == &creature_);
        disappointments.push_back(disappoint_when_empty);
    }
    std::vector<bool> disappointments;

private:
    const Object& creature_;
};

// Holds whatever Macro::serialize writes, in order, and plays it back.
class MemoryMacroArchive final : public c1::scripting::MacroArchive {
public:
    bool loading() const override { return loading_; }
    void start_loading() { loading_ = true; cursor_ = 0; }
    std::uint32_t read_uint32() override { return std::get<std::uint32_t>(values_[cursor_++]); }
    std::int32_t read_int32() override { return std::get<std::int32_t>(values_[cursor_++]); }
    std::string read_string() override { return std::get<std::string>(values_[cursor_++]); }
    Object* read_object() override { return std::get<Object*>(values_[cursor_++]); }
    void write_uint32(std::uint32_t value) override { values_.emplace_back(value); }
    void write_int32(std::int32_t value) override { values_.emplace_back(value); }
    void write_string(std::string_view value) override { values_.emplace_back(std::string(value)); }
    void write_object(Object* object) override { values_.emplace_back(object); }

private:
    bool loading_ = false;
    std::size_t cursor_ = 0;
    std::vector<std::variant<std::uint32_t, std::int32_t, std::string, Object*>> values_;
};

// A kit's DDE host whose answers each probe sets.
class DdeOutputHost final : public c1::scripting::MacroDdeHost {
public:
    void report_syntax_error(Macro&, const MacroSyntaxDiagnostic&) override {
        ++syntax_errors;
    }
    void adjust_score(c1::scripting::DdeScoreCounter, std::int32_t) override {}
    void notify_score_changed() override {}
    void pan_view_to_selected_creature() override {}
    std::optional<std::string> query_getb(
        Macro&, c1::scripting::DdeGetBQuery query) override {
        if (!has_creature &&
            query != c1::scripting::DdeGetBQuery::selected_creature_status) {
            return std::nullopt;
        }
        switch (query) {
        case c1::scripting::DdeGetBQuery::creature_name: return name;
        case c1::scripting::DdeGetBQuery::creature_age: return age;
        case c1::scripting::DdeGetBQuery::selected_creature_status:
            return status;
        default: return std::string("a|b|");
        }
    }
    bool update_putb(Macro&, c1::scripting::DdePutBCommand,
                     std::string_view) override {
        return false;
    }
    std::string render_learned_words(Macro&, std::uint32_t index) override {
        return index < 16 && has_blackboard ? "7|word" : "";
    }
    std::string render_brain_lobe(Macro&) override {
        return has_creature ? lobe : "";
    }
    std::string render_gene_counts(Macro&) override { return gene; }
    std::string render_cell_values(Macro&, std::uint32_t, std::uint32_t,
                                   std::uint32_t) override {
        return {};
    }
    void record_creature_death(Macro&) override {}
    std::string render_ecology(Macro&) override { return {}; }
    std::string render_dendrites(Macro&, std::uint32_t, std::uint32_t,
                                 std::uint32_t) override {
        return {};
    }
    bool capture_picture(Macro&, std::uint8_t, std::uint8_t,
                         std::string& output_path) override {
        if (!has_creature) {
            return false;
        }
        output_path = "temp.spr";
        return true;
    }

    bool has_creature = true;
    bool has_blackboard = true;
    std::string name = "Annabel";
    std::string age = " 1:05";
    std::string status;
    std::string lobe;
    std::string gene;
    int syntax_errors = 0;
};

// The reply a kit gets for `script`: the bytes execute_to_output_buffer
// hands the caller, its terminator included.
std::string kit_reply(const std::string& script, DdeOutputHost& dde) {
    NullRuntime runtime;
    NullExecutionHost execution_host;
    TestInterpreterHost interpreter_host;
    interpreter_host.bindings.runtime = &runtime;
    interpreter_host.bindings.diagnostics = &dde;
    interpreter_host.bindings.dde = &dde;
    c1::scripting::MacroSchedulerHostAdapter scheduler_host(
        execution_host, interpreter_host);
    Macro macro;
    macro.load_script_text(script);
    std::string reply;
    const std::size_t length =
        macro.execute_to_output_buffer(scheduler_host, reply);
    assert(length == reply.size());
    return reply;
}

std::string bytes(std::initializer_list<int> values) {
    std::string text;
    for (const int value : values) {
        text.push_back(static_cast<char>(value));
    }
    return text;
}

// ExecuteDDECommand @0041bcb0 keeps a write position (+0xbc) and a reply
// length (+0xc0).  putv, puts, word, gene, gids and dde: scrp append (both
// advance); the getb queries, lobe and pict write at the position without
// moving it and set the length; a failed query sets the length to 0.  The
// reply is the first `length` bytes with the last one made NUL.
void run_dde_output_position_probe() {
    const std::string N(1, '\0');
    DdeOutputHost dde;
    // Appending writers.
    assert(kit_reply("dde: putv 5", dde) == "5" + N);
    assert(kit_reply("dde: putv 5,dde: putv -6", dde) == "5|-6" + N);
    assert(kit_reply("dde: puts [abc],dde: putv 5", dde) == "abc|5" + N);
    assert(kit_reply("dde: putv 5,dde: word 3", dde) == "5|7|word" + N);
    dde.gene = "1|2|";
    assert(kit_reply("dde: putv 5,dde: gene", dde) == "5|1|2" + N);
    dde.gene.clear();
    assert(kit_reply("dde: putv 5,dde: gene", dde) == "5" + N);

    // A getb query alone: its text, the NUL counted.
    assert(kit_reply("dde: getb cnam", dde) == "Annabel" + N);
    // After other output the query writes at the position and sets the
    // length to its own text + 1, counted from the start of the reply.
    assert(kit_reply("dde: putv 5,dde: getb cnam", dde) == "5|Annab" + N);
    // The position does not move, so a later writer overwrites the text
    // and adds to the length: "5|" + NUL over "Ann", the rest of the name
    // and its NUL stay, and two bytes the macro never wrote close it.
    assert(kit_reply("dde: getb cnam,dde: putv 5", dde) ==
           "5|" + N + "abel" + N + N + N);
    // ctim adds its text + 2 to the length instead of setting it.
    assert(kit_reply("dde: getb ctim", dde) == " 1:05" + N + N);
    assert(kit_reply("dde: putv 5,dde: getb ctim", dde) ==
           "5| 1:05" + N + N);
    // ovvd with no creatures: an empty text, length 1.
    assert(kit_reply("dde: putv 5,dde: getb ovvd", dde) == N);

    // A query with no creature target sets the length to 0 and keeps the
    // bytes and the position: the next putv counts from 0 again.
    dde.has_creature = false;
    assert(kit_reply("dde: putv 5,dde: getb data", dde).empty());
    assert(kit_reply("dde: putv 5,dde: getb data,dde: putv 6", dde) ==
           "5" + N);
    assert(kit_reply("dde: putv 5,dde: lobe", dde).empty());
    assert(kit_reply("dde: putv 5,dde: pict ab", dde).empty());
    dde.has_creature = true;
    dde.has_blackboard = false;
    assert(kit_reply("dde: putv 5,dde: word 3", dde).empty());
    assert(kit_reply("dde: putv 5,dde: word 16", dde).empty());
    dde.has_blackboard = true;

    // lobe: count byte, five bytes, 0xff at the position; the position
    // passes the lobe bytes but not the 0xff, the length is set to 7.
    dde.lobe = bytes({1, 10, 11, 12, 13, 14, 0xff});
    assert(kit_reply("dde: lobe", dde) == bytes({1, 10, 11, 12, 13, 14, 0}));
    assert(kit_reply("dde: putv 5,dde: lobe", dde) ==
           "5|" + bytes({1, 10, 11, 12, 0}));
    // A putv after it overwrites the 0xff and adds to the set length.
    assert(kit_reply("dde: lobe,dde: putv 5", dde) ==
           bytes({1, 10, 11, 12, 13, 14, '5', '|', 0}));

    // pict: the path at the position, length set to strlen + 1.
    assert(kit_reply("dde: pict ab", dde) == "temp.spr" + N);
    assert(kit_reply("dde: putv 5,dde: pict ab", dde) == "5|temp.s" + N);

    // dde: scrp: a miss appends a bare bar; it no longer discards the
    // output before it.
    assert(kit_reply("dde: putv 5,dde: scrp 9 9 9 9", dde) == "5|" + N);
    // gids with an unknown granularity still prints the empty set's bar.
    assert(kit_reply("dde: gids zzzz", dde) == N);
    assert(kit_reply("dde: putv 5,dde: gids zzzz", dde) == "5|" + N);
    // An unknown subcommand is a syntax error and leaves the output alone;
    // an unknown getb query is silent.
    dde.syntax_errors = 0;
    assert(kit_reply("dde: putv 5,dde: zzzz,dde: putv 6", dde) == "5|6" + N);
    assert(dde.syntax_errors == 1);
    assert(kit_reply("dde: putv 5,dde: getb zzzz", dde) == "5" + N);
    assert(dde.syntax_errors == 1);
    // No output at all is an empty reply.
    assert(kit_reply("setv var0 1", dde).empty());
    std::printf("trace_probe case=dde_output_position ok\n");
}

void set_scriptorium(std::initializer_list<std::pair<std::uint8_t, const char*>> scripts) {
    std::size_t index = 0;
    for (const auto& [family, text] : scripts) {
        c1::scripting::ScriptDefinitionEntry& entry =
            c1::scripting::g_script_definition_entries[index++];
        entry.script_text = text;
        entry.classifier_event = {};
        entry.classifier_event.family = family;
    }
    c1::scripting::g_script_definition_count = index;
}

// Runs `drop,endm` as a creature's macro, either straight through or after
// a save and load, and returns whether drop asked for Disappointment.  The
// started macro's provenance is what execute_script_for_classifier sets.
bool drop_disappoints(const char* text, bool started_as_object_script,
                      bool save_and_load) {
    Object creature;
    creature.set_classifier_base(0x04010000u);   // a norn
    DropRuntime runtime(creature);
    NullDiagnostics diagnostics;
    Trace trace;

    // A non-capturing macro deletes itself when its script ends, as the
    // original's does, so the macro that runs must be heap-allocated.
    Macro* started = new Macro;
    started->load_script_text(text);
    started->object_context.script_owner = &creature;
    started->object_context.target_object = &creature;
    started->creature_runs_object_script = started_as_object_script;

    Macro* running = started;
    if (save_and_load) {
        MemoryMacroArchive archive;
        started->serialize(archive);
        archive.start_loading();
        running = new Macro;
        running->serialize(archive);
        delete started;
    }

    // Outside the scheduler nothing else owns the macro.  Marked
    // destroy-when-finished, a script that ends deletes its Macro; one that
    // is still suspended (a `wait`, or an `appr` still walking) returns to
    // its caller alive, and the test deletes it.
    running->destroy_when_finished = true;

    c1::scripting::MacroInterpreterBindings bindings;
    bindings.runtime = &runtime;
    bindings.diagnostics = &diagnostics;
    bindings.trace = &trace;
    if (running->execute_interpreter(bindings) ==
        MacroControlFlowResult::interpreter_returned) {
        delete running;
    }
    assert(runtime.disappointments.size() == 1);
    return runtime.disappointments[0];
}

// An empty-handed creature's `drop` disappoints it only in its own scripts,
// not in the script another object gives it to push or pull that object --
// and a saved world must keep that distinction after it is loaded.
void run_drop_disappointment_save_load_probe() {
    set_scriptorium({{2, "drop,endm"}, {4, "drop,wait 1,endm"}});

    // Food's push script, run straight through and after a save/load.
    assert(!drop_disappoints("drop,endm", true, false));
    assert(!drop_disappoints("drop,endm", true, true));
    // The creature's own script disappoints, before and after.
    assert(drop_disappoints("drop,wait 1,endm", false, false));
    assert(drop_disappoints("drop,wait 1,endm", false, true));
    // CAOS from the pipe or the injector is in no scriptorium entry.
    assert(drop_disappoints("drop,stop,endm", false, true));
    // A running `appr` rewrites itself to `APPR`; case does not matter.
    set_scriptorium({{2, "drop,appr,endm"}});
    assert(!drop_disappoints("drop,APPR,endm", true, true));
    // Loading terminates a script that does not end in exactly `endm`, so
    // the stored text is compared as it was loaded.
    set_scriptorium({{2, "drop"}});
    assert(!drop_disappoints("drop", true, true));
    set_scriptorium({{2, "drop,ENDM"}});
    assert(!drop_disappoints("drop,ENDM", true, true));
    set_scriptorium({});
    std::printf("trace_probe case=drop_disappointment_save_load ok\n");
    std::fflush(stdout);
}

// Records what `scrp` installs; nothing is replaced and the table never fills
// in these probes.
class RecordingScriptInstall final
    : public c1::scripting::ScriptDefinitionInstallHost {
public:
    void report_archive_not_loading() override {}
    bool confirm_script_replacement(c1::scripting::ScriptClassifier,
                                    std::string_view,
                                    std::string_view) override {
        ++questions;
        return true;
    }
    void report_script_table_full() override {}
    int questions = 0;
};

// Records the classifier `scrx` asks the registry to remove.
class RecordingScriptRemoval final : public c1::scripting::MacroSystemHost {
public:
    void report_syntax_error(Macro&, const MacroSyntaxDiagnostic&) override {}
    void move_main_window(int, int, int, int) override {}
    void send_main_frame_command(std::uint32_t) override {}
    void set_manual_viewport_navigation() override {}
    void set_viewport_origin(int, int) override {}
    void open_world_file(std::string_view) override {}
    void set_ground_height(std::uint32_t, std::uint32_t) override {}
    void set_room_definition(std::uint32_t, int, int, int, int,
                             std::uint32_t) override {}
    void bring_main_window_to_front() override {}
    void report_unsupported_language_version(Macro&, std::uint32_t,
                                             std::uint32_t) override {}
    void follow_macro_target(Macro&) override {}
    void set_dirty_world_rect(int, int, int, int) override {}
    void remove_script_definition(
        c1::scripting::ScriptClassifier classifier) override {
        removed.push_back(classifier);
    }
    std::vector<c1::scripting::ScriptClassifier> removed;
};

std::uint32_t packed(const c1::scripting::ScriptClassifier& classifier) {
    return static_cast<std::uint32_t>(classifier.family) << 24 |
           static_cast<std::uint32_t>(classifier.genus) << 16 |
           static_cast<std::uint32_t>(classifier.species) << 8 |
           static_cast<std::uint32_t>(classifier.event);
}

// Runs `scrp <operands>,setv obv0 7` and returns the classifier the script
// was stored under, packed as family/genus/species/event bytes.
std::uint32_t scrp_key(const char* operands) {
    c1::scripting::g_script_definition_count = 0;
    NullRuntime runtime;
    NullDiagnostics diagnostics;
    RecordingScriptInstall scripts;
    Macro macro;
    macro.load_script_text(std::string("scrp ") + operands + ",setv obv0 7");

    c1::scripting::MacroInterpreterBindings bindings;
    bindings.runtime = &runtime;
    bindings.diagnostics = &diagnostics;
    bindings.scripts = &scripts;
    const MacroControlFlowResult result = macro.execute_interpreter(bindings);
    assert(result == MacroControlFlowResult::interpreter_returned);
    assert(c1::scripting::g_script_definition_count == 1);
    const c1::scripting::ScriptDefinitionEntry& entry =
        c1::scripting::g_script_definition_entries[0];
    assert(entry.script_text.rfind("setv obv0 7", 0) == 0);
    const std::uint32_t key = packed(entry.classifier_event);
    c1::scripting::g_script_definition_count = 0;
    return key;
}

std::uint32_t scrx_key(const char* operands) {
    NullRuntime runtime;
    RecordingScriptRemoval system;
    Macro macro;
    macro.load_script_text(std::string("scrx ") + operands + ",endm");

    c1::scripting::MacroInterpreterBindings bindings;
    bindings.runtime = &runtime;
    bindings.diagnostics = &system;
    bindings.system = &system;
    const MacroControlFlowResult result = macro.execute_interpreter(bindings);
    // Row 112: the script goes on to its `endm`; native returns at once.
    assert(result == (LC_FIX(112)
                          ? MacroControlFlowResult::scheduler_cleanup_required
                          : MacroControlFlowResult::interpreter_returned));
    assert(system.removed.size() == 1);
    return packed(system.removed[0]);
}

// A DDE host whose answers the probe sets; it records nothing else.
class ScriptedDde : public c1::scripting::MacroDdeHost {
public:
    void report_syntax_error(Macro&, const MacroSyntaxDiagnostic&) override {}
    void adjust_score(c1::scripting::DdeScoreCounter, std::int32_t) override {}
    void notify_score_changed() override {}
    void pan_view_to_selected_creature() override {}
    std::optional<std::string> query_getb(
        Macro&, c1::scripting::DdeGetBQuery query) override {
        const auto found = getb.find(static_cast<int>(query));
        if (found == getb.end()) {
            return std::nullopt;
        }
        return found->second;
    }
    bool update_putb(Macro&, c1::scripting::DdePutBCommand,
                     std::string_view) override {
        return false;
    }
    std::string render_learned_words(Macro&, std::uint32_t) override {
        return word;
    }
    std::string render_brain_lobe(Macro&) override { return lobe; }
    std::string render_gene_counts(Macro&) override { return gene; }
    std::string render_cell_values(Macro&, std::uint32_t, std::uint32_t,
                                   std::uint32_t) override {
        return cell;
    }
    void record_creature_death(Macro&) override {}
    std::string render_ecology(Macro&) override { return {}; }
    std::string render_dendrites(Macro&, std::uint32_t, std::uint32_t,
                                 std::uint32_t) override {
        return {};
    }
    bool capture_picture(Macro&, std::uint8_t, std::uint8_t,
                         std::string& output_path) override {
        if (picture.empty()) {
            return false;
        }
        output_path = picture;
        return true;
    }

    std::map<int, std::string> getb;
    std::string word;
    std::string lobe;
    std::string gene;
    std::string cell;
    std::string picture;
};

// Runs `script` as a kit's macro and returns the reply: the bytes
// execute_to_output_buffer hands the caller, terminator included.
std::string dde_reply(const std::string& script, ScriptedDde& dde) {
    NullRuntime runtime;
    NullExecutionHost execution_host;
    TestInterpreterHost interpreter_host;
    interpreter_host.bindings.runtime = &runtime;
    interpreter_host.bindings.diagnostics = &dde;
    interpreter_host.bindings.dde = &dde;
    c1::scripting::MacroSchedulerHostAdapter scheduler_host(
        execution_host, interpreter_host);
    Macro macro;
    macro.load_script_text(script);
    std::string reply;
    const std::size_t length =
        macro.execute_to_output_buffer(scheduler_host, reply);
    assert(length == reply.size());
    return reply;
}

// `scrp` and `scrx` (ExecuteInterpreter 0041fdfc / 00420a1d) key a script
// as family << 24 | genus << 16 | species << 8 | event over the full
// operands, so an operand above 255 sets bits of the field above it.  It is
// an OR, not a sum: `2 7 502` is still genus 7.
void run_script_classifier_key_probe() {
    for (const auto scrp_or_scrx : {&scrp_key, &scrx_key}) {
        const auto key = scrp_or_scrx;
        // In range: each operand is its own byte.
        assert(key("2 7 246 9") == 0x0207f609u);
        assert(key("0 0 0 0") == 0x00000000u);
        assert(key("255 255 255 255") == 0xffffffffu);
        // Species 256 sets genus bit 0; 255 does not spill.
        assert(key("2 6 256 9") == 0x02070009u);
        assert(key("2 6 255 9") == 0x0206ff09u);
        // The COB case and its OR-not-sum checks.
        assert(key("2 6 502 9") == 0x0207f609u);   // 6 | 1 = 7
        assert(key("2 5 758 9") == 0x0207f609u);   // 5 | 2 = 7
        assert(key("2 7 502 9") == 0x0207f609u);   // 7 | 1 = 7, not 8
        // Event and genus spill the same way.
        assert(key("2 7 246 265") == 0x0207f709u);
        assert(key("2 263 0 0") == 0x03070000u);
        // A negative operand fills every field above it.
        assert(key("2 8 -10 9") == 0xfffff609u);
    }
    // `dde: scrp` (0041c467) looks the script up by the same key.
    c1::scripting::ScriptDefinitionEntry& entry =
        c1::scripting::g_script_definition_entries[0];
    entry.script_text = "setv obv0 7,endm";
    entry.classifier_event = {};
    entry.classifier_event.family = 2;
    entry.classifier_event.genus = 7;
    entry.classifier_event.species = 246;
    entry.classifier_event.event = static_cast<c1::scripting::ScriptEvent>(9);
    c1::scripting::g_script_definition_count = 1;
    ScriptedDde dde;
    const std::string found = std::string("setv obv0 7,endm") + '\0';
    assert(dde_reply("dde: scrp 2 7 246 9", dde) == found);
    assert(dde_reply("dde: scrp 2 6 502 9", dde) == found);
    assert(dde_reply("dde: scrp 2 6 246 9", dde) == std::string(1, '\0'));
    c1::scripting::g_script_definition_count = 0;
    std::printf("trace_probe case=script_classifier_key ok\n");
}

// A COB whose script is one of original-bugs.md rows 137 and 138 is repaired
// when `scrp` stores it, so injecting it a second time finds the same script
// and asks no question.  Another text under that classifier is stored as it
// is, and replacing the repaired one with it asks.
void run_cob_script_repair_probe() {
    NullRuntime runtime;
    NullDiagnostics diagnostics;
    RecordingScriptInstall scripts;
    c1::scripting::MacroInterpreterBindings bindings;
    bindings.runtime = &runtime;
    bindings.diagnostics = &diagnostics;
    bindings.scripts = &scripts;
    const auto inject = [&](const char* text) {
        Macro macro;
        macro.load_script_text(text);
        assert(macro.execute_interpreter(bindings) ==
               MacroControlFlowResult::interpreter_returned);
        assert(c1::scripting::g_script_definition_count == 1);
        return c1::scripting::g_script_definition_entries[0].script_text;
    };
    c1::scripting::g_script_definition_count = 0;
    const char* coconut = "scrp 2 6 10 4,setv actv 1,tick 0,endm";
    const std::string repaired =
        "setv actv 0,doif carr eq 0,setv actv 1,endi,tick 0,endm";
    assert(inject(coconut) == repaired && scripts.questions == 0);
    assert(inject(coconut) == repaired && scripts.questions == 0);
    assert(inject("scrp 2 6 10 4,setv actv 1,tick 9,endm") ==
           "setv actv 1,tick 9,endm");
    assert(scripts.questions == 1);
    c1::scripting::g_script_definition_count = 0;
    std::printf("trace_probe case=cob_script_repair ok\n");
}

// `scrx` (ExecuteInterpreter 00420a1d) returns from the interpreter in the
// original, so a remover with several of them, sent as one macro, took out
// only the first script.  With row 112 the script goes on.  Either way `scrx`
// must not take a scheduled macro out of the scheduler, as `scrp` does.
void run_script_removal_probe() {
    NullRuntime runtime;
    RecordingScriptRemoval system;
    c1::scripting::MacroInterpreterBindings bindings;
    bindings.runtime = &runtime;
    bindings.diagnostics = &system;
    bindings.system = &system;

    Macro macro;
    macro.load_script_text(
        "inst,scrx 2 10 12 1,scrx 2 10 12 2,scrx 2 10 12 9,endm");
    c1::scripting::g_running_macros.push_back(&macro);
    macro.execute_interpreter(bindings);
    if (LC_FIX(112)) {
        assert(system.removed.size() == 3);
    } else {
        // One script a turn, still scheduled after each.
        for (std::size_t turn = 1; turn <= 3; ++turn) {
            assert(system.removed.size() == turn);
            assert(c1::scripting::g_running_macros.size() == 1);
            macro.execute_interpreter(bindings);
        }
    }
    assert(system.removed.size() == 3);
    assert(packed(system.removed[0]) == 0x020a0c01u);
    assert(packed(system.removed[1]) == 0x020a0c02u);
    assert(packed(system.removed[2]) == 0x020a0c09u);
    // `endm` ended the script: it has left the scheduler.
    assert(c1::scripting::g_running_macros.empty());
    std::printf("trace_probe case=script_removal ok\n");
}

} // namespace

int main() {
    run_dde_output_position_probe();
    run_script_classifier_key_probe();
    run_cob_script_repair_probe();
    run_script_removal_probe();
    run_drop_disappointment_save_load_probe();
    run_mate_synonym_dispatch_probe("mate,endm");
    run_mate_synonym_dispatch_probe("f**k,endm");
    run_endm_trace_probe();
    run_wait_trace_probe();
    run_anim_scheduler_boundary_probe();
    run_exception_trace_probe();
    run_scheduler_adapter_output_probe();
    run_scheduler_adapter_start_probe();
    run_counted_repeat_probe();
    return 0;
}
