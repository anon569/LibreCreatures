#include "world_in_use.hpp"
#include "windows_creature_hosts.hpp"
#include "windows_creature_transfer_host.hpp"
#include "windows_object_event_host.hpp"
#include "windows_pointer_tool_host.hpp"
#include "windows_macro_host.hpp"
#include "windows_shell.hpp"
#include "windows_error_dialog.hpp"
#include "windows_embedded_kit_host.hpp"

#include "../brain/lobe.hpp"
#include "../brain/brain_recorder.hpp"
#include "../common/compat.hpp"
#include "../common/lab_trace.hpp"
#include "../scripting/macro_holder.hpp"
#include "../scripting/stock_script_fixes.hpp"
#include "../scripting/tables.hpp"
#include "../display/bitmap.hpp"
#include "../world/viewport.hpp"
#include "../archive/funeral_kit.hpp"
#include "../creatures/egg.hpp"
#include "../display/frame_dump.hpp"
#include "../display/spinning_top.hpp"
#include "sdl_world_view.hpp"

#include "../creatures/body.hpp"
#include "../creatures/skeleton.hpp"
#include "../objects/compound_object.hpp"
#include "../objects/object_handle.hpp"
#include "../creatures/load_dump.hpp"
#include "../creatures/creature_field_dump.hpp"
#include "../objects/object_field_dump.hpp"
#include "../objects/stock_object_fixes.hpp"
#include "../creatures/load_dump_classes.hpp"
#include "../creatures/load_dump_lc.hpp"
#include "../brain/lobe_field_dump.hpp"

#include <intrin.h>
#include <limits>
#include <map>
#include <stdexcept>
#include <optional>
#include <cstdio>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <unordered_set>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace creatures1::platform {

// The world test hook's hand: with C1_HEADLESS_HAND="<x> <y>" or a script
// line "hand <x> <y>", the pointer's world position is this point and not
// the mouse.
namespace {
bool g_headless_hand_set = false;
int g_headless_hand_x = 0;
int g_headless_hand_y = 0;
bool headless_hand_set() { return g_headless_hand_set; }
int headless_hand_x() { return g_headless_hand_x; }
int headless_hand_y() { return g_headless_hand_y; }
void set_headless_hand(const char* text) {
    int x = 0;
    int y = 0;
    if (text != nullptr && std::sscanf(text, "%d %d", &x, &y) == 2) {
        g_headless_hand_set = true;
        g_headless_hand_x = x;
        g_headless_hand_y = y;
    }
}
} // namespace

namespace {

class WindowsDibOutputFile final : public creatures1::display::DibOutputFile {
public:
    explicit WindowsDibOutputFile(std::FILE* file) : file_(file) {}
    ~WindowsDibOutputFile() override {
        if (file_ != nullptr) {
            std::fclose(file_);
        }
    }

    void write(const std::uint8_t* bytes, std::size_t byte_count) override {
        if (file_ != nullptr) {
            (void)std::fwrite(bytes, 1, byte_count, file_);
        }
    }

    void close() override {
        if (file_ != nullptr) {
            std::fclose(file_);
            file_ = nullptr;
        }
    }

private:
    std::FILE* file_ = nullptr;
};

class WindowsDibFileSystem final : public creatures1::display::DibFileSystem {
public:
    std::unique_ptr<creatures1::display::DibOutputFile> open_for_write(
        std::string_view path) override {
        const std::string native_path(path);
        std::FILE* file = std::fopen(native_path.c_str(), "wb");
        if (file == nullptr) {
            return nullptr;
        }
        return std::make_unique<WindowsDibOutputFile>(file);
    }

    void report_open_failure(std::string_view path) override {
        C1DebugConsoleDialog* console = active_debug_console();
        if (console != nullptr) {
            const std::string native_path(path);
            creatures1::common::debug_log(
                *console, 0x2,
                "DDE pict: could not open output path %s\n",
                native_path.c_str());
        }
    }
};

// The last save failure's file and reason, for the "could not save" box.
std::string g_last_world_save_failure;

void log_world_save_failure(const char* path, const char* reason) {
    g_last_world_save_failure =
        std::string("File: ") + (path == nullptr ? "(none)" : path) +
        "\nReason: " + (reason == nullptr ? "(unknown)" : reason);
    // Save failures belong in the game's existing "Log information" debug
    // console.  Do not create a parallel file here: the console owns the
    // native filtering, retention and optional "To Log.txt" mirror path.
    C1DebugConsoleDialog* console = active_debug_console();
    if (console != nullptr) {
        creatures1::common::debug_log(
            *console, 0x2000,
            "World save failed: path=%s reason=%s\n",
            path == nullptr ? "(null)" : path,
            reason == nullptr ? "(unknown)" : reason);
    }
}

std::runtime_error annotate_archive_failure(std::string_view phase,
                                            std::size_t index,
                                            std::size_t offset,
                                            const std::exception& error) {
    return std::runtime_error(
        "C1 archive save " + std::string(phase) + " index=" +
        std::to_string(index) + " offset=" + std::to_string(offset) +
        ": " + error.what());
}

std::runtime_error annotate_archive_failure(std::string_view phase,
                                            std::size_t index,
                                            std::size_t offset,
                                            const char* message) {
    return std::runtime_error(
        "C1 archive save " + std::string(phase) + " index=" +
        std::to_string(index) + " offset=" + std::to_string(offset) +
        ": " + (message == nullptr ? "MFC archive exception" : message));
}

// Opt-in step probe.  Travel in C1 comes from exactly one comparison in
// Skeleton::UpdateAnchorAndBounds @0043b950: when the swinging leg's endpoint
// passes below movement_bounds.max_y the down foot switches to that leg and
// the body re-anchors there.  If that never holds, the creature cycles poses
// on the spot.  Log both sides of it, plus the bounds state that produces the
// floor, so an unreachable pose, a wrong floor and a stalled macro are
// distinguishable from one run.  Enable with C1_TRACE_CREATURE=<moniker hex>.
// Opt-in world-tick timing.  Enabled by C1_TRACE_TICK=1, or by a file named
// "trace_tick" in the world folder (the lab launches with its environment
// fixed, so a flag file is the switch it can reach).  For each tick it records
// the time since the previous tick began, the tick's own duration, and how
// much of that went on drawing -- the dirty-rectangle flush plus any present
// a scroll triggers inside the tick.  Every 110 ticks (about ten seconds) it
// appends one summary line to Creatures.tick.log.  Off, it costs one branch.
class TickProfiler {
public:
    static TickProfiler& instance() {
        static TickProfiler profiler;
        return profiler;
    }
    bool enabled() const { return enabled_; }

    void begin_tick() {
        const double now = now_ms();
        if (last_tick_start_ms_ > 0.0) {
            intervals_ms_.push_back(now - last_tick_start_ms_);
        }
        last_tick_start_ms_ = now;
        tick_start_ms_ = now;
        tick_draw_ms_ = 0.0;
        in_tick_ = true;
    }
    void end_tick() {
        const double duration = now_ms() - tick_start_ms_;
        in_tick_ = false;
        ticks_ms_.push_back(duration);
        draws_ms_.push_back(tick_draw_ms_);
        if (ticks_ms_.size() >= kWindow) {
            write_summary();
        }
    }
    void begin_draw() {
        if (draw_depth_++ == 0) {
            draw_start_ms_ = now_ms();
        }
    }
    void end_draw() {
        if (--draw_depth_ == 0 && in_tick_) {
            tick_draw_ms_ += now_ms() - draw_start_ms_;
        }
    }

private:
    static constexpr std::size_t kWindow = 110;

    TickProfiler() {
        const char* setting = std::getenv("C1_TRACE_TICK");
        enabled_ = (setting != nullptr && std::strcmp(setting, "0") != 0 &&
                    std::strcmp(setting, "off") != 0);
        if (!enabled_) {
            if (FILE* flag = std::fopen("trace_tick", "r")) {
                enabled_ = true;
                std::fclose(flag);
            }
        }
        LARGE_INTEGER frequency{};
        QueryPerformanceFrequency(&frequency);
        ms_per_count_ = 1000.0 / static_cast<double>(frequency.QuadPart);
    }
    double now_ms() const {
        LARGE_INTEGER counter{};
        QueryPerformanceCounter(&counter);
        return static_cast<double>(counter.QuadPart) * ms_per_count_;
    }
    static double percentile(std::vector<double> values, double fraction) {
        if (values.empty()) {
            return 0.0;
        }
        std::sort(values.begin(), values.end());
        const std::size_t index = static_cast<std::size_t>(
            fraction * static_cast<double>(values.size() - 1) + 0.5);
        return values[index];
    }
    static double mean(const std::vector<double>& values) {
        double total = 0.0;
        for (double value : values) {
            total += value;
        }
        return values.empty() ? 0.0 : total / static_cast<double>(values.size());
    }
    void write_summary() {
        if (FILE* log = std::fopen("Creatures.tick.log", "a")) {
            const double tick_mean = mean(ticks_ms_);
            std::fprintf(log,
                "ticks=%zu interval_ms mean=%.2f p5=%.2f p95=%.2f max=%.2f | "
                "tick_ms mean=%.2f p50=%.2f p95=%.2f max=%.2f | "
                "draw_ms mean=%.2f p95=%.2f max=%.2f | "
                "sim_ms mean=%.2f | busy=%.1f%%\n",
                ticks_ms_.size(), mean(intervals_ms_),
                percentile(intervals_ms_, 0.05), percentile(intervals_ms_, 0.95),
                percentile(intervals_ms_, 1.0),
                tick_mean, percentile(ticks_ms_, 0.5),
                percentile(ticks_ms_, 0.95), percentile(ticks_ms_, 1.0),
                mean(draws_ms_), percentile(draws_ms_, 0.95),
                percentile(draws_ms_, 1.0),
                tick_mean - mean(draws_ms_),
                100.0 * tick_mean / 90.0);
            std::fclose(log);
        }
        intervals_ms_.clear();
        ticks_ms_.clear();
        draws_ms_.clear();
    }

    bool enabled_ = false;
    bool in_tick_ = false;
    int draw_depth_ = 0;
    double ms_per_count_ = 0.0;
    double last_tick_start_ms_ = 0.0;
    double tick_start_ms_ = 0.0;
    double tick_draw_ms_ = 0.0;
    double draw_start_ms_ = 0.0;
    std::vector<double> intervals_ms_;
    std::vector<double> ticks_ms_;
    std::vector<double> draws_ms_;
};

struct TickDrawScope {
    TickDrawScope() {
        if (TickProfiler::instance().enabled()) {
            TickProfiler::instance().begin_draw();
            active = true;
        }
    }
    ~TickDrawScope() {
        if (active) {
            TickProfiler::instance().end_draw();
        }
    }
    bool active = false;
};

bool creature_trace_disabled() {
    // Disabled by default; set C1_TRACE_CREATURE to a moniker (or "*") to opt in.
    static const char* setting = std::getenv("C1_TRACE_CREATURE");
    return setting == nullptr || setting[0] == '\0' ||
           std::strcmp(setting, "0") == 0 || std::strcmp(setting, "off") == 0;
}

void log_creature_step_probe(const creatures1::creatures::Creature& creature,
                             std::uint32_t world_tick) {
    if (creature_trace_disabled()) {
        return;
    }
    static const char* trace_moniker = std::getenv("C1_TRACE_CREATURE");
    const auto& motor = creature.skeleton();
    // Unset or "*" traces every creature.  A shared row budget lets creatures already
    // in the save consume the whole trace before a newborn ever ticks, which
    // is exactly why earlier log tails could not establish newborn state, so
    // budget each moniker separately.
    const bool trace_all = trace_moniker == nullptr || trace_moniker[0] == '*';
    if (!trace_all && motor.genome_source_filename !=
                          std::strtoul(trace_moniker, nullptr, 16)) {
        return;
    }

    constexpr std::size_t kTracedCreatureLimit = 16;
    constexpr std::size_t kRowsPerCreature = 4000;
    static std::uint32_t traced_monikers[kTracedCreatureLimit]{};
    static std::size_t traced_rows[kTracedCreatureLimit]{};
    static std::size_t traced_count = 0;

    std::size_t slot = 0;
    while (slot < traced_count &&
           traced_monikers[slot] != motor.genome_source_filename) {
        ++slot;
    }
    if (slot == traced_count) {
        if (traced_count == kTracedCreatureLimit) {
            return;
        }
        traced_monikers[slot] = motor.genome_source_filename;
        ++traced_count;
    }
    if (traced_rows[slot] >= kRowsPerCreature) {
        return;
    }
    ++traced_rows[slot];

    const auto bounds = motor.movement_bounds();
    // UpdateAnchorAndBounds indexes the opposite leg as (down_foot == left) + 1.
    const std::size_t opposite =
        static_cast<std::size_t>(
            motor.down_foot == creatures1::creatures::DownFoot::left) + 1;
    const bool step_predicate = bounds.max_y < motor.limb_chain_end_y[opposite];

    // Brain summary: lobe count, total neurons, how many neurons have any
    // activation/firing anywhere, and the strongest decision-lobe (lobe 6)
    // firing.  "No brain activity" and "decision lobe never fires" are then
    // visible without a kit.
    unsigned lobe_count = 0, neuron_total = 0, active_neurons = 0,
             firing_neurons = 0, decision_neurons = 0, decision_best = 0,
             decision_best_index = 0;
    if (const auto* brain = creature.brain()) {
        lobe_count = brain->lobe_count();
        for (std::uint32_t l = 0; l < lobe_count; ++l) {
            const auto& lobe = brain->lobe(l);
            const std::uint32_t n = lobe.neuron_count_value();
            neuron_total += n;
            for (std::uint32_t i = 0; i < n; ++i) {
                const auto& neuron = lobe.neuron(i);
                active_neurons += neuron.activation != 0 ? 1u : 0u;
                firing_neurons += neuron.firing_strength != 0 ? 1u : 0u;
                if (l == 6 && neuron.firing_strength > decision_best) {
                    decision_best = neuron.firing_strength;
                    decision_best_index = i;
                }
            }
            if (l == 6) {
                decision_neurons = n;
            }
        }
    }

    // Per-lobe active/firing counts and the non-zero chemical count, so a
    // dead input (no drives, no perception) is identifiable by lobe.
    char per_lobe[360] = {};
    std::size_t per_lobe_len = 0;
    unsigned nonzero_chemicals = 0;
    if (const auto* brain = creature.brain()) {
        for (std::uint32_t l = 0; l < brain->lobe_count() && l < 12; ++l) {
            const auto& lobe = brain->lobe(l);
            unsigned a = 0, f = 0;
            for (std::uint32_t i = 0; i < lobe.neuron_count_value(); ++i) {
                a += lobe.neuron(i).activation != 0 ? 1u : 0u;
                f += lobe.neuron(i).firing_strength != 0 ? 1u : 0u;
            }
            // d = dendrites with a live target, w = those with non-zero
            // current weight.  A fresh genome-built brain and a
            // save-loaded one should both have wiring here.
            unsigned d = 0, w = 0, t = 0;
            for (std::uint32_t i = 0; i < lobe.neuron_count_value(); ++i) {
                const auto& neuron = lobe.neuron(i);
                const std::pair<const creatures1::brain::Dendrite*,
                                unsigned> groups[2] = {
                    {neuron.type0_dendrites,
                     neuron.type0_dendrite_count},
                    {neuron.type1_dendrites,
                     neuron.type1_dendrite_count}};
                for (const auto& group : groups) {
                    for (unsigned c = 0; group.first != nullptr &&
                                         c < group.second; ++c) {
                        d += group.first[c].source != nullptr ? 1u : 0u;
                        w += group.first[c].ltw;
                        t += group.first[c].stw;
                    }
                }
            }
            int wrote = std::snprintf(per_lobe + per_lobe_len,
                                      sizeof(per_lobe) - per_lobe_len,
                                      "%s%u:%u/%u/d%u/b%u/t%u",
                                      l == 0 ? "" : ",", l, a, f, d, w, t);
            if (wrote > 0) {
                per_lobe_len += static_cast<std::size_t>(wrote);
            }
        }
    }
    if (const auto* chemistry = creature.biochemistry()) {
        for (const auto& chemical : chemistry->chemical_states()) {
            nonzero_chemicals += chemical.concentration != 0 ? 1u : 0u;
        }
    }

    // Once per creature: dump the leg chains (limb order, sprite image base,
    // per-view start/end anchors) so left/right geometry can be compared.
    if (traced_rows[slot] == 1) {
        if (FILE* limbs = std::fopen("Creatures.limbs.log", "a")) {
            for (std::size_t chain = 1; chain <= 2; ++chain) {
                std::size_t depth = 0;
                for (const auto* limb = motor.limb_chain_heads[chain];
                     limb != nullptr; limb = limb->next_in_chain, ++depth) {
                    std::fprintf(limbs,
                                 "moniker=%08x chain=%zu depth=%zu limb=%p "
                                 "image_base=%u views(ax,ay,bx,by)=",
                                 motor.genome_source_filename, chain, depth,
                                 static_cast<const void*>(limb),
                                 static_cast<unsigned>(limb->image_index_base()));
                    const auto& t = limb->attachment_table;
                    for (std::size_t v = 0; v < 10; ++v) {
                        std::fprintf(limbs, "%u,%u,%u,%u ", t.anchor_a_x[v],
                                     t.anchor_a_y[v], t.anchor_b_x[v],
                                     t.anchor_b_y[v]);
                    }
                    std::fprintf(limbs, "\n");
                }
            }
            if (motor.body != nullptr) {
                const auto& j = motor.body->attachment_table;
                for (std::size_t chain = 1; chain <= 2; ++chain) {
                    std::fprintf(limbs, "moniker=%08x body_join chain=%zu (x,y)=",
                                 motor.genome_source_filename, chain);
                    for (std::size_t v = 0; v < 10; ++v) {
                        std::fprintf(limbs, "%u,%u ", j.join_x[chain][v],
                                     j.join_y[chain][v]);
                    }
                    std::fprintf(limbs, "\n");
                }
            }
            std::fclose(limbs);
        }
    }

    // Once per creature: dump each lobe's connection rules so the rule
    // programs driving dendrite growth/decay can be read directly.
    if (traced_rows[slot] == 1) {
        if (const auto* brain = creature.brain()) {
            if (FILE* rules = std::fopen("Creatures.rules.log", "a")) {
                for (std::uint32_t l = 0; l < brain->lobe_count(); ++l) {
                    const auto& lobe = brain->lobe(l);
                    for (std::size_t r = 0; r < 2; ++r) {
                        const auto& rule = lobe.dendrite_type(r);
                        auto tokens = [&](const creatures1::brain::SVRule& e) {
                            static char buf[64];
                            std::size_t n = 0;
                            for (auto t : e.tokens) {
                                n += static_cast<std::size_t>(std::snprintf(
                                    buf + n, sizeof(buf) - n, "%u.", t));
                            }
                            return buf;
                        };
                        std::fprintf(rules,
                            "moniker=%08x lobe=%u rule=%zu target=%u mode=%u "
                            "count=%u-%u base=%u-%u dstate=%u-%u "
                            "cwdecay=%u twconv=%u bstep=%u grow_int=%u ",
                            motor.genome_source_filename, l, r,
                            rule.source_lobe,
                            static_cast<unsigned>(rule.migration),
                            rule.min_dendrites, rule.max_dendrites,
                            rule.min_ltw, rule.max_ltw,
                            rule.min_strength, rule.max_strength,
                            rule.relax_suscept,
                            rule.relax_stw,
                            rule.ltw_gain_rate,
                            rule.gain_rate);
                        std::fprintf(rules, "grow=%s ", tokens(rule.gain_svrule));
                        std::fprintf(rules, "decay_int=%u decay=%s ",
                                     rule.lose_rate,
                                     tokens(rule.lose_svrule));
                        std::fprintf(rules, "cw=%s ", tokens(rule.suscept_svrule));
                        std::fprintf(rules, "tw=%s\n", tokens(rule.reinforce_svrule));
                    }
                }
                std::fclose(rules);
            }
        }
    }

    if (FILE* log = std::fopen("Creatures.motor.log", "a")) {
        std::fprintf(
            log,
            "tick=%u moniker=%08x lobe_af=%s chems=%u "
            "action=%u lobes=%u neurons=%u active=%u "
            "firing=%u decision=%u best=%u@%u dream=%u instincts=%u "
            "stage=%u alive=%d mode=%u flags=%02x "
            "bounds=%d,%d,%d,%d foot=%d,%d down=%d opposite=%zu "
            "legs=%d,%d;%d,%d step=%d pose=%.15s target=%.15s "
            "cursor=%zu anim=%.32s link=%p body=%d\n",
            world_tick, motor.genome_source_filename, per_lobe,
            nonzero_chemicals,
            creature.selected_action_id(), lobe_count, neuron_total,
            active_neurons, firing_neurons, decision_neurons, decision_best,
            decision_best_index,
            creature.instinct_runtime_state().dream_countdown,
            static_cast<unsigned>(
                creature.instinct_runtime_state().instinct_count),
            static_cast<unsigned>(creature.genome_life_stage()),
            creature.death_state() == 0 ? 1 : 0,
            static_cast<unsigned>(motor.bounds_mode()),
            motor.script_bounds_flags(), bounds.min_x, bounds.min_y,
            bounds.max_x, bounds.max_y, motor.down_foot_x, motor.down_foot_y,
            static_cast<int>(motor.down_foot), opposite,
            motor.limb_chain_end_x[1], motor.limb_chain_end_y[1],
            motor.limb_chain_end_x[2], motor.limb_chain_end_y[2],
            step_predicate ? 1 : 0, motor.current_pose.characters.data(),
            motor.target_pose.characters.data(), motor.animation_cursor,
            motor.animation_sequence.data(),
            static_cast<const void*>(motor.motion_link),
            motor.body == nullptr ? 0 : motor.body->world_x());
        std::fclose(log);
    }
}

// Skeleton's move helpers report their old and new sprite rectangles through
// this host; the document forwards both to the renderer's dirty queue.
class SkeletonMoveRedraw final : public creatures1::creatures::SkeletonWorldHost {
public:
    explicit SkeletonMoveRedraw(C1WindowsDocument& document)
        : document_(document) {}

    void move_by(creatures1::creatures::Skeleton& skeleton, int delta_x,
                 int delta_y) override {
        skeleton.translate_by(delta_x, delta_y);
    }
    void queue_dirty_world_rect(
        const creatures1::world::WorldRect& bounds) override {
        document_.queue_renderer_dirty_world_rect(bounds);
    }

private:
    C1WindowsDocument& document_;
};

} // namespace


// SFCDoc::CreateObject @ 004301f0 reads Mute and InformativeMenu (each with a
// zero default written back when absent) as the document is constructed, so
// both a new world and an opened one honour them.  The port only read
// InformativeMenu, and only on the new-document path, so a world opened at
// startup -- which is what the launcher does -- ignored both settings.
// Document::create @ application/document.cpp is the full translation of that
// constructor but has no caller yet: it also takes an OLE lock whose release
// (Document::destroy) is likewise unwired, so only the settings half is used
// here.
void C1WindowsDocument::construct_semantic_document() {
    if (semantic_document_ == nullptr) {
        semantic_document_ =
            std::make_unique<creatures1::application::Document>();
        // The MFC document is constructed at the framework boundary rather
        // than through Document::create, so seed the autosave clock here.
        // Otherwise the first world timer callback attempts a save immediately
        // after opening the world.
        semantic_document_->last_autosave_time_ms = current_time_ms();
    }
    std::uint32_t value = 0;
    if (read_view_setting("Mute", value, 0)) {
        semantic_document_->mute_setting = value != 0;
    } else {
        write_view_setting("Mute", 0);
        semantic_document_->mute_setting = false;
    }
    if (read_view_setting("InformativeMenu", value, 0)) {
        semantic_document_->informative_menu_setting = value != 0;
    } else {
        write_view_setting("InformativeMenu", 0);
        semantic_document_->informative_menu_setting = false;
    }
    // LibreCreatures: lobes on the extended brain grid (see
    // brain::set_extended_brain_grid).  Off unless set.
    creatures1::brain::set_extended_brain_grid(
        read_view_setting("ExtendedBrainGrid", value, 0) && value != 0);
}

BOOL C1WindowsDocument::OnOpenDocument(LPCTSTR path) {
    image_tiers_.clear();
    forget_made_sprites();
    forget_sdl_textures();
    if (path == nullptr) {
        return FALSE;
    }
    const CStringA native_path(path);
    // Not native: a world open in another copy of the game is not opened
    // here too (world_in_use.hpp); this world stays.
    if (!claim_world(native_path.GetString())) {
        report_world_in_use(native_path.GetString());
        return FALSE;
    }
    construct_semantic_document();
    if (!semantic_document_->open_document(
            *this, std::string_view(native_path.GetString(),
                                    native_path.GetLength()))) {
        creatures1::common::lab_trace(creatures1::common::LabTrace::lifecycle,
                                      "world open failed path=%s",
                                      native_path.GetString());
        return FALSE;
    }
    creatures1::common::lab_trace(
        creatures1::common::LabTrace::lifecycle,
        "world opened path=%s creatures=%u objects=%u native_rows=%s",
        native_path.GetString(), static_cast<unsigned>(creature_count()),
        static_cast<unsigned>(non_scenery_object_count()),
        creatures1::common::compat_summary().c_str());
    bind_event_bar();
    redraw_loaded_bubble_text();
    SetModifiedFlag(FALSE);
    return TRUE;
}

// A bubble's words are drawn into a per-entity overlay (not native; see
// Bubble::set_text), which a world file does not hold: Bubble::Serialize
// restores only the 25-byte text.  Draw each loaded bubble's text again, so
// a bubble saved on screen comes back with its words.  The file format is
// unchanged.
void C1WindowsDocument::redraw_loaded_bubble_text() {
    for (std::size_t index = 0; index < non_scenery_object_count(); ++index) {
        auto* bubble = dynamic_cast<creatures1::objects::Bubble*>(
            non_scenery_object_at(index));
        if (bubble == nullptr || bubble->text_buffer[0] == '\0') {
            continue;
        }
        const std::string text(bubble->text_buffer.data());
        bubble->set_text(text, *this);
    }
}

// The event bar reaches the world through this document (its click handler,
// for one, does nothing without it).  Native reads the global SFCDoc; here
// the document binds itself whenever it becomes the world, new or opened.
// Opening a saved world only ever unbound it (DeleteContents runs first), so
// clicking an event-bar entry did nothing -- not even a dead creature's,
// which is how the Funeral Kit learns of deaths.  AfxGetMainWnd is not yet
// set during start-up; active_main_frame is (see has_main_frame).
void C1WindowsDocument::bind_event_bar() {
    C1MainFrame* frame = active_main_frame();
    if (frame != nullptr) {
        frame->bind_event_bar_document(this);
        frame->refresh_event_bar_status(*this);
    }
}

BOOL C1WindowsDocument::OnSaveDocument(LPCTSTR path) {
    if (path == nullptr || semantic_document_ == nullptr) {
        log_world_save_failure(nullptr, "missing path or document");
        return FALSE;
    }
    const CStringA native_path(path);
    try {
        const bool saved = semantic_document_->save(
            *this, std::string_view(native_path.GetString(),
                                    native_path.GetLength()));
        creatures1::common::lab_trace(creatures1::common::LabTrace::lifecycle,
                                      "world save path=%s -> %s",
                                      native_path.GetString(),
                                      saved ? "ok" : "failed");
        return saved ? TRUE : FALSE;
    } catch (const std::exception& error) {
        log_world_save_failure(native_path.GetString(), error.what());
        return FALSE;
    } catch (CException* error) {
        char message[512] = {};
        if (error != nullptr) {
            error->GetErrorMessage(message, sizeof(message));
            error->Delete();
        }
        log_world_save_failure(
            native_path.GetString(),
            message[0] == '\0' ? "MFC archive exception" : message);
        return FALSE;
    } catch (...) {
        log_world_save_failure(native_path.GetString(), "unknown exception");
        return FALSE;
    }
}

// Not native: a save MFC could not complete (the file locked, the disk full,
// access denied) is reported in the game's own error report -- the reason in
// text the player can select and copy -- not MFC's plain box.  That box also
// vanished when it came up as the game closed (see show_error_report).
// Loading keeps MFC's report.
void C1WindowsDocument::ReportSaveLoadException(LPCTSTR path, CException* error,
                                                BOOL saving, UINT default_prompt) {
    if (!saving) {
        CDocument::ReportSaveLoadException(path, error, saving, default_prompt);
        return;
    }
    // A failure in our own serializer has already recorded its reason
    // (Serialize); MFC's generic archive message would hide it.
    if (!save_reason_recorded_) {
        char message[512] = {};
        if (error != nullptr) {
            error->GetErrorMessage(message, sizeof(message));
        }
        log_world_save_failure(path == nullptr ? nullptr : CStringA(path).GetString(),
                               message[0] == '\0' ? "the file could not be written"
                                                   : message);
        save_reason_recorded_ = true;
    }
    report_save_failure();
}

BOOL C1WindowsDocument::OnNewDocument() {
    image_tiers_.clear();
    forget_made_sprites();
    forget_sdl_textures();
    // A new world is not backed by the previously opened save directory.
    // Clear this before MFC drains the old document so the next resource-host
    // construction cannot retain the old world's Images/Genetics tree.
    save_world_directory_.clear();
    save_image_directory_.clear();
    if (!CDocument::OnNewDocument()) {
        return FALSE;
    }

    construct_semantic_document();
    if (!semantic_document_->on_new_document(*this)) {
        semantic_document_.reset();
        return FALSE;
    }
    rebuild_creature_selection_menu();
    bind_event_bar();
    SetModifiedFlag(FALSE);
    return TRUE;
}

void C1WindowsDocument::DeleteContents() {
    if (semantic_document_ == nullptr) {
        CDocument::DeleteContents();
        return;
    }
    semantic_document_->delete_contents(*this);
}

void C1WindowsDocument::OnCloseDocument() {
    if (semantic_document_ == nullptr) {
        CDocument::OnCloseDocument();
        return;
    }
    semantic_document_->close(*this);
}

void C1WindowsDocument::set_full_redraw_pending(bool pending) {
    if (renderer_ != nullptr) {
        renderer_->set_full_redraw_pending(pending);
    }
}

void C1WindowsDocument::reload_spinning_top() {
    sprite_files_.clear();
    if (world_runtime_ != nullptr) {
        for (std::size_t index = 0; index < world_runtime_->gallery_count();
             ++index) {
            creatures1::display::Gallery* gallery =
                world_runtime_->gallery_at(index);
            if (gallery == nullptr || gallery->images == nullptr ||
                !creatures1::display::is_spinning_top_file(
                    creatures1::display::sprite_file_name(
                        gallery->sprite_file_id))) {
                continue;
            }
            world_runtime_->forget_retired_galleries(gallery->sprite_file_id);
            for (std::uint32_t image = 0; image < gallery->image_count; ++image) {
                gallery->images[image].forget_file_pixels(pixel_cache_);
            }
        }
    }
    set_full_redraw_pending(true);
}

bool C1WindowsDocument::open_framework_document( creatures1::application::Document& /*document*/, std::string_view path) {
    // A saved world's generated creature sprites live beside its archive in
    // <save directory>/Images.  The original secondary resource directory
    // normally points there, but saves copied from another installation do
    // not update the process-wide registry path.  Remember the archive-local
    // fallback before MFC reads the archive; pixel data is intentionally
    // loaded lazily later by Image::get_pixel_data.
    save_world_directory_.clear();
    save_image_directory_.clear();
    const std::size_t separator = path.find_last_of("/\\");
    if (separator != std::string_view::npos) {
        save_world_directory_.assign(path.substr(0, separator + 1));
    }
    if (!save_world_directory_.empty()) {
        save_image_directory_ = save_world_directory_ + "Images\\";
    }
    const CStringA native_path(std::string(path).c_str());
    framework_opening_ = true;
    try {
        const BOOL result = CDocument::OnOpenDocument(native_path);
        framework_opening_ = false;
        if (result != FALSE) {
            repair_world_data();
        }
        return result != FALSE;
    } catch (...) {
        framework_opening_ = false;
        throw;
    }
}

void C1WindowsDocument::repair_world_data() {
    // LibreCreatures deviation: a fix to the shipped world data, made on
    // every load.  The stock World.sfc and Eden.sfc give Ocean Dome Sound
    // (2 8 15, the dome's invisible sound emitter) attr 64, without the
    // "creatures cannot see it" flag (16) that every other silent helper
    // has (the cave sounds, the empty objects: attr 80).  Filed as a vendor
    // and seen, it drew hungry norns into the dome, where it feeds no one
    // and the only way out is the lift.
    constexpr std::uint32_t kOceanDomeSound = 0x02080f00;
    constexpr std::uint8_t kInvisibleToCreatures = 0x10;
    for (std::size_t index = 0; index < object_count(); ++index) {
        creatures1::objects::Object* object = object_at(index);
        if (LC_FIX(26) && object != nullptr &&  // original-bugs.md row 26
            (object->classifier_base() & 0xffffff00u) == kOceanDomeSound &&
            !object->has_bounds_flag(kInvisibleToCreatures)) {
            // As CAOS `setv attr` sets it.
            object->set_bounds_flags_for_script(object->script_bounds_flags() |
                                                kInvisibleToCreatures);
        }
        // LibreCreatures deviation: the stock lemons draw on plane 0 and
        // can land out of sight behind scenery when let go of
        // (original-bugs.md row 97): objects/stock_object_fixes.cpp.
        if (object != nullptr) {
            creatures1::objects::repair_stock_lemon_drop_plane(*object);
        }
    }

    // LibreCreatures deviation: scripts of the stock world with CAOS mistakes
    // (original-bugs.md rows 69 to 72, 92 and 108), replaced only while their
    // text is exactly the shipped one: scripting/stock_script_fixes.cpp.
    // The drum (row 71) is saved active, and its script never cleared that;
    // a spinning top (row 108) may have been saved stuck.  Once the script is
    // patched, the object's active state is cleared too.
    for (const creatures1::scripting::StockScriptFix* fix :
         creatures1::scripting::repair_stock_scripts()) {
        if (fix->row != 71 && fix->row != 108) {
            continue;
        }
        const std::uint32_t classifier =
            (static_cast<std::uint32_t>(fix->family) << 24) |
            (static_cast<std::uint32_t>(fix->genus) << 16) |
            (static_cast<std::uint32_t>(fix->species) << 8);
        for (std::size_t index = 0; index < object_count(); ++index) {
            creatures1::objects::Object* object = object_at(index);
            if (object != nullptr &&
                (object->classifier_base() & 0xffffff00u) == classifier) {
                object->set_current_interaction_event_id_for_script(0);
            }
        }
    }

    // LibreCreatures deviation: an egg the stock Lay Egg script left without
    // its timer never grows or hatches (original-bugs.md row 98).  Give it
    // the timer that script gives a new egg.
    if (LC_FIX(98)) {
        for (std::size_t index = 0; index < object_count(); ++index) {
            creatures1::objects::Object* object = object_at(index);
            if (object == nullptr) {
                continue;
            }
            const auto& running = creatures1::scripting::g_running_macros;
            const bool runs_script = std::any_of(
                running.begin(), running.end(),
                [object](const creatures1::scripting::Macro* macro) {
                    return macro != nullptr &&
                           macro->object_context.script_owner == object;
                });
            if (creatures1::scripting::laid_egg_without_timer(
                    object->classifier_base(),
                    object->relative_image_index(0),
                    object->object_variable(2),
                    object->timer_countdown_for_script(), runs_script)) {
                object->set_timer_for_script(
                    creatures1::scripting::kLaidEggTimerTicks);
            }
        }
    }

    // LibreCreatures deviation: a creature that teleported in the original
    // game, or with row 105 off, is saved on the teleporter's plane.  Give it
    // its own back.
    if (LC_FIX(105)) {  // original-bugs.md row 105
        for (std::size_t index = 0; index < creature_count(); ++index) {
            auto* creature = dynamic_cast<creatures1::creatures::Creature*>(
                creature_at(index));
            if (creature != nullptr &&
                creature->skeleton().is_stranded_on_foreign_render_plane()) {
                creature->skeleton().restore_normal_render_plane();
            }
        }
    }
}

std::string C1WindowsDocument::world_directory() const {
    return secondary_resource_directory(kMainDirectoryIndex);
}

std::string C1WindowsDocument::secondary_resource_directory(
    std::size_t index) const {
    if (!save_world_directory_.empty()) {
        if (index == kMainDirectoryIndex) {
            return save_world_directory_;
        }
        if (index == kImageDirectoryIndex) {
            return save_image_directory_;
        }
        if (index == kGeneticsDirectoryIndex) {
            return save_world_directory_ + "Genetics\\";
        }
    }
    if (g_active_secondary_directories != nullptr &&
        index < g_active_secondary_directories->paths.size() &&
        !g_active_secondary_directories->paths[index].empty()) {
        return g_active_secondary_directories->paths[index];
    }
    return index < resource_paths_.size() ? resource_paths_[index]
                                          : std::string{};
}

creatures1::display::SpriteFileSearchPaths
C1WindowsDocument::sprite_file_search_paths() const {
    return {secondary_resource_directory(kImageDirectoryIndex),
            resource_paths_[kImageDirectoryIndex]};
}

void C1WindowsDocument::validate_creature_body_sprites(std::size_t index) {
    if (world_runtime_ == nullptr || index >= world_runtime_->creature_count()) {
        return;
    }
    auto* creature = dynamic_cast<creatures1::creatures::Creature*>(
        world_runtime_->creature_at(index));
    if (creature == nullptr) {
        return;
    }
    if (creature->skeleton().body_sprites_are_stale(
            secondary_resource_directory(kImageDirectoryIndex), *this)) {
        // OnOpenDocument @004309a0 checks every loaded creature, and a
        // creature whose sprite file disagrees with its gallery gets the file
        // written again from its genome.
        (void)rebuild_creature_body_sprites(*this, *creature);
    } else {
        // The file is reused as it is, so nothing rebuilt it this session;
        // its S32 tiers still need to know which body files it came from.
        describe_creature_body_tiers(*this, *creature);
    }
}

void C1WindowsDocument::refresh_temporary_world_backup() {
    const std::string secondary_root =
        secondary_resource_directory(kMainDirectoryIndex);
    const std::string secondary_images =
        secondary_resource_directory(kImageDirectoryIndex);
    if (world_runtime_ == nullptr || secondary_root.empty() ||
        secondary_images.empty()) {
        return;
    }
    std::vector<creatures1::archive::GenomeFilenameId> genomes;
    for (std::size_t index = 0; index < world_runtime_->creature_count();
         ++index) {
        auto* creature = dynamic_cast<creatures1::creatures::Creature*>(
            world_runtime_->creature_at(index));
        if (creature != nullptr) {
            genomes.push_back(creature->skeleton().genome_source_filename);
        }
    }
    creatures1::archive::refresh_temporary_world_backup(
        native_backup_files_,
        {secondary_root, secondary_images},
        {genomes.data(), genomes.size()});
}

void C1WindowsDocument::refresh_event_bar_object_display_panes() {
    C1MainFrame* frame = active_main_frame();
    if (frame != nullptr) {
        frame->refresh_event_bar_status(*this);
    }
}

void C1WindowsDocument::update_event_bar_status_panes() {
    refresh_event_bar_object_display_panes();
}

void C1WindowsDocument::update_main_window_title_for_selected_creature() {
    update_main_window_title();
}

std::uint32_t C1WindowsDocument::max_norns_setting() const {
    return g_active_app_state == nullptr
               ? 0
               : g_active_app_state->max_norns_setting;
}

bool C1WindowsDocument::read_max_norns_setting(std::uint32_t& value) {
    return read_view_setting("MaxNorns", value, 0);
}

void C1WindowsDocument::set_max_norns_setting(std::uint32_t value) {
    if (g_active_app_state != nullptr) {
        const_cast<creatures1::application::SfcAppState*>(
            g_active_app_state)->max_norns_setting = value;
    }
}

void C1WindowsDocument::write_max_norns_setting(std::uint32_t value) {
    write_view_setting("MaxNorns", value);
}

std::string C1WindowsDocument::body_sprite_path( std::string_view image_directory, std::uint32_t genome_filename) const {
    return std::string(image_directory) +
           creatures1::display::sprite_file_name(genome_filename);
}

bool C1WindowsDocument::read_sprite_header(std::string_view path, std::uint16_t& image_count, std::uint32_t& first_frame_offset, std::uint16_t& first_frame_width, std::uint16_t& first_frame_height) {
    std::unique_ptr<creatures1::application::ResourceReadFile> file =
        files_.open_for_read(path);
    if (file == nullptr) {
        return false;
    }
    std::array<std::uint8_t, 10> header{};
    if (!file->read_exact(header.data(), header.size())) {
        return false;
    }
    image_count = static_cast<std::uint16_t>(header[0]) |
                  static_cast<std::uint16_t>(header[1]) << 8U;
    first_frame_offset = static_cast<std::uint32_t>(header[2]) |
                         static_cast<std::uint32_t>(header[3]) << 8U |
                         static_cast<std::uint32_t>(header[4]) << 16U |
                         static_cast<std::uint32_t>(header[5]) << 24U;
    first_frame_width = static_cast<std::uint16_t>(header[6]) |
                        static_cast<std::uint16_t>(header[7]) << 8U;
    first_frame_height = static_cast<std::uint16_t>(header[8]) |
                         static_cast<std::uint16_t>(header[9]) << 8U;
    return true;
}

bool C1WindowsDocument::read_sprite_frame(std::string_view path, std::uint16_t frame_index, std::uint16_t& width, std::uint16_t& height, std::vector<std::uint8_t>& pixels) {
    std::unique_ptr<creatures1::application::ResourceReadFile> file =
        files_.open_for_read(path);
    if (file == nullptr) {
        return false;
    }
    std::array<std::uint8_t, 2> count{};
    std::array<std::uint8_t, 8> record{};
    if (!file->read_exact(count.data(), count.size()) ||
        frame_index >= (static_cast<std::uint16_t>(count[0]) |
                        static_cast<std::uint16_t>(count[1]) << 8U) ||
        !file->seek_from_beginning(2U + 8U * frame_index) ||
        !file->read_exact(record.data(), record.size())) {
        return false;
    }
    const std::uint32_t offset = static_cast<std::uint32_t>(record[0]) |
                                 static_cast<std::uint32_t>(record[1]) << 8U |
                                 static_cast<std::uint32_t>(record[2]) << 16U |
                                 static_cast<std::uint32_t>(record[3]) << 24U;
    width = static_cast<std::uint16_t>(record[4] | record[5] << 8U);
    height = static_cast<std::uint16_t>(record[6] | record[7] << 8U);
    pixels.assign(static_cast<std::size_t>(width) * height, 0);
    return file->seek_from_beginning(offset) &&
           (pixels.empty() || file->read_exact(pixels.data(), pixels.size()));
}

void C1WindowsDocument::persist_and_close_eye_view() {
    // The current maintained lane does not instantiate CEyeView. If a
    // future adapter creates one, the existing selection-cycle boundary
    // supplies the close operation here rather than silently dropping it.
    if (eye_view_exists()) {
        close_eye_view();
    }
}

std::uint32_t C1WindowsDocument::privilege_level() const {
    return g_active_app_state == nullptr
               ? 0
               : static_cast<std::uint32_t>(
                     g_active_app_state->privilege_level);
}

std::size_t C1WindowsDocument::world_object_count() const {
    return world_runtime_ == nullptr ? 0 : world_runtime_->world_object_count();
}

bool C1WindowsDocument::world_object_can_be_destroyed(std::size_t index) const {
    if (world_runtime_ == nullptr || index >= world_runtime_->world_object_count()) {
        return false;
    }
    auto* object = world_runtime_->world_object_at(index);
    return object != nullptr && object->can_be_destroyed(*this);
}

bool C1WindowsDocument::world_object_is_generated(std::size_t index) const {
    // SFCDoc::OnSaveDocument @ 00430f10 picks the generated objects out of the
    // deletion queue with `(classifier & 0xff000000) == 0x04000000` at
    // 00430fb1..00430fb9 -- classifier family 4, a creature.  A creature's
    // body sprites are built from its genome and written to
    // <genome moniker>.spr, so that file is a derived artifact belonging to
    // exactly one creature, and this queue only ever holds objects already on
    // their way out.
    if (world_runtime_ == nullptr ||
        index >= world_runtime_->world_object_count()) {
        return false;
    }
    const creatures1::objects::Object* object =
        world_runtime_->world_object_at(index);
    return object != nullptr &&
           (object->classifier_base() & 0xff000000u) == 0x04000000u;
}

void C1WindowsDocument::initialize_generated_object_runtime(std::size_t index) {
    // SFCDoc's save walk calls the object's vtable slot 16 on a generated
    // object before removing its sprite file and destroying it.  Slot 16 is
    // Object::initialize_runtime_state, and the document is already its host.
    if (world_runtime_ == nullptr ||
        index >= world_runtime_->world_object_count()) {
        throw std::out_of_range("C1 world-object registry index");
    }
    creatures1::objects::Object* object = world_runtime_->world_object_at(index);
    if (object == nullptr) {
        throw std::logic_error("C1 world-object registry contains null");
    }
    object->initialize_runtime_state(*this);
}

std::string C1WindowsDocument::generated_image_filename(std::size_t index) const {
    // The native reads the dword at object+0x50 and stamps it into a buffer
    // pre-seeded with "####.SPR".  Object is exactly eighty bytes, so +0x50 is
    // the first field of the derived record, which for a creature is
    // Skeleton::render_pose_state -- and its first field is
    // genome_source_filename.  body_sprite_path builds that same name, and it
    // is the one Skeleton::validate_body_sprites already reads the sprites
    // back from.
    if (world_runtime_ == nullptr ||
        index >= world_runtime_->world_object_count()) {
        return {};
    }
    creatures1::objects::Object* object =
        world_runtime_->world_object_at(index);
    if (object == nullptr) {
        return {};
    }
    const creatures1::creatures::Creature* creature =
        creature_for_object(*object);
    if (creature == nullptr) {
        return {};
    }
    return body_sprite_path(secondary_resource_directory(kImageDirectoryIndex),
                            creature->skeleton().genome_source_filename);
}

void C1WindowsDocument::remove_generated_image(std::string_view filename) {
    if (!filename.empty()) {
        native_backup_files_.remove_file(filename);
    }
}

void C1WindowsDocument::destroy_world_object(std::size_t index) {
    if (world_runtime_ == nullptr || index >= world_runtime_->world_object_count()) {
        throw std::out_of_range("C1 world-object registry index");
    }
    auto* object = world_runtime_->world_object_at(index);
    if (object == nullptr) {
        throw std::logic_error("C1 world-object registry contains null");
    }
    save_destroyed_object_ = object;
    world_runtime_->destroy_world_object(*object);
}

void C1WindowsDocument::remove_world_object(std::size_t index) {
    // SFCDoc::OnSaveDocument @ 00430f10 deletes the object and then removes
    // its slot by index.  In this port the destructors of compound objects,
    // vehicles, lifts and blackboards already take the object out of this
    // registry (unregister_from_object_registry), so by now the index may be
    // past the end, or hold the next object.  Remove the slot only while it
    // still holds the object just destroyed.
    const creatures1::objects::Object* destroyed = save_destroyed_object_;
    save_destroyed_object_ = nullptr;
    if (world_runtime_ == nullptr || index >= world_runtime_->world_object_count()) {
        return;
    }
    auto* object = world_runtime_->world_object_at(index);
    if (object != nullptr && object == destroyed) {
        world_runtime_->remove_world_object(*object);
    }
}

void C1WindowsDocument::reset_world_tick_count() {
    world_tick_count_ = 0;
    creatures1::common::lab_trace_set_world_tick(0);
}


void C1WindowsDocument::clear_favourite_place_names( creatures1::application::Document& /*document*/) {
    if (semantic_document_ != nullptr) {
        for (std::size_t index = 0;
             index < semantic_document_->favourite_place_count; ++index) {
            semantic_document_->favourite_places[index].name.clear();
        }
    }
}

void C1WindowsDocument::promote_temporary_world_backup() {
    const std::string secondary_root =
        secondary_resource_directory(kMainDirectoryIndex);
    if (!secondary_root.empty()) {
        creatures1::archive::promote_temporary_world_backup(
            native_backup_files_, secondary_root);
    }
}

void C1WindowsDocument::save_framework_document( creatures1::application::Document& /*document*/, std::string_view path) {
    const CStringA native_path(std::string(path).c_str());
    save_path_in_progress_ = native_path.GetString();
    save_reason_recorded_ = false;
    if (CDocument::OnSaveDocument(native_path) == FALSE) {
        // SFCDoc::OnSaveDocument calls the MFC hook and still returns success;
        // MFC owns the archive transaction and its user-facing failure path.
        // Keep that native boundary here so one failed archive cannot escape
        // into the world timer and immediately retry every tick.  The reason
        // Serialize or ReportSaveLoadException recorded is kept.
        if (!save_reason_recorded_) {
            log_world_save_failure(native_path.GetString(),
                                   "C1 MFC document save failed");
        }
    }
    save_reason_recorded_ = false;
}

std::size_t C1WindowsDocument::object_count() const {
    return world_runtime_ == nullptr ? 0 : world_runtime_->object_count();
}

creatures1::objects::Object* C1WindowsDocument::object_at(std::size_t index) const {
    if (world_runtime_ == nullptr || index >= world_runtime_->object_count()) {
        return nullptr;
    }
    return world_runtime_->object_at(index);
}

void C1WindowsDocument::report_invalid_index() const {
    throw std::out_of_range("C1 object lifetime registry index");
}

std::size_t C1WindowsDocument::running_macro_count() const {
    return creatures1::scripting::g_running_macros.size();
}

const creatures1::scripting::MacroObjectContext* C1WindowsDocument::running_macro_at( std::size_t index) const {
    if (index >= creatures1::scripting::g_running_macros.size() ||
        creatures1::scripting::g_running_macros[index] == nullptr) {
        return nullptr;
    }
    return &creatures1::scripting::g_running_macros[index]->object_context;
}

std::size_t C1WindowsDocument::immediate_event_count() const {
    return event_scheduler_.immediate_event_count();
}

const creatures1::objects::QueuedObjectEvent* C1WindowsDocument::immediate_event_at( std::size_t index) const {
    return event_scheduler_.immediate_event_at(index);
}

std::size_t C1WindowsDocument::delayed_event_count() const {
    return event_scheduler_.delayed_event_count();
}

const creatures1::objects::QueuedObjectEvent* C1WindowsDocument::delayed_event_at( std::size_t index) const {
    return event_scheduler_.delayed_event_at(index);
}

bool C1WindowsDocument::delayed_event_is_active( const creatures1::objects::QueuedObjectEvent& event) const {
    return event_scheduler_.delayed_event_is_active(event);
}

std::size_t C1WindowsDocument::queued_stimulus_count() const {
    return event_scheduler_.queued_stimulus_count();
}

const creatures1::objects::QueuedCreatureStimulus* C1WindowsDocument::queued_stimulus_at( std::size_t index) const {
    return event_scheduler_.queued_stimulus_at(index);
}

bool C1WindowsDocument::stimulus_targets_object( const creatures1::objects::QueuedCreatureStimulus& stimulus, const creatures1::objects::Object& object) const {
    const auto* creature = creature_for_object(object);
    return stimulus.source_object == &object ||
           (creature != nullptr && stimulus.target_creature == creature);
}

bool C1WindowsDocument::save_for_close( creatures1::application::Document& /*document*/) {
    // SFCDoc::OnCloseDocument @00430e90 calls OnSaveDocument through vtable
    // slot 0x88 with the stored world save path.  It does NOT go through
    // SaveModified: that returns success without writing when the modified
    // flag is clear, and nothing in the port ever sets it, so closing the
    // world silently discarded every change made while playing.
    // SFCDoc::OnCloseDocument passes the process-wide world-save storage
    // (g_world_save_path_storage), including USER-mode worlds opened through
    // OpenDocumentFile(nullptr), which have no CDocument path of their own.
    // GetPathName() is only a fallback for documents opened from a file.
    g_last_world_save_failure.clear();
    CString path;
    if (g_active_world_save_path != nullptr &&
        !g_active_world_save_path->empty()) {
        path = CString(g_active_world_save_path->c_str());
    } else {
        path = GetPathName();
    }
    if (path.IsEmpty()) {
        log_world_save_failure(nullptr, "the world has no save path");
        return false;
    }
    return OnSaveDocument(path) != FALSE;
}

void C1WindowsDocument::report_save_failure() {
    // Not native: the report says why, from the failure the save recorded,
    // in text the player can select or copy to pass on.
    show_error_report(AfxGetMainWnd(), "Creatures",
                      "Creatures could not save the world.",
                      g_last_world_save_failure.empty()
                          ? "No reason was recorded."
                          : g_last_world_save_failure);
}

void C1WindowsDocument::close_framework_document( creatures1::application::Document& /*document*/) {
    CDocument::OnCloseDocument();
}

std::size_t C1WindowsDocument::scenery_count() const {
    return world_runtime_ == nullptr ? 0 : world_runtime_->scenery_count();
}

creatures1::objects::Scenery* C1WindowsDocument::scenery_at(std::size_t index) const {
    return world_runtime_ == nullptr ? nullptr
                                      : world_runtime_->scenery_at(index);
}

void C1WindowsDocument::delete_first_non_scenery_object() {
    if (world_runtime_ != nullptr) {
        world_runtime_->destroy_first_non_scenery_object();
    }
}

void C1WindowsDocument::delete_first_scenery() {
    if (world_runtime_ != nullptr) {
        world_runtime_->destroy_first_scenery_object();
    }
}

bool C1WindowsDocument::map_loaded() const { return world_runtime_ != nullptr; }


void C1WindowsDocument::delete_map() {
    if (world_runtime_ != nullptr) {
        world_runtime_->reset_map_data();
    }
}

void C1WindowsDocument::clear_sprite_file_cache() { sprite_files_.clear(); }


void C1WindowsDocument::clear_charset_glyph_cache() {
    charset_ = {};
    image_cache_.reset_for_charset_load();
}

void C1WindowsDocument::destroy_limb(
    creatures1::creatures::LimbPart& limb) {
    delete &limb;
}

void C1WindowsDocument::stop_continuous_sound(int sound_handle) {
    if (sound_manager_available()) {
        sound_manager().stop_continuous_sound(
            static_cast<std::uint32_t>(sound_handle), false);
    }
}

void C1WindowsDocument::remove_from_renderable_set(
    creatures1::creatures::Skeleton& skeleton) {
    renderables().erase(skeleton);
}

void C1WindowsDocument::remove_from_renderable_set(
    creatures1::objects::CompoundObject& object) {
    renderables().erase(object);
}

void C1WindowsDocument::unregister_from_object_registry(
    creatures1::creatures::Skeleton& skeleton) {
    if (world_runtime_ == nullptr) {
        return;
    }
    for (std::size_t index = 0; index < world_runtime_->object_count();
         ++index) {
        if (world_runtime_->object_at(index) == &skeleton) {
            world_runtime_->remove_object_at(index);
            break;
        }
    }
    world_runtime_->remove_world_object(skeleton);
}

void C1WindowsDocument::unregister_from_object_registry(
    creatures1::objects::CompoundObject& object) {
    if (world_runtime_ == nullptr) {
        return;
    }
    for (std::size_t index = 0; index < world_runtime_->object_count();
         ++index) {
        if (world_runtime_->object_at(index) == &object) {
            world_runtime_->remove_object_at(index);
            break;
        }
    }
    world_runtime_->remove_world_object(object);
}

void C1WindowsDocument::release_gallery(
    creatures1::display::Gallery& gallery) {
    if (world_runtime_ != nullptr) {
        world_runtime_->release_gallery(gallery);
    }
}

void C1WindowsDocument::release_object_gallery(
    creatures1::display::Gallery& gallery) {
    // Called from ~SimpleObject and ~Scenery.  When a world is torn down the
    // gallery registry can already be empty; releasing then must be a no-op,
    // not a throw out of a destructor.
    if (world_runtime_ == nullptr) {
        return;
    }
    for (std::size_t index = 0; index < world_runtime_->gallery_count(); ++index) {
        if (world_runtime_->gallery_at(index) == &gallery) {
            world_runtime_->release_gallery(gallery);
            return;
        }
    }
}

std::size_t C1WindowsDocument::gallery_count() const {
    return world_runtime_ == nullptr ? 0 : world_runtime_->gallery_count();
}

void C1WindowsDocument::release_first_gallery() {
    if (world_runtime_ != nullptr && world_runtime_->gallery_count() != 0) {
        world_runtime_->release_gallery(*world_runtime_->gallery_at(0));
    }
}

void C1WindowsDocument::remove_running_macros() {
    creatures1::scripting::clear_running_macros();
}

void C1WindowsDocument::clear_script_definitions() {
    creatures1::scripting::initialize_script_definition_table();
}

void C1WindowsDocument::clear_object_registries() {
    if (world_runtime_ != nullptr) {
        world_runtime_->clear_entity_registry();
        world_runtime_->clear_object_registry();
    }
}

void C1WindowsDocument::clear_renderable_objects() {
    if (world_runtime_ != nullptr) {
        world_runtime_->clear_renderable_registry();
    }
}

void C1WindowsDocument::clear_document_selection() {
    selection_.clear();
    selected_creature_entry_ = nullptr;
}

void C1WindowsDocument::delete_framework_contents( creatures1::application::Document& /*document*/) {
    C1MainFrame* frame = DYNAMIC_DOWNCAST(
        C1MainFrame, AfxGetMainWnd());
    if (frame != nullptr) {
        frame->bind_event_bar_document(nullptr);
    }
    destroy_world_renderer();
    // The registry drain in delete_contents has already destroyed it.
    pointer_tool_ = nullptr;
    if (world_runtime_ != nullptr) {
        // Document::delete_contents has already drained the gallery
        // registry through release_first_gallery(), after destroying
        // the objects that hold gallery references.  Do not clear it a
        // second time here: the MFC framework hook only tears down the
        // remaining native runtime owner.
        world_runtime_.reset();
    }
    // C1ResourceHost owns the galleries and, more importantly, stores the
    // selected world's directory table by value.  Leaving it alive here
    // makes a subsequent Open/New document continue reading the old world's
    // Images and Genetics paths.  The old gallery registry has already been
    // drained above, so these hosts are now safe to rebuild for the next
    // document.
    resources_.reset();
    creature_resources_.reset();
    palette_files_.reset();
    palette_platform_.reset();
    event_scheduler_ = {};
    if (framework_opening_) {
        world_runtime_ = std::make_unique<creatures1::world::WorldRuntime>();
        creatures1::scripting::initialize_script_definition_table();
    } else {
        semantic_document_.reset();
    }
    world_update_timer_interval_ms_ = 0;
    world_tick_count_ = 0;
    creatures1::common::lab_trace_set_world_tick(0);
    world_update_in_progress_ = false;
    creature_update_cohort_ = 0;
    ambient_sound_cooldown_ticks_ = 0;
    manual_navigation_safe_frame_count_ = 0;
    world_tick_phase_ = 0;
    pending_text_input_.clear();
    clear_text_input_buffer();
    reset_text_input_configuration();
    edit_object_ = nullptr;
    viewport_navigation_disabled_ = false;
    manual_navigation_pending_ = false;
    CDocument::DeleteContents();
}

const creatures1::application::Document* C1WindowsDocument::semantic_document() const {
    return semantic_document_.get();
}

creatures1::application::Document* C1WindowsDocument::semantic_document_mutable() {
    return semantic_document_.get();
}

std::size_t C1WindowsDocument::creature_count() const {
    return world_runtime_ == nullptr ? 0 : world_runtime_->creature_count();
}

creatures1::creatures::CreatureSelectionEntry* C1WindowsDocument::creature_at( std::size_t index) const {
    return world_runtime_ == nullptr ? nullptr
                                      : world_runtime_->creature_at(index);
}

bool C1WindowsDocument::remove_at(std::size_t index) {
    if (world_runtime_ == nullptr || index >= creature_count()) {
        return false;
    }
    if (selected_creature_entry_ == world_runtime_->creature_at(index)) {
        selected_creature_entry_ = nullptr;
    }
    return world_runtime_->remove_at(index);
}

creatures1::creatures::Creature* C1WindowsDocument::selected_creature() const {
    return dynamic_cast<creatures1::creatures::Creature*>(
        selected_creature_entry_);
}

const creatures1::creatures::Creature* C1WindowsDocument::creature_for_object( const creatures1::objects::Object& object) const {
    for (std::size_t index = 0; index < creature_count(); ++index) {
        const auto* creature = dynamic_cast<const creatures1::creatures::Creature*>(
            creature_at(index));
        if (creature != nullptr && &creature->skeleton() == &object) {
            return creature;
        }
    }
    return nullptr;
}

creatures1::creatures::Creature* C1WindowsDocument::mutable_creature_for_object( creatures1::objects::Object& object) {
    for (std::size_t index = 0; index < creature_count(); ++index) {
        auto* creature = dynamic_cast<creatures1::creatures::Creature*>(
            creature_at(index));
        if (creature != nullptr && &creature->skeleton() == &object) {
            return creature;
        }
    }
    return nullptr;
}

void C1WindowsDocument::append_funeral_state_word(std::uint32_t value) {
    if (semantic_document_ != nullptr) {
        creatures1::archive::append_funeral_kit_document_state_word(
            semantic_document_->serialized_document_state_words, value);
    }
}

std::size_t C1WindowsDocument::funeral_state_word_count() const {
    return semantic_document_ == nullptr
               ? 0
               : semantic_document_->serialized_document_state_words.size();
}

namespace {

// The Funeral Kit's COM transport: each state word -- the identifier of a
// Norn that died while still shown in the Event Bar -- goes out as an
// embedded-kit data message.  This is what gives a dead Norn its Graveyard
// entry.
class FuneralKitDispatch final : public creatures1::archive::FuneralKitGateway {
public:
    explicit FuneralKitDispatch(COleDispatchDriver& driver) : driver_(driver) {}
    bool is_connected() const override {
        return driver_.m_lpDispatch != nullptr;
    }
    void submit_state_word(
        creatures1::archive::FuneralKitStateWord value) override {
        invoke_kit_communicate(
            driver_,
            {creatures1::application::embedded_kit_message_header(
                 creatures1::application::EmbeddedKitMessageKind::data,
                 creatures1::application::kEmbeddedKitDataCode),
             value});
    }

private:
    COleDispatchDriver& driver_;
};

} // namespace

void C1WindowsDocument::flush_funeral_state() {
    C1MainFrame* frame = active_main_frame();
    if (semantic_document_ == nullptr || frame == nullptr) {
        return;
    }
    constexpr std::size_t kFuneralKitIndex = 9;
    FuneralKitDispatch gateway(frame->embedded_kit_dispatch(kFuneralKitIndex));
    creatures1::archive::flush_funeral_kit_document_state_words(
        gateway, semantic_document_->serialized_document_state_words);
}


// The view's navigation mode, as native's g_SFCView->viewport_navigation_mode:
// "disabled" is Track Creature off.  The document's own flag only stood in
// for it, and following the selected creature never read that flag, so an
// event bar click on an object left tracking on and the camera went
// straight back to the creature.
bool C1WindowsDocument::viewport_navigation_is_disabled() const {
    return world_view_ != nullptr ? world_view_->navigation_disabled()
                                  : viewport_navigation_disabled_;
}

void C1WindowsDocument::set_world_view_navigation_mode(
    creatures1::ui::ViewportNavigationMode mode) {
    if (world_view_ != nullptr) {
        world_view_->set_navigation_mode(mode);
    }
}

void C1WindowsDocument::request_event_bar_viewport_origin(int world_x, int world_y) {
    viewport_navigation_disabled_ = false;
    request_renderer_origin(world_x, world_y);
}

creatures1::objects::Object& C1WindowsDocument::object_for_creature( creatures1::creatures::Creature& creature) const {
    if (world_runtime_ != nullptr) {
        for (std::size_t index = 0; index < world_runtime_->creature_count();
             ++index) {
            auto* candidate = dynamic_cast<creatures1::creatures::Creature*>(
                world_runtime_->creature_at(index));
            if (candidate == &creature) {
                // C1's Creature is represented in the Object hierarchy by
                // its Skeleton.  Keep that recovered identity explicit at
                // the application boundary instead of fabricating a
                // Creature:Object inheritance relationship.
                return candidate->skeleton();
            }
        }
    }
    throw std::out_of_range(
        "C1 creature is not owned by the active world registry");
}

std::size_t C1WindowsDocument::selection_count() const { return selection_.size(); }


creatures1::creatures::CreatureSelectionEntry* C1WindowsDocument::selection_at( std::size_t index) const {
    return index < selection_.size() ? selection_.at(index) : nullptr;
}

void C1WindowsDocument::set_selected_creature( creatures1::creatures::CreatureSelectionEntry* creature) {
    // Native stores the selection and nothing more.  The toolbar combo is not
    // a creature list: MyToolBar::Create @ 00421c00 makes it an editable
    // history box, MyToolBar::Serialize @ 00421e80 saves its entries with the
    // world, and UpdateCreatureNameComboHistory @ 00432360 is the only code
    // that adds to it.  Refilling it with creature names threw that history
    // away every time the selection changed.
    if (creature != selected_creature_entry_ &&
        creatures1::common::lab_trace_enabled(
            creatures1::common::LabTrace::selection)) {
        const auto* chosen =
            dynamic_cast<const creatures1::creatures::Creature*>(creature);
        if (chosen == nullptr) {
            creatures1::common::lab_trace(creatures1::common::LabTrace::selection,
                                          "selected none");
        } else {
            creatures1::common::lab_trace(
                creatures1::common::LabTrace::selection,
                "selected moniker=%08lx name=\"%s\" dead=%d",
                static_cast<unsigned long>(
                    chosen->skeleton().genome_source_filename),
                chosen->display_name().c_str(),
                chosen->life_state() ==
                        creatures1::creatures::CreatureLifeState::dead
                    ? 1
                    : 0);
        }
    }
    selected_creature_entry_ = creature;
}

void C1WindowsDocument::broadcast_selection_state(std::uint32_t state_code) {
    // The recovered broadcast is the same twenty-slot DISPID 1 walk that
    // broadcast_embedded_control_state already performs; Creature::Die
    // @ 0040dc30 reaches it with state 8.  There was never a second path.
    broadcast_embedded_control_state(state_code);
}

void C1WindowsDocument::persist_informative_menu_setting(bool enabled) {
    write_view_setting("InformativeMenu", enabled ? 1 : 0);
}

void C1WindowsDocument::rebuild_informative_selection_menu(bool enabled) {
    if (semantic_document_ == nullptr) {
        return;
    }
    semantic_document_->informative_menu_setting = enabled;
    rebuild_creature_selection_menu();
}

void C1WindowsDocument::update_main_window_title() {
    // UpdateMainWindowTitleForSelectedCreature @ 0x00422720: title is always
    // "Creatures", with " - <display name>" appended when a creature is
    // selected -- never just the bare name.  This previously dropped the
    // "Creatures" prefix and separator entirely, routing around the
    // already-correct, already-verified policy in ui/main_window.cpp,
    // which nothing called.
    C1MainFrame* frame = active_main_frame();
    if (frame == nullptr) {
        return;
    }
    class FrameTitleAdapter final : public creatures1::ui::MainWindowApi {
    public:
        explicit FrameTitleAdapter(C1MainFrame& frame) : frame_(frame) {}
        void set_window_title(std::string_view title) override {
            frame_.SetWindowTextA(std::string(title).c_str());
        }

    private:
        C1MainFrame& frame_;
    } title_adapter(*frame);

    const creatures1::creatures::Creature* creature = selected_creature();
    class CreatureTitleSource final
        : public creatures1::ui::SelectedCreatureTitleSource {
    public:
        explicit CreatureTitleSource(const creatures1::creatures::Creature& creature)
            : name_(creature.display_name()) {}
        std::string_view display_name() const override { return name_; }

    private:
        // Creature::display_name() returns by value; a string_view can't
        // safely bind to that temporary, so the name is copied here once
        // and the view returned refers to this member's storage instead.
        std::string name_;
    };

    if (creature == nullptr) {
        creatures1::ui::update_main_window_title_for_selected_creature(
            title_adapter, nullptr);
    } else {
        CreatureTitleSource title_source(*creature);
        creatures1::ui::update_main_window_title_for_selected_creature(
            title_adapter, &title_source);
    }
}

bool C1WindowsDocument::eye_view_exists() const {
    return eye_view_ != nullptr;
}


void C1WindowsDocument::close_eye_view() {
    // ~CEyeView_Deleting @ 00417210: the window goes with the view object.
    if (eye_view_ != nullptr) {
        if (eye_view_->GetSafeHwnd() != nullptr) {
            eye_view_->DestroyWindow();
        }
        eye_view_.reset();
    }
}


void C1WindowsDocument::update_eye_view_title() {
    // UpdateWindowTitleForSelectedCreature @ 004172f0.
    if (eye_view_ != nullptr) {
        creatures1::ui::update_eye_view_title(*eye_view_);
    }
}


void C1WindowsDocument::persist_eye_view_position() {
    if (eye_view_ != nullptr) {
        // PersistEyeViewWindowPosition @ 004175e0.
        eye_view_->persist_eye_view_position(eye_view_->window_position());
    }
}

void C1WindowsDocument::destroy_eye_view() { close_eye_view(); }

std::int32_t C1WindowsDocument::selected_creature_sound_source_x() const {
    creatures1::creatures::Creature* creature = selected_creature();
    return creature == nullptr
               ? 0
               : object_for_creature(*creature).sound_source_x();
}

std::int32_t C1WindowsDocument::selected_creature_sound_source_y() const {
    creatures1::creatures::Creature* creature = selected_creature();
    return creature == nullptr
               ? 0
               : object_for_creature(*creature).sound_source_y();
}

std::string C1WindowsDocument::eye_view_title() const {
    // CApplication::ToggleEyeView / CEyeView::UpdateWindowTitleForSelectedCreature
    // (0x00432140 / 0x004172f0) both load string id 0xef26 -- confirmed
    // directly from the reference exe's own STRINGTABLE bundle 3827: it is
    // literally the word "View" (the same string the View menu uses), not
    // a distinct "Eye View" string. This was loading id 0x80, which is not
    // a string resource at all (128 exists only as a BITMAP/ICON), so
    // LoadStringA failed and the window's title was empty.
    CStringA value;
    value.LoadStringA(static_cast<UINT>(0xef26));
    return value.GetString();
}

void C1WindowsDocument::create_eye_view(
    const creatures1::application::EyeViewCreationParameters& parameters,
    std::int32_t initial_viewport_left, std::int32_t initial_viewport_top,
    std::string_view title) {
    if (eye_view_ != nullptr) {
        return;
    }
    auto view = std::make_unique<C1EyeViewWindow>(*this);
    if (!view->create(title, parameters, initial_viewport_left,
                      initial_viewport_top)) {
        return;
    }
    eye_view_ = std::move(view);
    // Native creation starts with the creature's sound-source viewport, then
    // immediately runs the same follow calculation used on world ticks. Do
    // that before the first paint so the eye view is centred on the creature
    // and its overlay is composited into a populated back buffer.
    creatures1::ui::update_selected_creature_follow_viewport(*eye_view_);
    eye_view_->redraw_full_view();
}

void C1WindowsDocument::invalidate_eye_view_follow_position() {
    if (eye_view_ != nullptr) {
        eye_view_->invalidate_follow_position();
    }
}


void C1WindowsDocument::request_viewport_origin_for_selected_creature() {
    // CWorldRenderer::RequestViewportOriginForSelectedCreature: unlike
    // return_viewport_navigation_to_selection, this centres the viewport on the
    // creature and declines to move when its foot is outside the navigation
    // bounds.  The renderer owns both decisions.
    if (renderer_ != nullptr) {
        renderer_->request_viewport_origin_for_selected_creature();
    }
}

void C1WindowsDocument::return_viewport_navigation_to_selection() {
    if (world_view_ != nullptr) {
        world_view_->return_viewport_navigation_to_selected_creature();
    }
}

void C1WindowsDocument::refresh_event_bar() {
    C1MainFrame* frame = active_main_frame();
    if (frame != nullptr) {
        frame->refresh_event_bar_status(*this);
    }
}

void C1WindowsDocument::invalidate_main_toolbar() {
    C1MainFrame* frame = active_main_frame();
    if (frame != nullptr) {
        frame->invalidate_main_toolbar();
    }
}

[[noreturn]] void C1WindowsDocument::throw_invalid_selection_argument() {
    throw std::out_of_range("C1 creature selection menu index");
}

void C1WindowsDocument::rebuild_creature_selection_menu() {
    C1MainFrame* frame = active_main_frame();
    if (frame == nullptr || semantic_document_ == nullptr) {
        return;
    }
    C1NativeCreatureSelectionMenuPlatform platform(*frame);
    (void)creatures1::ui::rebuild_creature_selection_menu(
        selection_, *this, platform,
        semantic_document_->informative_menu_setting);
}

const creatures1::creatures::StimulusContext* C1WindowsDocument::default_stimulus_context( std::size_t index) const {
    if (index >= creatures1::creatures::kDefaultStimulusContexts.size()) {
        return nullptr;
    }
    return &creatures1::creatures::kDefaultStimulusContexts[index];
}

std::string C1WindowsDocument::localized_birthplace() const {
    CStringA value;
    value.LoadStringA(0xef1f);
    return value.GetString();
}

std::string C1WindowsDocument::format_moniker(std::uint32_t identifier) const {
    CStringA value;
    value.Format("%lx", static_cast<unsigned long>(identifier));
    return value.GetString();
}

void C1WindowsDocument::select_creature_by_menu_command(int command_id) {
    creatures1::ui::select_creature_by_menu_index(*this,
                                                   command_id - 40000);
}

std::uint32_t C1WindowsDocument::world_tick_count() const { return world_tick_count_; }


namespace {

// TriggerSelectedCreatureScriptEvent @ 004324c0 runs the script on the
// selected creature with that creature as both owner and source.
class WindowsSelectedCreatureScriptHost final
    : public creatures1::application::SelectedCreatureScriptCommandHost {
public:
    explicit WindowsSelectedCreatureScriptHost(C1WindowsDocument& document)
        : document_(document) {}

    creatures1::objects::Object* selected_creature_object() const override {
        creatures1::creatures::Creature* creature =
            document_.selected_creature();
        return creature == nullptr ? nullptr
                                   : &document_.object_for_creature(*creature);
    }

    void execute_script_for_classifier(
        creatures1::objects::Object& script_owner,
        creatures1::objects::Object& from_object,
        creatures1::scripting::ScriptClassifier classifier,
        bool force_restart) override {
        // The dispatch host takes the classifier packed the way the archive
        // stores it: event, species, genus, family from low byte up.
        const std::uint32_t packed =
            static_cast<std::uint32_t>(classifier.event) |
            (static_cast<std::uint32_t>(classifier.species) << 8) |
            (static_cast<std::uint32_t>(classifier.genus) << 16) |
            (static_cast<std::uint32_t>(classifier.family) << 24);
        WindowsObjectScriptDispatchHost scripts(document_);
        scripts.execute_script_for_classifier(script_owner, &from_object,
                                              packed, force_restart);
    }

private:
    C1WindowsDocument& document_;
};

// The toolbar's creature-name combo, plus the pointer tool the name is spoken
// through.  UpdateCreatureNameComboHistory @ 00432360 drives both.
class WindowsCreatureNameHistoryUi final
    : public creatures1::application::CreatureNameHistoryUi {
public:
    WindowsCreatureNameHistoryUi(C1WindowsDocument& document,
                                 CComboBox& combo)
        : document_(document), combo_(combo) {}

    std::string current_creature_name() const override {
        CStringA text;
        combo_.GetWindowTextA(text);
        return text.GetString();
    }

    std::size_t find_exact_name(std::string_view name) const override {
        const std::string owned(name);
        const int index = combo_.FindStringExact(-1, owned.c_str());
        return index == CB_ERR
                   ? (std::numeric_limits<std::size_t>::max)()
                   : static_cast<std::size_t>(index);
    }

    void remove_name_at(std::size_t index) override {
        combo_.DeleteString(static_cast<UINT>(index));
    }

    void insert_name_at_front(std::string_view name) override {
        const std::string owned(name);
        combo_.InsertString(0, owned.c_str());
    }

    void select_first_name() override { combo_.SetCurSel(0); }

    std::size_t name_count() const override {
        const int count = combo_.GetCount();
        return count < 0 ? 0 : static_cast<std::size_t>(count);
    }

    void update_pointer_tool_name(std::string_view name) override {
        creatures1::objects::Object* tool = document_.pointer_tool();
        auto* pointer = dynamic_cast<creatures1::ui::PointerTool*>(tool);
        if (pointer == nullptr) {
            return;
        }
        C1MainFrame* frame = active_main_frame();
        WindowsPointerToolRuntimeHost runtime(
            document_, frame == nullptr ? nullptr : active_c1_view(*frame));
        pointer->set_text_with_toolbar_update(name, runtime);
    }

private:
    C1WindowsDocument& document_;
    CComboBox& combo_;
};

} // namespace

// SFCDoc's own command map.  The document had none, so every command the
// native routes here -- Play and Pause among them -- reached no handler at
// all and MFC greyed the buttons out.
//
// Neither Play nor Pause calls CCmdUI::Enable in the native: their update
// handlers @ 0x00434f10 and @ 0x00434ef0 call vtable slot 1, SetCheck, so the
// pair reads as a radio showing which state the world is in and both stay
// enabled.
BEGIN_MESSAGE_MAP(C1WindowsDocument, CDocument)
    ON_COMMAND(0x8045, &C1WindowsDocument::OnWorldPlay)
    ON_COMMAND(ID_FILE_SAVE, &C1WindowsDocument::OnFileSaveResumingWorld)
    ON_COMMAND(ID_FILE_SAVE_AS, &C1WindowsDocument::OnFileSaveAsResumingWorld)
    ON_COMMAND(0x8046, &C1WindowsDocument::OnWorldPause)
    ON_UPDATE_COMMAND_UI(0x8045, &C1WindowsDocument::OnUpdateWorldPlay)
    ON_UPDATE_COMMAND_UI(0x8046, &C1WindowsDocument::OnUpdateWorldPause)
    ON_COMMAND(0x807d, &C1WindowsDocument::OnSelectNextCreature)
    ON_COMMAND(0x807f, &C1WindowsDocument::OnSelectPreviousCreature)
    ON_COMMAND(0xe802, &C1WindowsDocument::OnSpeakCreatureName)
    // TriggerSelectedCreatureScriptEvent @ 004324c0: the four commands of the
    // "Which is my creature?" family each fire a script on the selected
    // creature, with the command id folded into the classifier. What the game
    // does through a script stays a script -- the port does not reimplement it
    // in C++ and call that equivalent.
    ON_COMMAND_RANGE(0x0071, 0x0074,
                     &C1WindowsDocument::OnTriggerSelectedCreatureScriptEvent)
    ON_UPDATE_COMMAND_UI_RANGE(0x9c40, 0x9c5e,
                               &C1WindowsDocument::OnUpdateSelectCreatureByMenuIndex)
    // The nineteen commands sharing the update handler at 004335d0.
    ON_UPDATE_COMMAND_UI(0x0071,
                         &C1WindowsDocument::OnUpdateRequiresRunningWorld)
    ON_UPDATE_COMMAND_UI(0x8009,
                         &C1WindowsDocument::OnUpdateRequiresRunningWorld)
    ON_UPDATE_COMMAND_UI(0x800c,
                         &C1WindowsDocument::OnUpdateRequiresRunningWorld)
    ON_UPDATE_COMMAND_UI(0x8024,
                         &C1WindowsDocument::OnUpdateRequiresRunningWorld)
    ON_UPDATE_COMMAND_UI(0x8025,
                         &C1WindowsDocument::OnUpdateRequiresRunningWorld)
    ON_UPDATE_COMMAND_UI(0x8027,
                         &C1WindowsDocument::OnUpdateRequiresRunningWorld)
    ON_UPDATE_COMMAND_UI(0x8040,
                         &C1WindowsDocument::OnUpdateRequiresRunningWorld)
    ON_UPDATE_COMMAND_UI(0x8048,
                         &C1WindowsDocument::OnUpdateRequiresRunningWorld)
    ON_UPDATE_COMMAND_UI_RANGE(0x8053, 0x8058,
                               &C1WindowsDocument::OnUpdateRequiresRunningWorld)
    ON_UPDATE_COMMAND_UI(0x8060,
                         &C1WindowsDocument::OnUpdateRequiresRunningWorld)
    ON_UPDATE_COMMAND_UI(0x807e,
                         &C1WindowsDocument::OnUpdateRequiresRunningWorld)
    ON_UPDATE_COMMAND_UI(0xe145,
                         &C1WindowsDocument::OnUpdateRequiresRunningWorld)
    ON_UPDATE_COMMAND_UI(0xe802,
                         &C1WindowsDocument::OnUpdateRequiresRunningWorld)
    ON_UPDATE_COMMAND_UI(0xe803,
                         &C1WindowsDocument::OnUpdateRequiresRunningWorld)
END_MESSAGE_MAP()

void C1WindowsDocument::OnUpdateRequiresRunningWorld(CCmdUI* command_ui) {
    if (command_ui != nullptr) {
        command_ui->Enable(world_timer_is_armed() ? TRUE : FALSE);
    }
}

void C1WindowsDocument::OnTriggerSelectedCreatureScriptEvent(UINT command_id) {
    // TriggerSelectedCreatureScriptEvent @ 004324c0: the four "Which is my
    // Norn" family commands fire a script on the selected creature, with the
    // command id folded into the classifier.
    WindowsSelectedCreatureScriptHost host(*this);
    creatures1::application::trigger_selected_creature_script_event(
        host, static_cast<int>(command_id));
}

void C1WindowsDocument::OnUpdateSelectCreatureByMenuIndex(CCmdUI* command_ui) {
    // OnUpdateSelectCreatureByMenuIndex_00 @ 00433c00 and its 30 siblings.
    // An index past the end of the selection array makes no CCmdUI call at
    // all, so the item keeps whatever state it had.
    if (command_ui == nullptr) {
        return;
    }
    const std::size_t index =
        static_cast<std::size_t>(command_ui->m_nID - 0x9c40);
    // The menu is numbered from the filtered selection array populated by
    // rebuild_creature_selection_menu().  creature_count()/creature_at() is
    // the raw registry and may contain entries that are not menu eligible
    // (for example, objects whose tick gate is disabled), so using it here
    // can check a different creature from the command caption.  Resolve the
    // command through the same selection array used by the click handler.
    if (index >= selection_count()) {
        return;
    }
    auto* creature = dynamic_cast<creatures1::creatures::Creature*>(
        selection_at(index));
    bool enabled = false;
    if (creature != nullptr && world_timer_is_armed()) {
        enabled = !object_for_creature(*creature)
                       .is_sound_source_below_world_y();
    }
    command_ui->Enable(enabled ? TRUE : FALSE);
    command_ui->SetCheck(
        creature != nullptr && creature == selected_creature() ? 1 : 0);
}

void C1WindowsDocument::OnSpeakCreatureName() {
    // UpdateCreatureNameComboHistory @ 00432360: take what is typed in the
    // toolbar combo, move it to the front of the drop-down history, and speak
    // it through the pointer tool.
    C1MainFrame* frame = active_main_frame();
    if (frame == nullptr) {
        return;
    }
    WindowsCreatureNameHistoryUi ui(*this, frame->creature_selector());
    creatures1::application::update_creature_name_combo_history(
        ui, world_tick_count(), pointer_tool_name_update_deadline_);
}

namespace {

// SaveActiveDocumentAndResumeWorldTimer @ 0x00434950 and its Save As twin
// @ 0x004349b0 stop CMainFrame timer 1 around CDocument::OnFileSave(As),
// clamp the world interval to 1..300 ms and set the timer again.
class FrameWorldTimer final
    : public creatures1::application::MainFrameTimerHost {
public:
    FrameWorldTimer(C1MainFrame& frame, bool rearm)
        : frame_(frame), rearm_(rearm) {}
    std::uintptr_t native_handle() const override {
        return reinterpret_cast<std::uintptr_t>(frame_.GetSafeHwnd());
    }
    // Timer 1 is the world clock (neorender).
    void kill_timer(std::uint32_t timer_id) override {
        if (timer_id == 1) {
            frame_.stop_world_clock();
        } else {
            frame_.KillTimer(timer_id);
        }
    }
    void set_timer(std::uint32_t timer_id, std::uint32_t interval_ms) override {
        if (!rearm_) {
            return;
        }
        if (timer_id == 1) {
            frame_.set_world_clock(interval_ms);
        } else {
            frame_.SetTimer(timer_id, interval_ms, nullptr);
        }
    }

private:
    C1MainFrame& frame_;
    bool rearm_;
};

} // namespace

void C1WindowsDocument::save_document() { CDocument::OnFileSave(); }

void C1WindowsDocument::save_document_as() { CDocument::OnFileSaveAs(); }

void C1WindowsDocument::OnFileSaveResumingWorld() {
    // Native re-arms the world timer unconditionally, and its timer handler
    // (CMainFrame::OnTimer @ 0x00421a00) runs UpdateWorld without checking the
    // paused state -- so saving a paused world set it running again while
    // the toolbar still showed Pause.  LibreCreatures re-arms only a world
    // that was running before the save.
    C1MainFrame* frame = active_main_frame();
    if (frame == nullptr || frame->GetSafeHwnd() == nullptr) {
        creatures1::application::save_active_document_and_resume_world_timer(
            *this, nullptr, world_update_timer_interval_ms_);
        return;
    }
    // Native re-arms a paused world too (original-bugs.md row 33).
    FrameWorldTimer timer(*frame, world_timer_is_armed() || !LC_FIX(33));
    creatures1::application::save_active_document_and_resume_world_timer(
        *this, &timer, world_update_timer_interval_ms_);
}

void C1WindowsDocument::OnFileSaveAsResumingWorld() {
    C1MainFrame* frame = active_main_frame();
    if (frame == nullptr || frame->GetSafeHwnd() == nullptr) {
        creatures1::application::save_active_document_as_and_resume_world_timer(
            *this, nullptr, world_update_timer_interval_ms_);
        return;
    }
    // Native re-arms a paused world too (original-bugs.md row 33).
    FrameWorldTimer timer(*frame, world_timer_is_armed() || !LC_FIX(33));
    creatures1::application::save_active_document_as_and_resume_world_timer(
        *this, &timer, world_update_timer_interval_ms_);
}

void C1WindowsDocument::OnWorldPlay() {
    creatures1::application::arm_world_update_timer(*this);
}

void C1WindowsDocument::OnWorldPause() {
    // Pressing Pause while already paused single-steps one tick, at privilege
    // level 2 and above -- that policy lives in service_world_update_timer.
    creatures1::application::service_world_update_timer(*this);
}

void C1WindowsDocument::OnUpdateWorldPlay(CCmdUI* command_ui) {
    if (command_ui != nullptr) {
        command_ui->SetCheck(world_timer_is_armed() ? 1 : 0);
    }
}

void C1WindowsDocument::OnUpdateWorldPause(CCmdUI* command_ui) {
    if (command_ui != nullptr) {
        command_ui->SetCheck(world_timer_is_armed() ? 0 : 1);
    }
}

void C1WindowsDocument::OnSelectNextCreature() {
    creatures1::application::select_next_creature(*this);
}

void C1WindowsDocument::OnSelectPreviousCreature() {
    creatures1::application::select_previous_creature(*this);
}

bool C1WindowsDocument::world_timer_is_armed() const {
    // "Armed" is the port's name for what the native keeps in
    // g_world_update_timer_state: whether the world is actually ticking.  A
    // pause keeps the interval so resume can restore the same speed, so the
    // latch has to be consulted as well as the interval.
    return world_update_timer_interval_ms_ != 0 && !world_update_paused_;
}

bool C1WindowsDocument::world_update_timer_is_running() const {
    return world_timer_is_armed();
}

void C1WindowsDocument::mark_world_update_timer_paused() {
    world_update_paused_ = true;
}

void C1WindowsDocument::mark_world_update_timer_running() {
    world_update_paused_ = false;
}

std::int32_t C1WindowsDocument::object_sound_channel(
    std::size_t index) const {
    creatures1::objects::Object* object = non_scenery_object_at(index);
    return object == nullptr ? -1 : object->continuous_sound_handle();
}

void C1WindowsDocument::release_object_sound_channel(std::size_t index) {
    creatures1::objects::Object* object = non_scenery_object_at(index);
    if (object != nullptr) {
        object->release_continuous_sound_channel();
    }
}

void C1WindowsDocument::release_all_object_sound_channels() {
    // LibreCreatures deviation.  ToggleMuteAndStopSounds @004333b0 and the
    // focus suspend only call StopAllSounds, and leave each object's channel
    // handle set.  Object::UpdateSound @00426190 then finds that channel
    // silent (or the mixer suspended), takes the sound as finished and clears
    // its descriptor, so a sndl loop never came back after unmute or after
    // the window got focus again.  Release the channels first, keeping the
    // descriptor as the pause sweep does, so the loop restarts.
    for (std::size_t index = 0; index < non_scenery_object_count(); ++index) {
        release_object_sound_channel(index);
    }
}

bool C1WindowsDocument::sound_mixer_is_suspended() const {
    return g_active_sound_manager == nullptr ||
           g_active_sound_manager->mixer_suspended();
}

void C1WindowsDocument::clear_sound_channel_active(std::size_t channel) {
    if (g_active_sound_manager != nullptr) {
        g_active_sound_manager->clear_continuous_channel_marker(
            static_cast<std::uint32_t>(channel));
    }
}

void C1WindowsDocument::stop_sound_channel(std::size_t channel) {
    if (g_active_sound_manager != nullptr) {
        g_active_sound_manager->stop_channel(
            static_cast<std::uint32_t>(channel));
    }
}

bool C1WindowsDocument::debug_logging_available() const {
    return active_debug_console() != nullptr;
}

void C1WindowsDocument::log_continuous_sound_stop(std::int32_t channel) {
    C1DebugConsoleDialog* console = active_debug_console();
    if (console != nullptr) {
        creatures1::common::debug_log(*console, 1, "Stop Cnt Sound %d\n",
                                      channel);
    }
}

void C1WindowsDocument::stop_all_sounds() {
    if (g_active_sound_manager != nullptr) {
        g_active_sound_manager->stop_all_sounds();
    }
}

void C1WindowsDocument::update_world() {
    update_world_tick();
}

void C1WindowsDocument::update_world_tick() {

    if (semantic_document_ == nullptr) {
        return;
    }
    // neorender: the mouse position this tick places the hand at; SDL
    // frames between ticks draw the hand this far from where it now is.
    const int tick_mouse_client_x = mouse_client_x();
    const int tick_mouse_client_y = mouse_client_y();
    const int view_left = renderer_viewport_left();
    const int view_top = renderer_viewport_top();
    snapshot_motion();
    TickProfiler& profiler = TickProfiler::instance();
    if (!profiler.enabled()) {
        semantic_document_->update_world(*this);
    } else {
        profiler.begin_tick();
        semantic_document_->update_world(*this);
        profiler.end_tick();
    }
    note_hand_after_tick(tick_mouse_client_x, tick_mouse_client_y,
                         view_left != renderer_viewport_left() ||
                             view_top != renderer_viewport_top());
}

void C1WindowsDocument::recover_world_update_after_boundary_failure( const std::exception& error) {
    world_update_in_progress_ = false;
    if (!world_update_boundary_hold_reported_) {
        std::string message =
            "C1 world-update boundary hold: " +
            std::string(error.what()) + "\n";
        OutputDebugStringA(message.c_str());
        world_update_boundary_hold_reported_ = true;
    }
}

bool C1WindowsDocument::world_update_in_progress() const {
    return world_update_in_progress_;
}

void C1WindowsDocument::set_world_update_in_progress(bool in_progress) {
    world_update_in_progress_ = in_progress;
}

bool C1WindowsDocument::has_edit_object() const { return edit_object_ != nullptr; }


void C1WindowsDocument::place_edit_object_at_pointer() {
    // SFCDoc::UpdateWorld: the edit object follows the pointer through the
    // object's MoveToAndRedraw slot, at the mouse's world position with one
    // world-width wrap -- the view owns the client coordinates, exactly as
    // g_SFCView does in the native.
    if (edit_object_ == nullptr) {
        return;
    }
    int world_x = mouse_world_x();
    if (world_x >= creatures1::world::kWorldWidth) {
        world_x -= creatures1::world::kWorldWidth;
    }
    move_to_and_redraw(*edit_object_, world_x, mouse_world_y());
}

bool C1WindowsDocument::pending_right_button() const {
    // Document::update_world (application/document.cpp) polls this every
    // tick while an object is being carried (has_edit_object()), to detect
    // a right-click as the drop signal and release it. This was hardcoded
    // to false, so a picked-up object -- anything grabbed with shift+left,
    // e.g. a coffee pot -- could never be dropped again: the flag it
    // needs to read (SfcViewPendingInputFlag::right_button) already
    // exists and is set correctly by on_right_button_down; this just never
    // read it.
    C1MainFrame* frame = active_main_frame();
    C1WindowsView* view = frame == nullptr ? nullptr : active_c1_view(*frame);
    if (view == nullptr) {
        return false;
    }
    constexpr std::uint32_t kRightButton = static_cast<std::uint32_t>(
        creatures1::ui::SfcViewPendingInputFlag::right_button);
    return (view->view_state().pending_input_flags & kRightButton) != 0;
}


void C1WindowsDocument::clear_pending_input() {
    pending_text_input_.clear();
}

void C1WindowsDocument::finalize_edit_object() {
    // Vtable slot 13, called by SFCDoc::UpdateWorld on the edit object when a
    // right-click drops it.  Native has six bodies, resolved most-derived
    // first: Lift snaps to the floor of the room it was dropped in (0042c3e0),
    // Vehicle resyncs its fixed-point position so the next tick does not pull
    // it back to where it was picked up (0042bb80), CallButton registers its
    // floor with its Lift (00429a70), SimpleObject and its
    // Bubble/PointerTool subclasses finish the placement (00426ee0), Creature
    // re-plants its feet (0040da20), and CompoundObject, Blackboard and
    // Scenery take the Object body, which updates the movement bounds and
    // queues event 8 (00425b00).
    if (edit_object_ == nullptr) {
        return;
    }
    WindowsCallButtonRuntimeHost world(*this);
    if (auto* lift = dynamic_cast<creatures1::objects::Lift*>(edit_object_)) {
        lift->update_bounds_and_queue_redraw(world);
        return;
    }
    if (auto* vehicle =
            dynamic_cast<creatures1::objects::Vehicle*>(edit_object_)) {
        vehicle->synchronize_fixed_point_position_and_queue_redraw(world,
                                                                    world);
        return;
    }
    if (auto* button =
            dynamic_cast<creatures1::objects::CallButton*>(edit_object_)) {
        button->update_lift_state_and_queue_redraw(world);
        return;
    }
    if (auto* simple =
            dynamic_cast<creatures1::objects::SimpleObject*>(edit_object_)) {
        WindowsSimpleObjectInteractionHost host(*this);
        simple->finalize_object_edit(host);
        return;
    }
    if (auto* creature = mutable_creature_for_object(*edit_object_)) {
        creature->queue_event_8_after_bounds_update(world, *this, world);
        return;
    }
    edit_object_->queue_event_8_after_bounds_update(world, world);
}

bool C1WindowsDocument::non_scenery_object_tick_enabled(std::size_t index) const {
    creatures1::objects::Object* object = non_scenery_object_at(index);
    if (object == nullptr) {
        throw std::out_of_range("C1 non-scenery object registry index");
    }
    return object->tick_enabled();
}

void C1WindowsDocument::tick_non_scenery_object(std::size_t index) {
    // SFCDoc::UpdateWorld calls Object vtable slot 41, Tick, on every
    // tick-enabled non-scenery object.  The port has that body on each
    // concrete type instead of one virtual, so the slot is resolved here --
    // most-derived first, because Lift overrides Vehicle overrides
    // CompoundObject and Bubble overrides SimpleObject, exactly as the native
    // vtables do.
    creatures1::objects::Object* object = non_scenery_object_at(index);
    if (object == nullptr) {
        throw std::out_of_range("C1 non-scenery object registry index");
    }

    // Creature is not itself an Object subtype in this port (it holds its
    // Skeleton -- which IS an Object -- as a member, per Skeleton's own
    // class comment); the registry stores &creature.skeleton(), so the
    // reverse lookup below is how a ticked Skeleton is recognized as
    // belonging to a live Creature.  See WindowsCreatureUpdateHost's class
    // comment for why this case was missing entirely.
    if (auto* creature = mutable_creature_for_object(*object)) {
        log_creature_step_probe(*creature, world_tick_count_);
        WindowsCreatureUpdateHost host(*this);
        creature->update(host, *this);
        return;
    }

    if (auto* lift = dynamic_cast<creatures1::objects::Lift*>(object)) {
        WindowsCallButtonRuntimeHost host(*this);
        lift->tick(host);
        return;
    }
    if (auto* vehicle = dynamic_cast<creatures1::objects::Vehicle*>(object)) {
        WindowsCallButtonRuntimeHost host(*this);
        vehicle->tick(host);
        return;
    }
    // Blackboard does not override slot 41: its vtable (0x00457554) keeps
    // CompoundObject::Tick @ 0x0042b6c0 there, so the board's timer and part
    // animations advance like any compound object.  Blackboard::Tick is slot
    // 42, run by the drive-threshold phase (run_creature_drive_threshold_phase).
    if (auto* compound =
            dynamic_cast<creatures1::objects::CompoundObject*>(object)) {
        WindowsCallButtonRuntimeHost host(*this);
        compound->tick(host);
        return;
    }
    if (auto* bubble = dynamic_cast<creatures1::objects::Bubble*>(object)) {
        WindowsSimpleObjectInteractionHost host(*this);
        bubble->tick(host);
        return;
    }
    if (auto* simple =
            dynamic_cast<creatures1::objects::SimpleObject*>(object)) {
        WindowsSimpleObjectInteractionHost host(*this);
        simple->tick(host);
        return;
    }
    // Object's slot 41 is UpdateSound @ 00426190.
    WindowsSimpleObjectInteractionHost host(*this);
    object->update_sound(host);
}

bool C1WindowsDocument::enqueue_text_input(char character) {
    // Native ring: 16 bytes, one always left empty to tell full from empty.
    constexpr std::size_t kTextInputRingCapacity = 15;
    if (pending_text_input_.size() >= kTextInputRingCapacity) {
        return false;
    }
    pending_text_input_.push_back(character);
    return true;
}

bool C1WindowsDocument::pop_text_input_character(char& character) {
    if (pending_text_input_.empty()) {
        return false;
    }
    character = pending_text_input_.front();
    pending_text_input_.pop_front();
    return true;
}

std::size_t C1WindowsDocument::text_input_length() const {
    return text_input_buffer_length_;
}

std::size_t C1WindowsDocument::text_input_max_length() const {
    return text_input_target_ == nullptr
               ? creatures1::ui::PointerTool::kTextInputMaximumLength
               : text_input_max_length_;
}

std::uint32_t C1WindowsDocument::text_input_allowed_character_flags() const {
    return text_input_target_ == nullptr
               ? creatures1::ui::PointerTool::kTextInputAllowedCharacters
               : text_input_allowed_flags_;
}

void C1WindowsDocument::configure_text_input(
    creatures1::objects::Object* target, std::size_t maximum_length,
    std::uint32_t allowed_characters) {
    // Blackboard::set_edit_mode configures the pointer tool back as the
    // target when leaving edit mode, which is the same as "not configured".
    if (target == nullptr || target == pointer_tool_) {
        reset_text_input_configuration();
        return;
    }
    text_input_target_ = target;
    text_input_max_length_ = maximum_length;
    text_input_allowed_flags_ = allowed_characters;
}

void C1WindowsDocument::reset_text_input_configuration() {
    text_input_target_ = nullptr;
    text_input_max_length_ = 0;
    text_input_allowed_flags_ = 0;
}

void C1WindowsDocument::clear_text_input_buffer() {
    text_input_buffer_[0] = '\0';
    text_input_buffer_length_ = 0;
}

bool C1WindowsDocument::text_input_character_allowed( char character, std::uint32_t allowed_flags) const {
    // SFCDoc::UpdateWorld @ 0x00432850: each flag admits one class, tested
    // with strchr against the executable's own character sets.
    const auto in_set = [character](const char* set) {
        return character != '\0' && std::strchr(set, character) != nullptr;
    };
    if ((allowed_flags & 0x01u) != 0 &&
        in_set("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ")) {
        return true;
    }
    if ((allowed_flags & 0x02u) != 0 && character == ' ') {
        return true;
    }
    if ((allowed_flags & 0x04u) != 0 && character == '?') {
        return true;
    }
    if ((allowed_flags & 0x08u) != 0 && character == '!') {
        return true;
    }
    if ((allowed_flags & 0x10u) != 0 && in_set("?!.,:/\\\x9c$%&*")) {
        return true;
    }
    return (allowed_flags & 0x20u) != 0 && in_set("0123456789");
}

void C1WindowsDocument::commit_text_input() {
    // SFCDoc::UpdateWorld @ 0x0043262b: Return calls vtable slot 43 on the
    // text-input target with the typed buffer, then clears the buffer.
    // PointerTool's slot 43 is SetTextWithToolbarUpdate @ 0x00429860 (say
    // it); Blackboard's is FinalizeTextInput @ 0x0042cb00.
    const std::string text(text_input_buffer_.data(), text_input_buffer_length_);
    if (auto* blackboard =
            dynamic_cast<creatures1::brain::Blackboard*>(text_input_target_)) {
        WindowsBlackboardHost host(*this);
        blackboard->finalize_text_input(text, host, host);
    } else if (pointer_tool_ != nullptr) {
        C1MainFrame* frame = active_main_frame();
        C1WindowsView* view =
            frame == nullptr ? nullptr : active_c1_view(*frame);
        WindowsPointerToolRuntimeHost runtime(*this, view);
        // Not native: Enter with nothing typed (or only spaces) says nothing.
        // The native said it anyway -- an empty speech bubble over the hand,
        // and an empty word for every creature in earshot.  Only the typing
        // bubble, if one is up, is put away (an empty text with no bubble
        // up would make one).
        if (LC_FIX(32) && text.find_first_not_of(' ') == std::string::npos) {
            if (pointer_tool_->persistent_bubble != nullptr) {
                pointer_tool_->set_persistent_bubble_text({}, runtime);
            }
        } else {
            pointer_tool_->set_text_with_toolbar_update(text, runtime);
        }
    }
    clear_text_input_buffer();
}

void C1WindowsDocument::erase_last_text_input_character() {
    if (text_input_buffer_length_ != 0) {
        --text_input_buffer_length_;
        text_input_buffer_[text_input_buffer_length_] = '\0';
    }
}

void C1WindowsDocument::append_text_input_character(char character) {
    // Native @ 0x004328d8 bounds the store at 0x50; the caller has already
    // checked the target's maximum length.
    if (text_input_buffer_length_ + 1 < text_input_buffer_.size()) {
        text_input_buffer_[text_input_buffer_length_++] = character;
        text_input_buffer_[text_input_buffer_length_] = '\0';
    }
}

void C1WindowsDocument::update_text_input_target() {
    // SFCDoc::UpdateWorld @ 0x00432679: after every edit, vtable slot 44 on
    // the target with the typed buffer.  PointerTool's slot 44 is
    // SetPersistentBubbleText @ 0x00429960; Blackboard's is
    // SetCurrentWordText @ 0x0042cb70.
    const std::string_view text(text_input_buffer_.data(),
                                text_input_buffer_length_);
    if (auto* blackboard =
            dynamic_cast<creatures1::brain::Blackboard*>(text_input_target_)) {
        WindowsBlackboardHost host(*this);
        blackboard->set_current_word_text(text, host);
        return;
    }
    if (pointer_tool_ == nullptr) {
        return;
    }
    C1MainFrame* frame = active_main_frame();
    C1WindowsView* view =
        frame == nullptr ? nullptr : active_c1_view(*frame);
    WindowsPointerToolRuntimeHost runtime(*this, view);
    pointer_tool_->set_persistent_bubble_text(text, runtime);
}


void C1WindowsDocument::update_selected_creature_follow_viewport() {
    // UpdateSelectedCreatureFollowViewport @ 004176e0 is CEyeView-owned; the
    // document only forwards the tick to the view that exists.
    if (eye_view_ != nullptr) {
        creatures1::ui::update_selected_creature_follow_viewport(*eye_view_);
    }
}


std::size_t C1WindowsDocument::execute_running_macro(std::size_t index) {
    // SFCDoc::UpdateWorld @ 00432770 walks g_running_macro_slots and calls
    // Macro::ExecuteInterpreter on each one, re-reading the count every
    // iteration so a macro that removes itself is handled.  Until this was
    // bound, a script only ever got the commands it could reach inside its
    // one start_execution call: the interpreter returns to its caller
    // whenever a command yields (for example `wait` or `over`), and
    // nothing ever resumed it. Conditional branch skips do not yield.
    if (index >= creatures1::scripting::g_running_macros.size()) {
        return index + 1;
    }
    creatures1::scripting::Macro* macro =
        creatures1::scripting::g_running_macros[index];
    if (macro == nullptr) {
        return index + 1;
    }
    // Removals during the turn move the next slot down with the list.
    creatures1::scripting::g_running_macro_scheduler_next = index + 1;
    WindowsMacroHost host(*this);
    // Read before the turn: the Macro may end and delete itself during it.
    creatures1::objects::Object* const owner =
        macro->object_context.script_owner;
    {
        const std::uint32_t owner_classifier =
            owner != nullptr && creatures1::common::lab_trace_enabled(
                                    creatures1::common::LabTrace::camera)
                ? owner->classifier_base()
                : 0;
        const creatures1::common::LabTraceContext trace_context(
            "turn owner=%p clas=%u %u %u", static_cast<void*>(owner),
            (owner_classifier >> 24) & 0xffu, (owner_classifier >> 16) & 0xffu,
            (owner_classifier >> 8) & 0xffu);
        macro->execute_interpreter(host.interpreter_bindings());
    }
    if (creatures1::common::lab_trace_enabled(
            creatures1::common::LabTrace::scheduler)) {
        const auto& running = creatures1::scripting::g_running_macros;
        if (std::find(running.begin(), running.end(), macro) == running.end()) {
            creatures1::common::lab_trace(
                creatures1::common::LabTrace::scheduler,
                "script ended owner=%p", static_cast<void*>(owner));
        }
    }
    // An event held back while this script was paused on a prefixed command
    // (see execute_script_for_classifier) is applied now that the script has
    // had its turn.
    WindowsScriptExecutionHost scripts(*this, host);
    creatures1::scripting::apply_deferred_script_events(owner, scripts);
    const std::size_t next =
        creatures1::scripting::g_running_macro_scheduler_next;
    creatures1::scripting::g_running_macro_scheduler_next = 0;
    return next;
}

std::uint32_t C1WindowsDocument::creature_update_cohort() const {
    return creature_update_cohort_;
}

void C1WindowsDocument::set_creature_update_cohort(std::uint32_t cohort) {
    creature_update_cohort_ = cohort;
}

bool C1WindowsDocument::creature_tick_enabled(std::size_t index) const {
    auto* creature = dynamic_cast<creatures1::creatures::Creature*>(
        creature_at(index));
    if (creature == nullptr) {
        throw std::out_of_range("C1 creature registry index");
    }
    return creature->tick_enabled();
}

bool C1WindowsDocument::creature_is_dreaming(std::size_t index) const {
    auto* creature = dynamic_cast<const creatures1::creatures::Creature*>(
        creature_at(index));
    if (creature == nullptr) {
        throw std::out_of_range("C1 creature registry index");
    }
    return creature->instinct_runtime_state().dream_countdown != 0;
}

bool C1WindowsDocument::creature_is_alive(std::size_t index) const {
    auto* creature = dynamic_cast<const creatures1::creatures::Creature*>(
        creature_at(index));
    if (creature == nullptr) {
        throw std::out_of_range("C1 creature registry index");
    }
    return creature->life_state() ==
           creatures1::creatures::CreatureLifeState::alive;
}

namespace {

// SFCDoc::UpdateWorld reads the selected action as `(int)(char)` before
// comparing it with the Decision lobe's neuron count, so the id is a signed
// byte at this boundary even though the Creature keeps it widened.
int native_selected_action_index(
    const creatures1::creatures::Creature& creature) {
    return static_cast<signed char>(
        static_cast<std::uint8_t>(creature.selected_action_id()));
}

} // namespace

bool C1WindowsDocument::selected_action_is_in_range(std::size_t index) const {
    const auto* creature = dynamic_cast<const creatures1::creatures::Creature*>(
        creature_at(index));
    if (creature == nullptr || creature->brain() == nullptr) {
        return false;
    }
    return native_selected_action_index(*creature) <
           static_cast<int>(creature->brain()
                                ->lobe(static_cast<std::uint32_t>(
                                    creatures1::brain::StandardLobeIndex::
                                        decision))
                                .neuron_count_value());
}

void C1WindowsDocument::boost_selected_action_activation(std::size_t index) {
    // Native SFCDoc::UpdateWorld loads the byte boost, doubles it with
    // `add al, al`, then adds the result to the selected Decision-lobe
    // neuron. Lobe::add_neuron_activation supplies the final 0xff saturation.
    auto* creature = dynamic_cast<creatures1::creatures::Creature*>(
        creature_at(index));
    if (creature == nullptr || creature->brain() == nullptr) {
        return;
    }
    const int selected = native_selected_action_index(*creature);
    if (selected < 0) {
        // The native range check is a signed `<`, so a negative id passes it
        // and then indexes the neuron array from below.  That out-of-bounds
        // write is a native defect, not behaviour worth reproducing.
        return;
    }
    const std::uint8_t native_boost = static_cast<std::uint8_t>(
        creature->action_activation_boost() +
        creature->action_activation_boost());
    creature->brain()
        ->lobe(static_cast<std::uint32_t>(
            creatures1::brain::StandardLobeIndex::decision))
        .add_neuron_activation(static_cast<std::uint32_t>(selected),
                               native_boost);
}

void C1WindowsDocument::update_creature_brain(std::size_t index) {
    auto* creature = dynamic_cast<creatures1::creatures::Creature*>(
        creature_at(index));
    if (creature == nullptr || creature->brain() == nullptr) {
        return;
    }
    creature->brain()->update(creature->biochemistry_tick());
    if (creatures1::brain::brain_recording_enabled()) {
        // Lab only (C1_BRAIN_RECORD): one frame after each brain update.
        const auto& skeleton = creature->skeleton();
        creatures1::brain::BrainRecordContext context;
        context.world_tick = world_tick_count();
        context.moniker = skeleton.genome_source_filename;
        context.x = skeleton.down_foot_x;
        context.y = skeleton.down_foot_y;
        context.action =
            static_cast<std::uint8_t>(creature->selected_action_id());
        const auto& drive_levels =
            creature->control_state().goal_direction_drive_levels;
        for (std::size_t drive = 0; drive < context.drives.size(); ++drive) {
            context.drives[drive] = drive_levels[drive];
        }
        context.flags = static_cast<std::uint8_t>(
            (creature->is_asleep() ? 1 : 0) |
            (creature->instinct_runtime_state().dream_countdown != 0 ? 2 : 0) |
            ((static_cast<unsigned>(creature->genome_life_stage()) & 7u) << 2) |
            ((static_cast<unsigned>(creature->genome_sex()) & 3u) << 5));
        const auto moniker = skeleton.genome_source_filename;
        context.load_genome = [this, moniker]() {
            auto& files = genome_files();
            for (const std::string& path : {files.secondary_genetics_path(moniker),
                                            files.primary_genetics_path(moniker)}) {
                if (files.regular_file_exists(path)) {
                    try {
                        return files.read_file(path);
                    } catch (const std::exception&) {
                    }
                }
            }
            return std::vector<std::uint8_t>{};
        };
        if (auto* biochemistry = creature->biochemistry()) {
            context.biochemistry = biochemistry;
            const auto& states = biochemistry->chemical_states();
            for (std::size_t chemical = 0; chemical < states.size(); ++chemical) {
                context.chemicals[chemical] = states[chemical].concentration;
            }
            // The 'B' record: receptors, emitters, reactions as loaded.
            auto& out = context.chemistry;
            out.push_back(static_cast<std::uint8_t>(biochemistry->receptor_gene_count()));
            for (std::uint32_t i = 0; i < biochemistry->receptor_gene_count(); ++i) {
                const auto& r = biochemistry->receptor_records()[i];
                out.insert(out.end(), {r.target_domain, r.tissue_index, r.locus_index,
                                       r.chemical_index, r.threshold, r.nominal, r.gain,
                                       r.flags});
            }
            out.push_back(static_cast<std::uint8_t>(biochemistry->emitter_gene_count()));
            for (std::uint32_t i = 0; i < biochemistry->emitter_gene_count(); ++i) {
                const auto& e = biochemistry->emitter_records()[i];
                out.insert(out.end(), {e.target_domain, e.tissue_index, e.locus_index,
                                       e.chemical_index, e.threshold, e.emission_period,
                                       e.emission_amount, e.flags});
            }
            out.push_back(static_cast<std::uint8_t>(biochemistry->reaction_gene_count()));
            for (std::uint32_t i = 0; i < biochemistry->reaction_gene_count(); ++i) {
                const auto& r = biochemistry->reaction_records()[i];
                out.insert(out.end(), {r.reactant_1_amount, r.reactant_1_chemical,
                                       r.reactant_2_amount, r.reactant_2_chemical,
                                       r.product_1_amount, r.product_1_chemical,
                                       r.product_2_amount, r.product_2_chemical,
                                       r.tick_rate_selector});
            }
        }
        for (const auto& row : creature->goal_direction_weight_matrix()) {
            context.goal_matrix.insert(context.goal_matrix.end(), row.begin(), row.end());
        }
        for (std::size_t i = 0;
             i < creatures1::creatures::Creature::kLearnedWordRecordCount; ++i) {
            const auto& record = creature->learned_word_record(i);
            context.words.push_back(
                {std::string(record.recognized_word,
                             strnlen(record.recognized_word, sizeof(record.recognized_word))),
                 std::string(record.response_word,
                             strnlen(record.response_word, sizeof(record.response_word))),
                 record.reinforcement});
        }
        creatures1::world::WorldRect bounds{};
        if (auto* hand = pointer_tool(); hand != nullptr && hand->get_bounds(&bounds)) {
            context.hand_x = (bounds.min_x + bounds.max_x) / 2;
            context.hand_y = (bounds.min_y + bounds.max_y) / 2;
        }
        if (skeleton.motion_link != nullptr) {
            context.attended_object =
                creatures1::objects::handle_of(skeleton.motion_link);
            if (skeleton.motion_link->get_bounds(&bounds)) {
                context.attended_x = (bounds.min_x + bounds.max_x) / 2;
                context.attended_y = (bounds.min_y + bounds.max_y) / 2;
            }
            context.attention_classifier =
                skeleton.motion_link->classifier_base();
            const auto& records = creature->attention_records();
            for (std::size_t slot = 0; slot < records.size(); ++slot) {
                if (records[slot].target == skeleton.motion_link) {
                    context.attention_slot = static_cast<std::int8_t>(slot);
                    break;
                }
            }
        }
        creatures1::brain::record_brain_frame(creature, *creature->brain(),
                                              context);
    }
}

void C1WindowsDocument::update_creature_biochemistry(std::size_t index) {
    auto* creature = dynamic_cast<creatures1::creatures::Creature*>(
        creature_at(index));
    if (creature == nullptr || creature->biochemistry() == nullptr) {
        return;
    }
    creature->biochemistry()->update(creature->biochemistry_tick());
}

void C1WindowsDocument::update_creature_action_selection(std::size_t index) {
    auto* creature = dynamic_cast<creatures1::creatures::Creature*>(
        creature_at(index));
    if (creature == nullptr) {
        return;
    }
    WindowsCreatureAttentionHost attention(*this);
    WindowsCreatureSpeechHost speech(*this);
    WindowsCreatureSpeechPhraseHost phrase(*this);
    creature->update_action_selection(attention, *this, phrase, speech);
}

void C1WindowsDocument::increment_creature_biochemistry_tick(std::size_t index) {
    auto* creature = dynamic_cast<creatures1::creatures::Creature*>(
        creature_at(index));
    if (creature == nullptr) {
        throw std::out_of_range("C1 creature registry index");
    }
    creature->increment_biochemistry_tick();
}

void C1WindowsDocument::process_creature_dreaming(std::size_t index) {
    auto* creature = dynamic_cast<creatures1::creatures::Creature*>(
        creature_at(index));
    if (creature == nullptr) {
        throw std::out_of_range("C1 creature registry index");
    }
    creature->process_dreaming(creature == selected_creature());
}

bool C1WindowsDocument::sound_manager_available() const {
    return g_active_sound_manager != nullptr;
}

creatures1::world::ViewportBounds C1WindowsDocument::sound_viewport() const {
    if (headless_hand_set()) {
        // A headless scripted run: a 640 x 480 viewport with the hand at
        // its top left corner, whatever the window shows, so that what is
        // "on screen" does not depend on the machine.
        return {headless_hand_x(), headless_hand_y(), headless_hand_x() + 640,
                headless_hand_y() + 480};
    }
    if (renderer_ == nullptr) {
        return {0, 0, creatures1::world::kWorldWidth,
                creatures1::world::kWorldHeight};
    }
    return {renderer_->viewport_left(), renderer_->viewport_top(),
            renderer_->viewport_right(), renderer_->viewport_bottom()};
}

bool C1WindowsDocument::sounds_muted() const { return sound_muted(); }

std::uint32_t C1WindowsDocument::sound_settings_for_macro() const {
    if (world_view_ != nullptr) {
        return world_view_->sound_settings_for_macro();
    }
    // The native SFC view exists before the macro host is used.  Keep a
    // deterministic fallback for early construction and teardown paths.
    return (sounds_muted() ? 0u : 1u) | 2u;
}


creatures1::sound::SoundManager& C1WindowsDocument::sound_manager() {
    if (g_active_sound_manager == nullptr) {
        throw std::logic_error("C1 sound manager is not initialized");
    }
    return *g_active_sound_manager;
}

bool C1WindowsDocument::debug_console_available() const { return false; }


void C1WindowsDocument::log_sound_event( creatures1::objects::ObjectSoundPlaybackHost::LogEvent event, creatures1::sound::SoundId sound_id, int value) {
    static_cast<void>(event);
    static_cast<void>(sound_id);
    static_cast<void>(value);
}

const char* C1WindowsDocument::find_character(const char* text, unsigned char character) const {
    return creatures1::platform::c1_multibyte_find_character(text,
                                                              character);
}

const char* C1WindowsDocument::find_substring(const char* text, const char* fragment) const {
    return creatures1::platform::c1_multibyte_find_substring(text,
                                                               fragment);
}

const char* C1WindowsDocument::next_character(const char* text) const {
    return creatures1::platform::c1_multibyte_next_character(text);
}

int C1WindowsDocument::compare_strings(const char* left, const char* right) const {
    return creatures1::platform::c1_multibyte_compare_strings(left, right);
}

void C1WindowsDocument::copy_string(char* destination, std::size_t destination_capacity, const char* source) const {
    creatures1::platform::c1_multibyte_copy_string(
        destination, destination_capacity, source);
}

void C1WindowsDocument::append_string(char* destination, std::size_t destination_capacity, const char* source) const {
    creatures1::platform::c1_multibyte_append_string(
        destination, destination_capacity, source);
}

bool C1WindowsDocument::contains(const creatures1::platform::Rectangle& rectangle, std::int32_t x, std::int32_t y) const {
    return x >= rectangle.left && x < rectangle.right &&
           y >= rectangle.top && y < rectangle.bottom;
}

void C1WindowsDocument::update_sound_system() {
    if (g_active_sound_manager != nullptr) {
        g_active_sound_manager->update();
    }
}

std::uint32_t C1WindowsDocument::ambient_sound_cooldown_ticks() const {
    return ambient_sound_cooldown_ticks_;
}

void C1WindowsDocument::set_ambient_sound_cooldown_ticks(std::uint32_t ticks) {
    ambient_sound_cooldown_ticks_ = ticks;
}

bool C1WindowsDocument::sound_muted() const {
    return semantic_document_ != nullptr && semantic_document_->mute_setting;
}

std::uint32_t C1WindowsDocument::random_ambient_sound_index() {
    return static_cast<std::uint32_t>(std::rand());
}

std::uint32_t C1WindowsDocument::ambient_sound_descriptor_override() const {
    return g_active_sound_manager == nullptr
               ? 0
               : g_active_sound_manager->sound_descriptor_override();
}

bool C1WindowsDocument::sound_mixer_ready() const {
    return g_active_sound_manager != nullptr &&
           g_active_sound_manager->backend_ready() &&
           !g_active_sound_manager->mixer_suspended();
}

bool C1WindowsDocument::load_ambient_sound(std::uint32_t sound_id) {
    return g_active_sound_manager != nullptr &&
           g_active_sound_manager->find_or_load_cache_entry(sound_id) !=
               nullptr;
}

void C1WindowsDocument::start_ambient_sound(std::uint32_t sound_id) {
    if (g_active_sound_manager == nullptr) {
        return;
    }
    auto* cached = g_active_sound_manager->find_or_load_cache_entry(sound_id);
    if (cached != nullptr) {
        g_active_sound_manager->start_channel(cached, 0, 0, false);
    }
}

bool C1WindowsDocument::advance_smooth_scroll() {
    if (renderer_ == nullptr) {
        return false;
    }
    return renderer_->advance_smooth_scroll();
}

bool C1WindowsDocument::selected_creature_in_safe_area() const {
    return renderer_ != nullptr &&
           renderer_->is_selected_creature_within_safe_area();
}

void C1WindowsDocument::set_manual_navigation_safe_frame_count( std::uint32_t frame_count) {
    manual_navigation_safe_frame_count_ = frame_count;
    set_world_view_safe_frame(world_view_, frame_count);
}

void C1WindowsDocument::follow_selected_creature_viewport() {
    if (renderer_ != nullptr) {
        renderer_->follow_selected_creature_viewport();
    }
}

std::uint32_t C1WindowsDocument::world_tick_phase() const { return world_tick_phase_; }


void C1WindowsDocument::set_world_tick_phase(std::uint32_t phase) {
    world_tick_phase_ = phase;
}

namespace {
// Not native: which of dispatch_world_tick_phase's five subsystems ran
// long (LabTrace::timing) -- Document::update_world's own breakdown only
// times the dispatch as one "phase" bucket; this is the next level down.
constexpr double kSlowPhaseTraceThresholdMs = 10.0;

void trace_if_slow_phase(const char* name, std::uint32_t phase,
                         std::chrono::steady_clock::time_point start) {
    const double ms = std::chrono::duration<double, std::milli>(
                          std::chrono::steady_clock::now() - start)
                          .count();
    if (ms >= kSlowPhaseTraceThresholdMs) {
        creatures1::common::lab_trace(
            creatures1::common::LabTrace::timing,
            "slow tick-phase: %s took %.1fms (world phase %u)", name, ms,
            phase);
    }
}
} // namespace

void C1WindowsDocument::dispatch_world_tick_phase(std::uint32_t phase) {
    // SFCDoc::UpdateWorld @ 004324e0 dispatches through the sixteen-entry
    // table at 0x00454640 with `call [phase*4 + 0x454640]`, unconditionally
    // and with no null check.  Four of the sixteen slots hold the no-op
    // `guard_check_icall` thunk, so those phases genuinely do nothing.
    //
    //   0, 4, 8, 12 -> ProcessQueuedObjectEventsAndStimuli @ 00432d20
    //   1, 5, 9, 13 -> UpdateAllCreatureBrainInputs         @ 00432ee0
    //   2, 10       -> UpdateAllCreaturePerceptionAndAttention @ 00433020
    //   7           -> UpdateAllCreatureDriveThresholdStates   @ 00432ce0
    //   15          -> AdvanceBacteriumServicePhase            @ 00433310
    //   3, 6, 11, 14 -> idle
    {
        WindowsCreatureWorldUpdateHost trace_host(*this);
        creatures1::creatures::trace_all_creature_click_parts(trace_host);
    }
    const auto start = std::chrono::steady_clock::now();
    switch (phase) {
    case 0:
    case 4:
    case 8:
    case 12: {
        WindowsObjectEventRuntime runtime(*this);
        event_scheduler_.process_queued_events(
            runtime, static_cast<std::int32_t>(world_tick_count()));
        trace_if_slow_phase("object events and stimuli", phase, start);
        return;
    }
    case 1:
    case 5:
    case 9:
    case 13: {
        WindowsCreatureWorldUpdateHost host(*this);
        creatures1::creatures::update_all_creature_brain_inputs(host);
        trace_if_slow_phase("creature brain inputs", phase, start);
        return;
    }
    case 2:
    case 10: {
        WindowsCreatureWorldUpdateHost host(*this);
        creatures1::creatures::update_all_creature_perception_and_attention(
            host);
        trace_if_slow_phase("creature perception and attention", phase,
                            start);
        return;
    }
    case 7:
        run_creature_drive_threshold_phase(*this);
        trace_if_slow_phase("creature drive thresholds", phase, start);
        return;
    case 15: {
        WindowsBacteriumServiceHost host(*this);
        creatures1::world::advance_bacterium_service_phase(host);
        trace_if_slow_phase("bacterium service", phase, start);
        return;
    }
    default:
        // Phases 3, 6, 11 and 14 are the table's no-op slots.
        return;
    }
}

void C1WindowsDocument::begin_deferred_dirty_rectangles() {
    if (renderer_ != nullptr) {
        renderer_->begin_deferred_dirty_rectangles();
    }
}

void C1WindowsDocument::flush_deferred_dirty_rectangles() {
    // This used to Invalidate the whole view, which made every world tick
    // repaint the entire viewport and rendered the dirty-rectangle machinery
    // pointless.  Native presents only the rectangles the tick actually
    // queued.
    const TickDrawScope draw_timing;
    if (renderer_ != nullptr) {
        renderer_->flush_deferred_dirty_rectangles();
    }
}

std::size_t C1WindowsDocument::selected_creature_count() const {
    return selection_.size();
}

void C1WindowsDocument::set_world_tick_count(std::uint32_t count) {
    world_tick_count_ = count;
    creatures1::common::lab_trace_set_world_tick(count);
}

void C1WindowsDocument::publish_periodic_score_to_embedded_control(
    const creatures1::application::DocumentScore& score) {
    // NotifyDDEScoreChanged @ 0042f740 is the same call SFCDoc::UpdateWorld
    // @ 004324e0 makes on the periodic tick.  It is a notification, not a
    // payload: embedded record 8 is invoked at DISPID 1 with a VT_BOOL return
    // and two fixed I4 arguments, and the kit reads the score itself.  The
    // score parameter is therefore deliberately unused here.
    static_cast<void>(score);
    notify_score_kit();
}

void C1WindowsDocument::notify_score_kit() {
    C1MainFrame* frame = active_main_frame();
    if (frame == nullptr) {
        return;
    }
    constexpr std::size_t kScoreNotifyKitIndex = 8;
    COleDispatchDriver& driver =
        frame->embedded_kit_dispatch(kScoreNotifyKitIndex);
    if (driver.m_lpDispatch == nullptr) {
        return;
    }
    // The call shape is shared with FlushFuneralKitDocumentStateWords
    // @ 00435c10: a data-kind header and one payload.  Here the native's
    // payload is the address of the literal string "Dummy" at 00458170, passed
    // as a VT_I4 the kit never dereferences, so zero carries the same meaning.
    invoke_kit_communicate(
        driver,
        {creatures1::application::embedded_kit_message_header(
             creatures1::application::EmbeddedKitMessageKind::data,
             creatures1::application::kEmbeddedKitDataCode),
         0});
}


std::uint32_t C1WindowsDocument::current_time_ms() const { return GetTickCount(); }


std::uint32_t C1WindowsDocument::autosave_interval_ms() const {
    return g_active_app_state == nullptr
               ? 360000
               : g_active_app_state->autosave_interval_ms;
}

void C1WindowsDocument::broadcast_embedded_control_state(std::uint32_t state) {
    C1MainFrame* frame = active_main_frame();
    if (frame == nullptr) {
        return;
    }
    // The recovered broadcast walks all twenty slots and invokes DISPID 1
    // only where the slot holds an IDispatch.  The walk and the null guard
    // are application policy; the COM invoke is this boundary.
    class FrameKitControl final
        : public creatures1::application::EmbeddedKitControlApi {
    public:
        explicit FrameKitControl(C1MainFrame& frame) : frame_(frame) {}

        bool has_dispatch(std::size_t tool_index) const override {
            return frame_.embedded_kit_dispatch(tool_index).m_lpDispatch !=
                   nullptr;
        }

        bool send_kit_message(
            std::size_t tool_index,
            const creatures1::application::EmbeddedKitMessage& message)
            override {
            return invoke_kit_communicate(
                frame_.embedded_kit_dispatch(tool_index), message);
        }

    private:
        C1MainFrame& frame_;
    } control(*frame);

    creatures1::application::broadcast_embedded_control_state(
        control, static_cast<std::uint8_t>(state));
}


std::string C1WindowsDocument::capture_main_window_title() const {
    CWnd* main_window = AfxGetMainWnd();
    if (main_window == nullptr || main_window->GetSafeHwnd() == nullptr) {
        return {};
    }
    CStringA title;
    main_window->GetWindowTextA(title);
    return std::string(title.GetString(), title.GetLength());
}

void C1WindowsDocument::set_temporary_main_window_title() {
    CWnd* main_window = AfxGetMainWnd();
    if (main_window != nullptr && main_window->GetSafeHwnd() != nullptr) {
        main_window->SetWindowTextA("Creatures");
    }
}

void C1WindowsDocument::set_application_busy(bool busy) {
    if (busy) {
        AfxGetApp()->BeginWaitCursor();
    } else {
        AfxGetApp()->EndWaitCursor();
    }
}

bool C1WindowsDocument::save_for_autosave( creatures1::application::Document& document) {
    if (semantic_document_.get() != &document) {
        log_world_save_failure(nullptr, "semantic document mismatch");
        return false;
    }
    CString path;
    if (g_active_world_save_path != nullptr &&
        !g_active_world_save_path->empty()) {
        path = CString(g_active_world_save_path->c_str());
    } else {
        path = GetPathName();
    }
    if (path.IsEmpty()) {
        log_world_save_failure(nullptr, "missing world path");
        return false;
    }
    const CStringA native_path(path);
    try {
        return document.save(
            *this,
            std::string_view(native_path.GetString(), native_path.GetLength()));
    } catch (const std::exception& error) {
        log_world_save_failure(native_path.GetString(), error.what());
        throw;
    } catch (CException* error) {
        char message[512] = {};
        if (error != nullptr) {
            error->GetErrorMessage(message, sizeof(message));
            error->Delete();
        }
        const char* reason =
            message[0] == '\0' ? "MFC archive exception" : message;
        log_world_save_failure(native_path.GetString(), reason);
        throw std::runtime_error(reason);
    } catch (...) {
        log_world_save_failure(native_path.GetString(), "unknown exception");
        throw;
    }
}

void C1WindowsDocument::restore_main_window_title(std::string_view title) {
    CWnd* main_window = AfxGetMainWnd();
    if (main_window != nullptr && main_window->GetSafeHwnd() != nullptr) {
        main_window->SetWindowTextA(CStringA(std::string(title).c_str()));
    }
}

void C1WindowsDocument::kill_world_update_timer() {
    // neorender: timer 1 is the main frame's world clock.
    C1MainFrame* frame = active_main_frame();
    if (frame == nullptr) {
        frame = DYNAMIC_DOWNCAST(C1MainFrame, AfxGetMainWnd());
    }
    if (frame != nullptr) {
        frame->stop_world_clock();
    }
}

bool C1WindowsDocument::initialize_framework_new_document( creatures1::application::Document& /*document*/) {
    SetModifiedFlag(FALSE);
    return true;
}

bool C1WindowsDocument::initialize_game_palette() {
    ensure_resource_hosts();
    if (palette_platform_ == nullptr || palette_files_ == nullptr) {
        return false;
    }
    // A new palette changes every indexed image's colours.
    forget_sdl_textures();
    return creatures1::display::initialize_game_palette(
        game_palette_, *palette_files_, *palette_platform_,
        resource_paths_[kPaletteDirectoryIndex]);
}

void C1WindowsDocument::seed_random_from_current_time() {
    std::srand(static_cast<unsigned>(std::time(nullptr)));
}

void C1WindowsDocument::load_charset_data() {
    ensure_resource_hosts();
    if (resources_ != nullptr) {
        creatures1::display::load_charset_data(
            charset_, image_cache_, *resources_,
            resource_paths_[kImageDirectoryIndex]);
    }
}

void C1WindowsDocument::create_legacy_world() {
    ensure_resource_hosts();
    world_runtime_ = std::make_unique<creatures1::world::WorldRuntime>();
    creatures1::scripting::initialize_script_definition_table();

    world_runtime_->map_data().initialize_new_world(
        creatures1::world::kInitialWorldRooms.data(),
        creatures1::world::kInitialWorldRooms.size(), nullptr);

    if (resources_ != nullptr) {
        creatures1::display::Gallery* background =
            creatures1::display::acquire_gallery(
                0x6b636142, 0, 0x1d0, false,
                secondary_resource_directory(kImageDirectoryIndex),
                resource_paths_[kImageDirectoryIndex], *resources_,
                *world_runtime_);
        world_runtime_->map_data().set_background_gallery(background);
    }
}

void C1WindowsDocument::create_pointer_tool( const creatures1::application::PointerToolInitialization& init) {
    if (world_runtime_ == nullptr) {
        return;
    }
    // SFCDoc::DeleteContents deletes every non-scenery registry entry, the
    // pointer tool included, so the world runtime owns it exactly like any
    // other object and the document only keeps a borrowed view.
    auto owned_tool = std::make_unique<creatures1::ui::PointerTool>(
        init.sprite_file_id, init.header_record_index, init.image_count,
        init.cache_protected, init.initial_x, init.initial_y,
        init.render_plane, init.bounds_flags, init.classifier,
        init.click_event_selector, init.reserved_word_0,
        init.reserved_word_1, init.interaction_event_flags, *this);
    pointer_tool_ = owned_tool.get();
    world_runtime_->adopt_non_scenery_object(std::move(owned_tool));
    pointer_tool_->cursor_hotspot_offset_x = 2;
    pointer_tool_->cursor_hotspot_offset_y = 2;
    pointer_tool_->initialize_unbounded_object_placement(*this);
}

void C1WindowsDocument::install_builtin_script( creatures1::scripting::ScriptClassifier classifier, std::string_view text) {
    (void)creatures1::scripting::install_script_text_for_classifier(
        classifier, text, false, *this);
}

std::uint32_t C1WindowsDocument::world_update_timer_interval_ms() const {
    return world_update_timer_interval_ms_;
}

void C1WindowsDocument::set_world_update_timer_interval_ms( std::uint32_t interval_ms) {
    world_update_timer_interval_ms_ = interval_ms;
}

bool C1WindowsDocument::has_main_frame() const {
    // SFCDoc::OnOpenDocument @ 0x004309a0 tests g_CMainFrame, which the frame
    // publishes when it is constructed.  AfxGetMainWnd reads CWinApp's
    // m_pMainWnd, and MFC only sets that later, in InitialUpdateFrame -- so
    // asking it here reports "no frame" for the whole of document open, and
    // the world update timer is never armed at all.
    const C1MainFrame* frame = active_main_frame();
    return frame != nullptr && frame->GetSafeHwnd() != nullptr;
}

void C1WindowsDocument::arm_world_update_timer(std::uint32_t interval_ms) {
    C1MainFrame* frame = active_main_frame();
    if (frame != nullptr) {
        frame->set_world_clock(interval_ms);  // timer 1 (neorender)
    }
}

void C1WindowsDocument::report_archive_not_loading() {
    // Not a debug assertion: DeserializeScriptsForClassifier @ 0041a8e0 calls
    // AfxThrowArchiveException with cause 4, CArchiveException::writeOnly,
    // naming the archive file.  A read attempted on a write-only archive is a
    // hard error in the shipped image, so it stays one here.
    AfxThrowArchiveException(CArchiveException::writeOnly, GetPathName());
}


bool C1WindowsDocument::confirm_script_replacement( creatures1::scripting::ScriptClassifier classifier, std::string_view /*old_text*/, std::string_view /*new_text*/) {
    // InstallScriptTextForClassifier @ 0x0041a440: a `scrp` that would change
    // an existing script asks first.  The world is paused while the box is
    // up if it was running, and put back as it was afterwards; only Yes
    // replaces.  This used to answer No unconditionally, so re-injecting an
    // updated COB silently kept the old scripts.
    // Test option C1_HEADLESS_SCRIPT: nobody can answer the box in a headless
    // run, so the scripted player's answer is Yes.
    if (std::getenv("C1_HEADLESS_SCRIPT") != nullptr) {
        return true;
    }
    CString prompt;
    prompt.Format(
        "A script for the classifier %d %d %d %d already exists in the "
        "Scriptorium. Are you sure you want to replace it?",
        static_cast<int>(classifier.family), static_cast<int>(classifier.genus),
        static_cast<int>(classifier.species),
        static_cast<int>(classifier.event));

    const bool was_running = world_timer_is_armed();
    if (was_running) {
        creatures1::application::service_world_update_timer(*this);
    }
    CWnd* main_window = AfxGetMainWnd();
    const int answer =
        main_window != nullptr
            ? main_window->MessageBox(prompt, "Duplicate Script",
                                      MB_YESNO | MB_ICONQUESTION)
            : ::MessageBoxA(nullptr, prompt, "Duplicate Script",
                            MB_YESNO | MB_ICONQUESTION);
    if (was_running && !world_timer_is_armed()) {
        creatures1::application::arm_world_update_timer(*this);
    }
    return answer == IDYES;
}

void C1WindowsDocument::report_script_table_full() {
    // Recovered InstallScriptTextForClassifier @ 0041a440: when the 2000-entry
    // script table is full it loads string 0xef34 and shows it with MB_OK.
    // 61236 is "The Scriptorium is full, no more object scripts can be added."
    AfxMessageBox(static_cast<UINT>(61236), MB_OK, 0);
}


creatures1::display::Gallery* C1WindowsDocument::acquire_gallery( std::uint32_t sprite_file_id, int header_record_index, std::uint32_t image_count, bool cache_protected) {
    ensure_resource_hosts();
    if (resources_ == nullptr || world_runtime_ == nullptr) {
        return nullptr;
    }
    return creatures1::display::acquire_gallery(
        sprite_file_id, header_record_index, image_count, cache_protected,
        secondary_resource_directory(kImageDirectoryIndex),
        resource_paths_[kImageDirectoryIndex], *resources_,
        *world_runtime_);
}

creatures1::objects::EntityRegistryHost& C1WindowsDocument::entity_registry() {
    return *world_runtime_;
}

void C1WindowsDocument::update_movement_bounds( creatures1::objects::SimpleObject& object) {
    object.update_movement_bounds(*this);
}

creatures1::objects::ObjectRenderableSetHost& C1WindowsDocument::renderables() {
    return *world_runtime_;
}

// --- SimpleObjectBubbleHost -----------------------------------------------

int C1WindowsDocument::viewport_left() const {
    return renderer_viewport_left();
}

int C1WindowsDocument::viewport_right() const {
    return renderer_viewport_left() + renderer_viewport_width();
}

creatures1::objects::BubbleConstructionHost&
C1WindowsDocument::bubble_construction() {
    return *this;
}

void C1WindowsDocument::adopt_speech_bubble(
    std::unique_ptr<creatures1::objects::Bubble> bubble) {
    if (world_runtime_ != nullptr && bubble != nullptr) {
        world_runtime_->adopt_non_scenery_object(std::move(bubble));
    }
}

void C1WindowsDocument::adopt_sleep_indicator(
    std::unique_ptr<creatures1::objects::SimpleObject> indicator) {
    if (world_runtime_ != nullptr && indicator != nullptr) {
        world_runtime_->adopt_non_scenery_object(std::move(indicator));
    }
}

bool C1WindowsDocument::burble_is_enabled() const {
    HKEY key = nullptr;
    std::uint32_t value = 0;
    if (creatures1::platform::open_c1_secondary_registry(key, KEY_READ)) {
        creatures1::platform::read_registry_dword(key, "Burble", value);
        RegCloseKey(key);
    }
    return value != 0;
}

// --- EntityRasterHost -----------------------------------------------------

std::uint8_t* C1WindowsDocument::current_image_pixels(
    creatures1::objects::Entity& entity, int& out_width, int& out_height) {
    out_width = 0;
    out_height = 0;
    creatures1::display::Gallery* gallery = entity.gallery();
    if (gallery == nullptr || resources_ == nullptr) {
        return nullptr;
    }
    if (gallery->images == nullptr ||
        entity.current_image_index() >= gallery->image_count) {
        return nullptr;
    }

    creatures1::display::Image& image =
        gallery->images[entity.current_image_index()];
    std::uint8_t* pixels = image.get_pixel_data(
        pixel_cache_, sprite_files_,
        sprite_file_search_paths(),
        *resources_);
    if (pixels == nullptr) {
        return nullptr;
    }
    // Both callers write into these pixels (fills and text); the text also
    // goes to the image's overlay, so S32 art still draws under it.
    image.mark_text_changed();
    out_width = image.width();
    out_height = image.height();
    return pixels;
}

std::uint8_t* C1WindowsDocument::current_image_text_overlay(
    creatures1::objects::Entity& entity) {
    creatures1::display::Gallery* gallery = entity.gallery();
    if (gallery == nullptr || gallery->images == nullptr ||
        entity.current_image_index() >= gallery->image_count) {
        return nullptr;
    }
    return gallery->images[entity.current_image_index()].text_overlay();
}

void C1WindowsDocument::preload_image(
    const creatures1::display::Image& image) {
    if (resources_ == nullptr) {
        return;
    }

    // Entity's preload walk is const because it only selects images.  The
    // cache operation itself is mutable state owned by the document.
    const_cast<creatures1::display::Image&>(image).get_pixel_data(
        pixel_cache_, sprite_files_,
        sprite_file_search_paths(),
        *resources_);
}

const std::uint8_t* C1WindowsDocument::charset_glyph_rows(
    std::uint8_t character_code) const {
    // 128 glyphs of 12 rows by 6 columns fill the 0x2400-byte raster block.
    constexpr std::size_t kGlyphStride = 12 * 6;
    const std::size_t offset =
        static_cast<std::size_t>(character_code) * kGlyphStride;
    if (offset + kGlyphStride > charset_.glyph_raster_data.size()) {
        return nullptr;
    }
    return charset_.glyph_raster_data.data() + offset;
}

int C1WindowsDocument::charset_glyph_advance_width(
    std::uint8_t character_code) const {
    return character_code < charset_.glyph_advance_widths.size()
               ? static_cast<int>(
                     charset_.glyph_advance_widths[character_code])
               : 0;
}

// --- BubbleRedrawHost / BubbleTextHost ------------------------------------

void C1WindowsDocument::invoke_bubble_deleting(
    creatures1::objects::Bubble& bubble, std::uint32_t deletion_flags) {
    // Bubble::Tick @ 0042a4c0 calls the deleting destructor
    // (~Bubble_Deleting @ 00429d60, flags 1): the bubble is freed on the spot
    // and ~Object drops it from the object registries.  Leaving this empty
    // kept every expired bubble alive, so speech boxes piled up in the world
    // and were saved with it.  A bubble still under construction is not yet
    // owned by the runtime and has nothing to release.
    static_cast<void>(deletion_flags);
    if (world_runtime_ != nullptr &&
        world_runtime_->owns_non_scenery_object(bubble)) {
        world_runtime_->destroy_world_object(bubble);
    }
}

void C1WindowsDocument::redraw_after_bubble_deleting(
    const creatures1::world::WorldRect& bubble_bounds) {
    queue_renderer_dirty_world_rect(bubble_bounds);
}

std::uint16_t C1WindowsDocument::measure_bubble_text_width(
    std::string_view text) const {
    // The native walks the multibyte string adding each glyph advance plus a
    // one-pixel gap, which is what Entity's own glyph loop then steps by.
    unsigned int width = 0;
    for (const char character : text) {
        if (character == '\0') {
            break;
        }
        width += static_cast<unsigned int>(charset_glyph_advance_width(
                     static_cast<std::uint8_t>(character))) +
                 1u;
    }
    return static_cast<std::uint16_t>(width);
}

void C1WindowsDocument::clear_bubble_text_band(
    creatures1::objects::Bubble& bubble) {
    creatures1::objects::Entity* entity = bubble.entity();
    if (entity == nullptr) {
        return;
    }
    // Rows 3 through 14 inclusive, 0x90 pixels wide from x=6: the exact strip
    // the native memsets to palette index 0xf2 before drawing.  Not native:
    // the strip and the text go to the entity's text overlay, not into the
    // balloon picture, so every bubble can share one balloon image.
    entity->fill_text_overlay_rect(0xf2, 6, 3, 6 + 0x90, 0x0f);
}

void C1WindowsDocument::draw_bubble_text(
    creatures1::objects::Bubble& bubble, int x, int y, std::string_view text,
    std::uint8_t background, std::uint8_t foreground, std::uint8_t shadow) {
    creatures1::objects::Entity* entity = bubble.entity();
    if (entity == nullptr) {
        return;
    }
    const std::string terminated(text);
    entity->draw_text_to_text_overlay(x, y, terminated.c_str(), background,
                                      foreground, shadow, *this);
}

void C1WindowsDocument::redraw_after_bubble_text(
    const creatures1::world::WorldRect& bubble_bounds) {
    queue_renderer_dirty_world_rect(bubble_bounds);
}

void C1WindowsDocument::redraw_after_simple_object_move( creatures1::objects::SimpleObject& /*object*/, const creatures1::world::WorldRect& old_bounds, const creatures1::world::WorldRect& new_bounds) {
    // SimpleObject::MoveToAndRedraw @ 0x00426f90 dirties the rectangle the
    // object left and the one it arrived at, unioning them when they overlap.
    // queue_dirty_world_rect already unions overlapping queued rectangles, so
    // offering both gives the same coverage.
    queue_renderer_dirty_world_rect(old_bounds);
    queue_renderer_dirty_world_rect(new_bounds);
}

void C1WindowsDocument::redraw_after_compound_object_move(
    creatures1::objects::CompoundObject& /*object*/,
    const creatures1::world::WorldRect& old_bounds,
    const creatures1::world::WorldRect& new_bounds) {
    queue_renderer_dirty_world_rect(old_bounds);
    queue_renderer_dirty_world_rect(new_bounds);
}

void C1WindowsDocument::queue_compound_object_dirty_rect(
    creatures1::objects::CompoundObject& /*object*/,
    const creatures1::world::WorldRect& primary_bounds) {
    queue_renderer_dirty_world_rect(primary_bounds);
}

int C1WindowsDocument::mouse_client_x() const {
    // g_SFCView->mouse_client_x: the view owns the pointer position, updated
    // on WM_MOUSEMOVE.  It reads zero until the mouse first enters the view,
    // which is what the native starts from too.
    C1MainFrame* frame = active_main_frame();
    C1WindowsView* view = frame == nullptr ? nullptr : active_c1_view(*frame);
    return view == nullptr ? 0 : view->view_state().mouse_client_x;
}

int C1WindowsDocument::mouse_client_y() const {
    C1MainFrame* frame = active_main_frame();
    C1WindowsView* view = frame == nullptr ? nullptr : active_c1_view(*frame);
    return view == nullptr ? 0 : view->view_state().mouse_client_y;
}

// Every native site that wants the pointer in world space adds the viewport
// to the view's client position, and wraps at the world width separately
// where it needs to; these do the sum and leave the wrap to the caller, as
// SimpleObject::UpdateUnboundedPositionAndRedraw @ 00427fd0 does.  These used
// to answer a copy of the pointer tool's initial position that nothing ever
// updated, so the pointer never moved as far as any of their callers could
// tell.
int C1WindowsDocument::mouse_world_x() const {
    if (headless_hand_set()) {
        return headless_hand_x();
    }
    return mouse_client_x() + renderer_viewport_left();
}


int C1WindowsDocument::mouse_world_y() const {
    if (headless_hand_set()) {
        return headless_hand_y();
    }
    return mouse_client_y() + renderer_viewport_top();
}


void C1WindowsDocument::clear_edit_object() { edit_object_ = nullptr; }

void C1WindowsDocument::set_edit_object(
    creatures1::objects::Object* object) {
    edit_object_ = object;
}

std::int32_t C1WindowsDocument::map_ground_height(
    std::uint32_t x_block) const {
    if (world_runtime_ == nullptr) {
        return 0;
    }
    const creatures1::world::MapData& map = world_runtime_->map_data();
    return map.ground_height(static_cast<std::size_t>(x_block));
}

std::uint32_t C1WindowsDocument::map_room_count() const {
    return world_runtime_ == nullptr
               ? 0u
               : static_cast<std::uint32_t>(
                     world_runtime_->map_data().room_count_value());
}

std::int32_t C1WindowsDocument::map_room_value(std::uint32_t room_index,
                                               std::uint32_t field) const {
    if (world_runtime_ == nullptr) {
        return 0;
    }
    const creatures1::world::MapRoomTable rooms =
        world_runtime_->map_data().room_table();
    if (room_index >= rooms.room_count) {
        return 0;
    }
    const creatures1::world::MapRoom& room = rooms.rooms[room_index];
    // The recovered `room` command reads the four bounds words then the type.
    switch (field) {
    case 0: return room.bounds.left;
    case 1: return room.bounds.top;
    case 2: return room.bounds.right;
    case 3: return room.bounds.bottom;
    case 4: return static_cast<std::int32_t>(room.room_type);
    default: return 0;
    }
}

creatures1::objects::ObjectRegistryHost&
C1WindowsDocument::object_registry() {
    return *world_runtime_;
}

void C1WindowsDocument::set_renderer_viewport_origin(int world_x,
                                                     int world_y) {

    if (renderer_ != nullptr) {
        creatures1::common::lab_trace(
            creatures1::common::LabTrace::camera,
            "set origin from=%d,%d to=%d,%d by=%s", renderer_->viewport_left(),
            renderer_->viewport_top(), world_x, world_y,
            creatures1::common::lab_trace_context());
        renderer_->set_viewport_origin(world_x, world_y);
    }
}

creatures1::scripting::DdeSystemInfoSnapshot
C1WindowsDocument::system_info_snapshot() const {
    creatures1::scripting::DdeSystemInfoSnapshot info{};
    info.non_scenery_object_count =
        static_cast<std::int32_t>(non_scenery_object_count());
    info.entity_count = static_cast<std::int32_t>(entity_count());
    info.creature_count = static_cast<std::int32_t>(creature_count());
    info.script_definition_count = static_cast<std::int32_t>(
        creatures1::scripting::g_script_definition_count);
    info.running_macro_count =
        static_cast<std::int32_t>(running_macro_count());
    info.gallery_count = static_cast<std::int32_t>(gallery_count());
    // g_image_cache_entry_count and g_image_cache_bytes_used are the sprite
    // pixel cache's counters -- the ones LoadPixelData maintains.  image_cache_
    // is the charset load's state and is empty for the whole run, so reading
    // it reported nought resident however many sprites were.
    info.image_cache_entry_count =
        static_cast<std::int32_t>(pixel_cache_.entry_count);
    info.image_cache_bytes =
        static_cast<std::int32_t>(pixel_cache_.bytes_used);
    info.room_count = static_cast<std::int32_t>(map_room_count());
    if (world_runtime_ != nullptr) {
        info.ambient_environment_index = static_cast<std::int32_t>(
            world_runtime_->map_data().ambient_environment_index_value());
    }
    // The report's last four values.  The native reads them straight off
    // g_selected_creature and g_smoothed_idle_cycle_index, without checking
    // that a creature is selected; with none selected there is nothing to
    // read, so they stay zero here rather than fault.
    if (const creatures1::creatures::Creature* creature = selected_creature()) {
        // Both are printed through %d after a cast to signed char, so a
        // boost above 0x7f reports negative exactly as the native does.
        info.selected_action_id = static_cast<std::int32_t>(
            static_cast<signed char>(creature->selected_action_id() & 0xffu));
        info.selected_action_activation_boost = static_cast<std::int32_t>(
            static_cast<signed char>(creature->action_activation_boost()));
        // The native prints the motion link pointer itself through %d: for a
        // debug readout what matters is which object it is, or none at all.
        info.selected_creature_motion_link = static_cast<std::int32_t>(
            creatures1::objects::handle_of(creature->motion_link()));
    }
    if (g_active_app_state != nullptr) {
        info.smoothed_idle_cycle_index =
            g_active_app_state->idle_cadence.smoothed_idle_cycle;
    }
    return info;
}

std::int32_t C1WindowsDocument::map_room_index_at(int world_x,
                                                  int world_y) const {
    if (world_runtime_ == nullptr) {
        return -1;
    }
    const creatures1::world::MapRoomTable rooms =
        world_runtime_->map_data().room_table();
    for (std::size_t index = 0; index < rooms.room_count; ++index) {
        const creatures1::world::MapRectangle& bounds = rooms.rooms[index].bounds;
        if (world_x >= bounds.left && world_x < bounds.right &&
            world_y >= bounds.top && world_y < bounds.bottom) {
            return static_cast<std::int32_t>(index);
        }
    }
    return -1;
}

void C1WindowsDocument::queue_immediate_object_event(
    creatures1::objects::Object& source, creatures1::objects::Object& target,
    creatures1::objects::ObjectEventId event_id, std::uint32_t argument) {
    event_scheduler_.queue_object_event(
        &source, &target, event_id, argument, 0, 0,
        static_cast<std::int32_t>(world_tick_count()));
}

void C1WindowsDocument::queue_object_event_with_delay(
    creatures1::objects::Object& source, creatures1::objects::Object& target,
    creatures1::objects::ObjectEventId event_id, std::uint32_t argument,
    std::int32_t delay_world_ticks) {
    event_scheduler_.queue_object_event(
        &source, &target, event_id, argument, 0, delay_world_ticks,
        static_cast<std::int32_t>(world_tick_count()));
}

void C1WindowsDocument::queue_creature_stimulus(
    const creatures1::objects::QueuedCreatureStimulus& stimulus) {
    event_scheduler_.queue_creature_stimulus(stimulus);
}

void C1WindowsDocument::adjust_document_score(
    creatures1::scripting::DdeScoreCounter counter, std::int32_t delta) {
    if (semantic_document_ == nullptr) {
        return;
    }
    creatures1::application::DocumentScore& score = semantic_document_->score;
    std::uint32_t* field = nullptr;
    switch (counter) {
    case creatures1::scripting::DdeScoreCounter::living_norns:
        field = &score.living_norns;
        break;
    case creatures1::scripting::DdeScoreCounter::dead_norns:
        field = &score.dead_norns;
        break;
    case creatures1::scripting::DdeScoreCounter::natural_eggs_laid:
        field = &score.natural_eggs_laid;
        break;
    case creatures1::scripting::DdeScoreCounter::hatchery_eggs_used:
        field = &score.hatchery_eggs_used;
        break;
    }
    if (field == nullptr) {
        return;
    }
    const std::int64_t updated = static_cast<std::int64_t>(*field) + delta;
    *field = static_cast<std::uint32_t>(updated < 0 ? 0 : updated);
}

void C1WindowsDocument::increment_living_norn_score() {
    if (semantic_document_ != nullptr) {
        ++semantic_document_->score.living_norns;
    }
}

void C1WindowsDocument::decrement_living_norn_score() {
    // Native decrements unconditionally; the unsigned score is kept from
    // wrapping to four billion if it is already zero.
    if (semantic_document_ != nullptr &&
        semantic_document_->score.living_norns > 0) {
        --semantic_document_->score.living_norns;
    }
}

std::uint32_t C1WindowsDocument::document_score_value(
    std::uint32_t index) const {
    if (semantic_document_ == nullptr) {
        return 0;
    }
    const creatures1::application::DocumentScore& score =
        semantic_document_->score;
    switch (index) {
    case 0: return score.hatchery_eggs_used;
    case 1: return score.natural_eggs_laid;
    case 2: return score.dead_norns;
    case 3: return score.living_norns;
    case 4: return score.population_time_accumulator;
    default: return 0;
    }
}


bool C1WindowsDocument::is_edit_object( const creatures1::objects::Object& object) const {
    return edit_object() == &object;
}

void C1WindowsDocument::remove_from_event_bar( creatures1::objects::Object& object, bool remove_all_entries) {
    C1MainFrame* frame = active_main_frame();
    if (frame != nullptr) {
        frame->remove_event_bar_object(*this, object, remove_all_entries);
    }
}

void C1WindowsDocument::add_to_event_bar(
    creatures1::objects::Object* object) {
    C1MainFrame* frame = active_main_frame();
    if (frame != nullptr) {
        frame->add_event_bar_object(*this, object);
    }
}

void C1WindowsDocument::purge_destroy_when_finished_macros( creatures1::objects::Object& object) {
    // LibreCreatures deviation (the egg in the sky, continued).  A script
    // paused only because sys:/dde:/app: ended its turn has not finished
    // what it started: an egg-laying norn's script has made the egg with
    // `new: simp` but not yet classified it or moved it off the world origin.
    // Native purged such a script outright when its owner died, was removed
    // or was killed in that one-tick gap, leaving the egg in the sky.  Give
    // each one its remaining turn first; it runs to its next pause or its
    // end, and then the purge takes whatever is left.
    std::vector<creatures1::scripting::Macro*> paused;
    for (creatures1::scripting::Macro* macro :
         creatures1::scripting::g_running_macros) {
        if (LC_FIX(18) && macro != nullptr &&
            macro->object_context.script_owner == &object &&
            macro->destroy_when_finished && macro->paused_by_prefixed_command) {
            paused.push_back(macro);
        }
    }
    for (creatures1::scripting::Macro* macro : paused) {
        // Still scheduled and still waiting for its turn: a turn given before
        // it may have ended it.
        const auto& running = creatures1::scripting::g_running_macros;
        if (std::find(running.begin(), running.end(), macro) == running.end() ||
            !macro->paused_by_prefixed_command) {
            continue;
        }
        WindowsMacroHost host(*this);
        macro->execute_interpreter(host.interpreter_bindings());
    }
    creatures1::scripting::purge_destroy_when_finished_macros_for_owner(
        &object);
}

namespace {

// Opt-in placement probe (C1_TRACE_CREATURE).  The hatch script places a
// newborn with `mvto <egg centre X> <egg posb>` then `slim`, and nothing
// afterwards snaps the foot down: UpdateAnchorAndBounds only pulls a creature
// DOWN through a floor, never up onto one.  So the Y handed to mvto has to
// equal the room floor exactly.  Log every move-to with the object's own
// movement bounds so the requested Y and the floor can be compared directly.
void log_placement(const char* kind, const creatures1::objects::Object& object,
                   int world_x, int world_y) {
    if (creature_trace_disabled()) {
        return;
    }
    static std::size_t rows = 0;
    if (rows >= 400) {
        return;
    }
    ++rows;
    const std::uint32_t classifier = object.classifier_base();
    const auto bounds = object.movement_bounds();
    if (FILE* log = std::fopen("Creatures.place.log", "a")) {
        std::fprintf(log,
                     "moveto kind=%s family=%u genus=%u species=%u "
                     "requested=%d,%d bounds=%d,%d,%d,%d floor=%d "
                     "delta_to_floor=%d\n",
                     kind, (classifier >> 24) & 0xffu,
                     (classifier >> 16) & 0xffu, (classifier >> 8) & 0xffu,
                     world_x, world_y, bounds.min_x, bounds.min_y,
                     bounds.max_x, bounds.max_y, bounds.max_y,
                     world_y - bounds.max_y);
        std::fclose(log);
    }
}

}  // namespace

void C1WindowsDocument::move_to_and_redraw(creatures1::objects::Object& object, int world_x, int world_y) {
    // This stands in for vtable slot 23, MoveToAndRedraw, so it has to cover
    // every class that overrides it: SimpleObject @00426f90, CompoundObject's
    // own, Scenery's, and -- for a creature -- Skeleton's
    // SetDownFootPositionAndInvalidateBounds @0043c2f0, which places a
    // creature by the foot it stands on.  The creature import path also
    // reaches this adapter with a skeleton, so keep that native foot-based
    // operation distinct from ordinary object placement.
    if (auto* simple = dynamic_cast<creatures1::objects::SimpleObject*>(
            &object);
        simple != nullptr) {
        log_placement("simple", object, world_x, world_y);
        simple->move_to_and_redraw(world_x, world_y, *this);
        return;
    }
    if (auto* compound = dynamic_cast<creatures1::objects::CompoundObject*>(
            &object);
        compound != nullptr) {
        compound->move_to_and_redraw(world_x, world_y, *this);
        return;
    }
    if (auto* scenery = dynamic_cast<creatures1::objects::Scenery*>(
            &object);
        scenery != nullptr) {
        scenery->move_to_and_redraw(world_x, world_y, *this);
        return;
    }
    if (auto* skeleton = dynamic_cast<creatures1::creatures::Skeleton*>(
            &object);
        skeleton != nullptr) {
        // A creature's mvto sets the down foot, so world_y IS the foot Y.
        log_placement("creature-foot", object, world_x, world_y);
        SkeletonMoveRedraw move_host(*this);
        skeleton->set_down_foot_position_and_invalidate_bounds(
            world_x, world_y, move_host, *this);
        return;
    }
    // Object's slot-23 body is the same no-op movement stub as its other
    // base movement slots.  Preserve that behavior for an unrecognised plain
    // Object instead of converting a valid CAOS target into a host exception.
}

void C1WindowsDocument::move_by_and_redraw(
    creatures1::objects::Object& object, int delta_x, int delta_y) {
    // Slot 22, MoveByAndRedraw.  Scenery and plain Object retain the native
    // Object::MoveBy body at this slot (a no-op), even though Scenery does
    // override slot 20 for direct movement.  Keep that distinction here;
    // routing scenery through its slot-20 move would move it when native
    // `mvby` deliberately does nothing.
    if (auto* simple = dynamic_cast<creatures1::objects::SimpleObject*>(
            &object);
        simple != nullptr) {
        simple->move_by_and_redraw(delta_x, delta_y, *this);
        return;
    }
    if (auto* compound = dynamic_cast<creatures1::objects::CompoundObject*>(
            &object);
        compound != nullptr) {
        compound->move_by_and_redraw(delta_x, delta_y, *this);
        return;
    }
    if (dynamic_cast<creatures1::objects::Scenery*>(&object) != nullptr) {
        return;
    }
    if (auto* skeleton = dynamic_cast<creatures1::creatures::Skeleton*>(
            &object);
        skeleton != nullptr) {
        SkeletonMoveRedraw move_host(*this);
        skeleton->update_and_invalidate_bounds(delta_x, delta_y, move_host);
        return;
    }
    // Object's own slot-22 body is also a no-op.  Unknown registry entries
    // therefore preserve the native result instead of turning a valid CAOS
    // `mvby` into a host exception.
}

bool C1WindowsDocument::is_selected_creature( const creatures1::objects::Object& object) const {
    const auto* creature = creature_for_object(object);
    return creature != nullptr && creature == selected_creature();
}

void C1WindowsDocument::clear_selected_creature(bool notify) {
    if (!notify || selected_creature() == nullptr) {
        set_selected_creature(nullptr);
        return;
    }
    creatures1::application::apply_selected_creature(*this, nullptr, true);
}

void C1WindowsDocument::report_creature_base_function_misuse() {
    ::OutputDebugStringA(
        "C1 object initialized with a creature base function classifier\n");
}

bool C1WindowsDocument::selected_creature_exists() const {
    return selected_creature() != nullptr;
}

void C1WindowsDocument::forget_killed_object(
    creatures1::objects::Object& object) {
    const creatures1::creatures::Creature* killed_creature =
        creature_for_object(object);
    for (std::size_t index = 0; index < creature_count(); ++index) {
        auto* creature = dynamic_cast<creatures1::creatures::Creature*>(
            creature_at(index));
        if (creature != nullptr && creature != killed_creature) {
            creature->forget_killed_object(object);
        }
    }
}

void C1WindowsDocument::release_from_pointer_tool(
    creatures1::objects::Object& object) {
    // The carried object is the one unbounded object besides the hand.  Run
    // the hand's event 4 now, as a drop does, while the object still exists
    // for the drop script; queued, it would be purged with the object.  The
    // object itself stops following the mouse too: left unbounded, the next
    // scroll moves it from where it was put away back under the hand.
    creatures1::objects::Object* pointer = pointer_tool();
    if (pointer == nullptr || pointer == &object ||
        !object.uses_unbounded_world_position()) {
        return;
    }
    // A carried norn is let go the way Creature's own drop does it, with the
    // hand as the source: from a creature, event 4 is the hand's stimulus.
    creatures1::objects::QueuedObjectEvent event;
    event.source = creature_for_object(object) != nullptr ? pointer : &object;
    event.target = pointer;
    event.event_id = creatures1::objects::ObjectEventId::event_4;
    WindowsObjectEventRuntime runtime(*this);
    runtime.handle_event_4(*pointer, event);
    object.set_bounds_mode(
        static_cast<std::uint32_t>(
            creatures1::objects::Object::BoundsMode::default_world),
        renderables());
}

void C1WindowsDocument::clear_references_from_other_object(
    creatures1::objects::Object& object,
    creatures1::objects::Object& deleted_object) {
    object.clear_references_to(&deleted_object);
}

void C1WindowsDocument::remove_from_selection(
    creatures1::creatures::Creature& creature) {
    selection_.remove(&creature);
}

void C1WindowsDocument::remove_from_creature_selection(
    creatures1::objects::Object& object) {
    if (creatures1::creatures::Creature* creature =
            mutable_creature_for_object(object)) {
        remove_from_selection(*creature);
    }
}

bool C1WindowsDocument::remove_from_creature_registry(
    creatures1::objects::Object& object) {
    for (std::size_t index = 0; index < creature_count(); ++index) {
        auto* creature =
            dynamic_cast<creatures1::creatures::Creature*>(creature_at(index));
        if (creature != nullptr && &creature->skeleton() == &object) {
            creatures1::common::lab_trace(
                creatures1::common::LabTrace::lifecycle,
                "creature removed moniker=%08lx name=\"%s\"",
                static_cast<unsigned long>(
                    creature->skeleton().genome_source_filename),
                creature->display_name().c_str());
            return remove_at(index);
        }
    }
    return false;
}

void C1WindowsDocument::delete_object(creatures1::objects::Object& object) {
    // The deleting virtual: the world runtime owns the Creature that holds
    // this Skeleton, and destroying it releases both.
    if (world_runtime_ != nullptr) {
        world_runtime_->destroy_world_object(object);
    }
}

void C1WindowsDocument::delete_creature(
    creatures1::creatures::Creature& creature) {
    creatures1::objects::delete_object_and_purge_runtime_references(
        creature.skeleton(), *this, event_scheduler_, object_registry());
}

void C1WindowsDocument::delete_world_object(
    creatures1::objects::Object& object) {
    creatures1::objects::delete_object_and_purge_runtime_references(
        object, *this, event_scheduler_, object_registry());
}

void C1WindowsDocument::add_to_world_object_registry( creatures1::objects::Object& object) {
    if (world_runtime_ == nullptr) {
        throw std::logic_error(
            "C1 runtime initialization has no active WorldRuntime");
    }
    world_runtime_->add_world_object(object);
}

void C1WindowsDocument::move_scenery_to_and_redraw( creatures1::objects::Scenery& /*scenery*/, creatures1::objects::Entity& entity, int world_x, int world_y) {
    int wrapped_x = world_x;
    if (wrapped_x < 0) {
        wrapped_x += creatures1::world::kWorldWidth;
    } else if (wrapped_x >= creatures1::world::kWorldWidth) {
        wrapped_x -= creatures1::world::kWorldWidth;
    }
    entity.set_world_x(wrapped_x);
    entity.set_world_y(world_y);
    invalidate_renderer_view();
}

void C1WindowsDocument::find_nearest_room_bounds_at_point( int world_x, int world_y, creatures1::world::WorldRect& out_bounds) const {
    // FindNearestMapRoomBoundsAtPoint @00422d70 updates the caller's
    // rectangle in place: with no room spanning world_x, only bottom changes.
    creatures1::world::MapRectangle map_bounds{out_bounds.min_x, out_bounds.min_y,
                                               out_bounds.max_x, out_bounds.max_y};
    if (world_runtime_ != nullptr) {
        creatures1::world::find_nearest_room_bounds_at_point(
            world_runtime_->map_data().room_table(), world_x, world_y,
            map_bounds);
    }
    out_bounds = {map_bounds.left, map_bounds.top, map_bounds.right,
                  map_bounds.bottom};
}

bool C1WindowsDocument::find_floor_room_below(int world_x, int world_y, creatures1::world::WorldRect& out_bounds) const {
    creatures1::world::MapRectangle map_bounds{};
    if (world_runtime_ == nullptr ||
        !creatures1::world::find_floor_room_below(
            world_runtime_->map_data().room_table(), world_x, world_y,
            map_bounds)) {
        return false;
    }
    out_bounds = {map_bounds.left, map_bounds.top, map_bounds.right,
                  map_bounds.bottom};
    return true;
}

creatures1::world::WorldRect C1WindowsDocument::vehicle_local_bounds( const creatures1::objects::Object& object) const {
    const auto* vehicle = dynamic_cast<const creatures1::objects::Vehicle*>(&object);
    return vehicle == nullptr ? creatures1::world::WorldRect{}
                              : vehicle->creature_event_bounds_local;
}

int C1WindowsDocument::vehicle_primary_entity_x( const creatures1::objects::Object& object) const {
    const auto* vehicle = dynamic_cast<const creatures1::objects::Vehicle*>(&object);
    return vehicle == nullptr || vehicle->part_count() == 0 || vehicle->part(0).entity == nullptr
               ? 0 : vehicle->part(0).entity->world_x();
}

int C1WindowsDocument::vehicle_primary_entity_y( const creatures1::objects::Object& object) const {
    const auto* vehicle = dynamic_cast<const creatures1::objects::Vehicle*>(&object);
    return vehicle == nullptr || vehicle->part_count() == 0 || vehicle->part(0).entity == nullptr
               ? 0 : vehicle->part(0).entity->world_y();
}

creatures1::objects::Object* C1WindowsDocument::edit_object() const {
    return edit_object_;
}

void C1WindowsDocument::bind_renderer_view(CWnd& view) { renderer_view_ = &view; }


void C1WindowsDocument::bind_world_view(C1WindowsView* view) { world_view_ = view; }


void C1WindowsDocument::create_world_renderer_for_view(int viewport_width, int viewport_height, bool smooth_scrolling_enabled) {
    renderer_initial_viewport_width_ = viewport_width;
    renderer_initial_viewport_height_ = viewport_height;
    if (renderer_view_ != nullptr) {
        ensure_renderer(*renderer_view_, smooth_scrolling_enabled);
    }
}

void C1WindowsDocument::renderer_stored_viewport_size(int& width, int& height) const {
    if (renderer_ != nullptr) {
        width = renderer_->viewport_width();
        height = renderer_->viewport_height();
    }
}

void C1WindowsDocument::destroy_world_renderer() {
    // SDL lets go of the view's window before the view goes.
    sdl_view_.reset();
    sdl_frame_posted_ = false;
    renderer_.reset();
    gdi_host_.reset();
    renderer_view_ = nullptr;
}

void C1WindowsDocument::reset_renderer_navigation() {
    if (renderer_ != nullptr) {
        renderer_->reset_navigation();
    }
}

void C1WindowsDocument::scroll_renderer_viewport(int& delta_x, int& delta_y) {
    if (renderer_ != nullptr) {
        renderer_->scroll_viewport(delta_x, delta_y);
    }
}

int C1WindowsDocument::renderer_viewport_left() const {
    if (headless_hand_set()) {
        return sound_viewport().left;
    }
    return renderer_ == nullptr ? 0 : renderer_->viewport_left();
}

int C1WindowsDocument::renderer_viewport_top() const {
    if (headless_hand_set()) {
        return sound_viewport().top;
    }
    return renderer_ == nullptr ? 0 : renderer_->viewport_top();
}

int C1WindowsDocument::renderer_viewport_width() const {
    if (headless_hand_set()) {
        return sound_viewport().right - sound_viewport().left;
    }
    return renderer_ == nullptr
               ? 0
               : renderer_->viewport_right() - renderer_->viewport_left();
}

int C1WindowsDocument::renderer_viewport_height() const {
    if (headless_hand_set()) {
        return sound_viewport().bottom - sound_viewport().top;
    }
    return renderer_ == nullptr
               ? 0
               : renderer_->viewport_bottom() - renderer_->viewport_top();
}

int C1WindowsDocument::renderer_caos_viewport_width() const {
    return renderer_ == nullptr ? 0 : renderer_->viewport_width();
}

int C1WindowsDocument::renderer_caos_viewport_height() const {
    return renderer_ == nullptr ? 0 : renderer_->viewport_height();
}

void C1WindowsDocument::set_renderer_caos_viewport_width(int width) {
    if (renderer_ != nullptr) {
        renderer_->set_caos_viewport_width(width);
    }
}

void C1WindowsDocument::set_renderer_caos_viewport_height(int height) {
    if (renderer_ != nullptr) {
        renderer_->set_caos_viewport_height(height);
    }
}

std::string C1WindowsDocument::primary_main_resource_directory() {
    ensure_resource_hosts();
    return resource_paths_[kMainDirectoryIndex];
}

namespace {

// Whole-file reads for S32 tiers, refusing anything over the S32 size limit
// before reading it.
class WindowsTierFiles final : public creatures1::display::TierFileSource {
public:
    bool read_whole_file(std::string_view path,
                         std::vector<std::uint8_t>& out) override {
        out.clear();
        std::ifstream in(std::string(path), std::ios::binary | std::ios::ate);
        if (!in) {
            return false;
        }
        const std::streamoff size = in.tellg();
        if (size < 0 || static_cast<std::uint64_t>(size) >
                            creatures1::display::kS32MaxFileBytes) {
            return false;
        }
        out.resize(static_cast<std::size_t>(size));
        in.seekg(0);
        return static_cast<bool>(
            in.read(reinterpret_cast<char*>(out.data()), size));
    }
};

} // namespace

C1WindowsDocument::~C1WindowsDocument() = default;

// --- neorender: SDL world view ----------------------------------------------

void C1WindowsDocument::create_sdl_view(CWnd& view) {
    // C1_RENDERER, then the Renderer setting: "gdi" keeps the 8-bit GDI
    // path; anything else names an SDL render driver, empty lets SDL choose.
    std::string choice;
    char environment_value[64] = {};
    const DWORD length = GetEnvironmentVariableA("C1_RENDERER",
                                                 environment_value,
                                                 sizeof environment_value);
    if (length > 0 && length < sizeof environment_value) {
        choice = environment_value;
    } else {
        HKEY key = nullptr;
        if (open_c1_secondary_registry(key, KEY_READ)) {
            read_registry_string(key, "Renderer", choice);
            RegCloseKey(key);
        }
    }
    if (_stricmp(choice.c_str(), "gdi") == 0) {
        return;
    }
    sdl_driver_ = choice;
    sdl_view_ = SdlWorldView::create(view.GetSafeHwnd(), choice);
    if (sdl_view_ != nullptr) {
        load_view_scale_settings();
    }
    C1DebugConsoleDialog* console = active_debug_console();
    if (console != nullptr) {
        creatures1::common::debug_log(
            *console, 0x2,
            sdl_view_ != nullptr
                ? (std::string("World view drawn with SDL (") +
                   sdl_view_->driver_name() + ")\n").c_str()
                : "SDL unavailable; world view drawn with GDI\n");
    }
}

C1WindowsDocument::SdlTarget C1WindowsDocument::sdl_target(
    void* device_context) const {
    if (sdl_view_ == nullptr || device_context == nullptr) {
        return SdlTarget::none;
    }
    const HWND window = WindowFromDC(static_cast<HDC>(device_context));
    if (window == nullptr) {
        return SdlTarget::none;
    }
    if (renderer_view_ != nullptr && window == renderer_view_->GetSafeHwnd()) {
        return SdlTarget::main_view;
    }
    if (eye_view_ != nullptr && eye_view_->draws_with_sdl() &&
        window == eye_view_->GetSafeHwnd()) {
        return SdlTarget::eye_view;
    }
    return SdlTarget::none;
}

void C1WindowsDocument::request_sdl_frame_for(void* device_context) {
    switch (sdl_target(device_context)) {
    case SdlTarget::main_view:
        request_sdl_frame();
        break;
    case SdlTarget::eye_view:
        eye_view_->request_sdl_frame();
        break;
    case SdlTarget::none:
        break;
    }
}

namespace {

// Creature's view size > Automatic: the view is 1996 pixel art, so it
// takes the whole multiple nearest the display scale, capped at double
// (125% stays 1x, 150% and up are 2x).  Older builds read the stored 0 as
// normal.
int eye_view_zoom_for_setting(int setting) {
    if (setting == 1 || setting == 2) {
        return setting;
    }
    const HDC screen = ::GetDC(nullptr);
    const int dpi = screen != nullptr ? ::GetDeviceCaps(screen, LOGPIXELSY) : 96;
    if (screen != nullptr) {
        ::ReleaseDC(nullptr, screen);
    }
    return dpi >= 144 ? 2 : 1;
}

} // namespace

void C1WindowsDocument::load_view_scale_settings() {
    std::uint32_t value = 0;
    read_view_setting("Zoom", value, 0);
    world_zoom_ = value <= static_cast<std::uint32_t>(WorldZoom::fit_height)
                      ? static_cast<WorldZoom>(value)
                      : WorldZoom::one;
    read_view_setting("MaxImageDetail", value,
                      static_cast<std::uint32_t>(
                          creatures1::display::ImageTier::s32_2x));
    max_image_detail_ =
        value <= static_cast<std::uint32_t>(
                     creatures1::display::ImageTier::s32_2x)
            ? static_cast<creatures1::display::ImageTier>(value)
            : creatures1::display::ImageTier::s32_2x;
    read_view_setting("EyeViewZoom", value, 1);
    eye_view_zoom_setting_ = value <= 2 ? static_cast<int>(value) : 1;
    eye_view_zoom_ = eye_view_zoom_for_setting(eye_view_zoom_setting_);
    read_view_setting("SmoothMotion", value, 1);
    smooth_motion_ = value != 0;
    read_view_setting("ShowRooms", value, 0);
    show_rooms_ = value != 0;
}

float C1WindowsDocument::world_zoom_factor() const {
    if (sdl_view_ == nullptr) {
        return 1.0f;
    }
    switch (world_zoom_) {
    case WorldZoom::two:
        return 2.0f;
    case WorldZoom::fit_height: {
        if (renderer_view_ == nullptr || renderer_view_->GetSafeHwnd() == nullptr) {
            return 1.0f;
        }
        CRect client;
        renderer_view_->GetClientRect(&client);
        return client.Height() > 0
                   ? static_cast<float>(client.Height()) /
                         static_cast<float>(creatures1::world::kWorldHeight)
                   : 1.0f;
    }
    case WorldZoom::one:
        break;
    }
    return 1.0f;
}

void C1WindowsDocument::set_world_zoom(WorldZoom zoom) {
    if (sdl_view_ == nullptr) {
        return;
    }
    world_zoom_ = zoom;
    write_view_setting("Zoom", static_cast<std::uint32_t>(zoom));
    apply_world_zoom();
}

void C1WindowsDocument::apply_world_zoom() {
    if (renderer_view_ == nullptr || renderer_view_->GetSafeHwnd() == nullptr) {
        return;
    }
    // Keep the middle of the view where it was.
    const int centre_x =
        renderer_ == nullptr
            ? 0
            : (renderer_->viewport_left() + renderer_->viewport_right()) / 2;
    const int centre_y =
        renderer_ == nullptr
            ? 0
            : (renderer_->viewport_top() + renderer_->viewport_bottom()) / 2;
    CRect client;
    renderer_view_->GetClientRect(&client);
    resize_renderer_for_view(*renderer_view_, client.Width(), client.Height());
    if (renderer_ != nullptr) {
        const int width = renderer_->viewport_right() - renderer_->viewport_left();
        const int height = renderer_->viewport_bottom() - renderer_->viewport_top();
        int left = centre_x - width / 2;
        if (left < 0) {
            left += creatures1::world::kWorldWidth;
        } else if (left >= creatures1::world::kWorldWidth) {
            left -= creatures1::world::kWorldWidth;
        }
        int top = (std::max)(0, centre_y - height / 2);
        top = (std::min)(top, (std::max)(0, creatures1::world::kWorldHeight - height));
        renderer_->set_viewport_edges(left, top, left + width, top + height);
    }
    set_full_redraw_pending(true);
    request_sdl_frame();
    // The vertical scroll range depends on how much of the world is shown.
    if (auto* view = dynamic_cast<C1WindowsView*>(renderer_view_)) {
        view->refresh_scroll_range();
    }
}

void C1WindowsDocument::set_max_image_detail(
    creatures1::display::ImageTier tier) {
    max_image_detail_ = tier;
    write_view_setting("MaxImageDetail", static_cast<std::uint32_t>(tier));
    request_sdl_frame();
    if (eye_view_ != nullptr) {
        eye_view_->request_sdl_frame();
    }
}

int C1WindowsDocument::world_speed() const {
    if (world_speed_ == 0) {
        std::uint32_t value = 1;
        HKEY key = nullptr;
        if (open_c1_secondary_registry(key, KEY_READ)) {
            DWORD type = 0;
            DWORD size = sizeof(value);
            if (RegQueryValueExA(key, "WorldSpeed", nullptr, &type,
                                 reinterpret_cast<BYTE*>(&value), &size) != ERROR_SUCCESS ||
                type != REG_DWORD) {
                value = 1;
            }
            RegCloseKey(key);
        }
        world_speed_ = 1;
        for (const int speed : kWorldSpeeds) {
            if (static_cast<std::uint32_t>(speed) == value) {
                world_speed_ = speed;
            }
        }
    }
    return world_speed_;
}

void C1WindowsDocument::set_world_speed(int speed) {
    world_speed_ = speed;
    write_view_setting("WorldSpeed", static_cast<std::uint32_t>(speed));
}

void C1WindowsDocument::set_smooth_motion(bool on) {
    if (sdl_view_ == nullptr) {
        return;
    }
    smooth_motion_ = on;
    write_view_setting("SmoothMotion", on ? 1 : 0);
    request_sdl_frame();
}

void C1WindowsDocument::set_show_rooms(bool on) {
    if (sdl_view_ == nullptr) {
        return;
    }
    show_rooms_ = on;
    hovered_rooms_.clear();
    write_view_setting("ShowRooms", on ? 1 : 0);
    request_sdl_frame();
}

void C1WindowsDocument::set_hovered_rooms(std::vector<std::size_t> rooms) {
    if (rooms == hovered_rooms_) {
        return;
    }
    hovered_rooms_ = std::move(rooms);
    request_sdl_frame();
}

creatures1::world::MapRoomTable C1WindowsDocument::room_table() const {
    return world_runtime_ == nullptr ? creatures1::world::MapRoomTable{}
                                     : world_runtime_->map_data().room_table();
}

RoomOutlines C1WindowsDocument::room_outlines() const {
    return {room_table(), &hovered_rooms_};
}

void C1WindowsDocument::set_eye_view_zoom(int setting) {
    if (sdl_view_ == nullptr) {
        return;
    }
    eye_view_zoom_setting_ = setting >= 0 && setting <= 2 ? setting : 1;
    eye_view_zoom_ = eye_view_zoom_for_setting(eye_view_zoom_setting_);
    write_view_setting("EyeViewZoom",
                       static_cast<std::uint32_t>(eye_view_zoom_setting_));
    if (eye_view_ != nullptr) {
        // Closed and opened again at the new size: resizing the open window
        // left it a caption's height short under Wine (Xvfb, no window
        // manager), and a new window comes up right.
        creatures1::application::toggle_eye_view(*this);
        creatures1::application::toggle_eye_view(*this);
    }
}

void C1WindowsDocument::request_sdl_frame() {
    if (sdl_frame_posted_ || renderer_view_ == nullptr) {
        return;
    }
    sdl_frame_posted_ =
        renderer_view_->PostMessage(kSdlFrameMessage) != FALSE;
}

void C1WindowsDocument::forget_sdl_textures() {
    frame_palette_valid_ = false;
    if (sdl_view_ != nullptr) {
        sdl_view_->clear_textures();
    }
    if (eye_view_ != nullptr) {
        eye_view_->forget_sdl_textures();
    }
}

namespace {

// Further than a sprite walks, falls or rides in one tick: a move this big
// is a jump and is not glided.
constexpr int kMaximumGlidePerTick = 64;

// A world x difference taken the short way round the wrapped world.
int wrapped_world_delta(int delta) {
    if (delta > creatures1::world::kWorldWidth / 2) {
        return delta - creatures1::world::kWorldWidth;
    }
    if (delta < -creatures1::world::kWorldWidth / 2) {
        return delta + creatures1::world::kWorldWidth;
    }
    return delta;
}

int glide(int delta, float progress) {
    return static_cast<int>(std::lround(static_cast<double>(delta) * progress));
}

double performance_counter_ms() {
    static const double frequency = [] {
        LARGE_INTEGER value{};
        QueryPerformanceFrequency(&value);
        return static_cast<double>(value.QuadPart);
    }();
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return static_cast<double>(now.QuadPart) * 1000.0 / frequency;
}

} // namespace

void C1WindowsDocument::present_sdl_frame() {
    sdl_frame_posted_ = false;
    if (sdl_view_ == nullptr || renderer_ == nullptr ||
        renderer_view_ == nullptr || renderer_view_->GetParentFrame() == nullptr ||
        renderer_view_->GetParentFrame()->IsIconic()) {
        return;
    }
    creatures1::world::WorldRect viewport{
        renderer_->viewport_left(), renderer_->viewport_top(),
        renderer_->viewport_right(), renderer_->viewport_bottom()};
    const float progress = tick_progress();
    drawn_tick_progress_ = progress;
    if (progress >= 1.0f) {
        renderer_->collect_scene(viewport, sdl_scene_);
        trace_glide(progress, viewport);
        draw_hand_at_mouse(sdl_scene_, viewport);
        const RoomOutlines rooms = room_outlines();
        sdl_view_->render_frame(*this, sdl_scene_, viewport, world_zoom_factor(),
                                &renderer_->debug_highlight_rect(),
                                show_rooms_ ? &rooms : nullptr, nullptr);
        return;
    }

    // Smooth motion: the view where it was at the last tick, moved
    // `progress` of the way to where it is now -- unless it jumped (a
    // favourite place, a camera command), which is shown as a jump.
    const int width = viewport.max_x - viewport.min_x;
    const int height = viewport.max_y - viewport.min_y;
    const int view_dx = wrapped_world_delta(viewport.min_x - previous_view_left_);
    const int view_dy = viewport.min_y - previous_view_top_;
    if (std::abs(view_dx) <= width / 2 && std::abs(view_dy) <= height / 2) {
        int left = previous_view_left_ + glide(view_dx, progress);
        if (left < 0) {
            left += creatures1::world::kWorldWidth;
        } else if (left >= creatures1::world::kWorldWidth) {
            left -= creatures1::world::kWorldWidth;
        }
        const int top = previous_view_top_ + glide(view_dy, progress);
        viewport = {left, top, left + width, top + height};
    }
    // Everything that could glide into view, then each sprite moved back
    // along its step.  A sprite that is new since the tick, or moved further
    // than anything walks or falls in one (a teleport), is shown where it is.
    const creatures1::world::WorldRect gather{
        viewport.min_x - kMaximumGlidePerTick,
        (std::max)(0, viewport.min_y - kMaximumGlidePerTick),
        viewport.max_x + kMaximumGlidePerTick,
        (std::min)(creatures1::world::kWorldHeight,
                   viewport.max_y + kMaximumGlidePerTick)};
    renderer_->collect_scene(gather, sdl_scene_);
    glide_scene_items(sdl_scene_, progress);
    trace_glide(progress, viewport);
    // The hand is drawn at the mouse, over the view as drawn.
    draw_hand_at_mouse(sdl_scene_, viewport);
    const RoomOutlines rooms = room_outlines();
    sdl_view_->render_frame(*this, sdl_scene_, viewport, world_zoom_factor(),
                            &renderer_->debug_highlight_rect(),
                            show_rooms_ ? &rooms : nullptr, nullptr);
}

// Opt-in (C1_GLIDE_TRACE=<Windows path>): one line per drawn frame for the
// selected creature, to see glides that run backwards on screen: time (ms),
// world tick, progress, the body's world x, y and frame, where the body was
// drawn (x, y), the drawn view's left and top, the down foot's x, y and side,
// the skeleton's sprite bounds' left and right, the head chain's end x, and
// the facing direction.
void C1WindowsDocument::trace_glide(float progress,
                                    const creatures1::world::WorldRect& viewport) {
    static std::FILE* file = [] {
        char path[MAX_PATH] = {};
        const DWORD length = GetEnvironmentVariableA("C1_GLIDE_TRACE", path, MAX_PATH);
        return length == 0 || length >= MAX_PATH ? nullptr : std::fopen(path, "w");
    }();
    const creatures1::creatures::Creature* creature = selected_creature();
    if (file == nullptr || creature == nullptr || creature->skeleton().body == nullptr) {
        return;
    }
    const creatures1::objects::Entity* body = creature->skeleton().body.get();
    for (const creatures1::display::SceneItem& item : sdl_scene_) {
        if (item.entity == body) {
            const auto& skeleton = creature->skeleton();
            std::fprintf(file, "%.1f %u %.3f %d %d %d %d %d %d %d %d %d %d %d %d %d %d\n",
                         performance_counter_ms(), world_tick_count(), progress,
                         body->world_x(), body->world_y(), body_frame_of(*body),
                         item.world_x, item.world_y, viewport.min_x, viewport.min_y,
                         skeleton.down_foot_x, skeleton.down_foot_y,
                         static_cast<int>(skeleton.down_foot),
                         skeleton.sprite_bounds.min_x, skeleton.sprite_bounds.max_x,
                         skeleton.limb_chain_end_x[0],
                         static_cast<int>(skeleton.facing_direction));
            std::fflush(file);
            return;
        }
    }
}

void C1WindowsDocument::snapshot_motion() {
    previous_entity_positions_.clear();
    motion_snapshot_valid_ = false;
    if (sdl_view_ == nullptr || renderer_ == nullptr || !smooth_motion_) {
        return;
    }
    for (std::size_t index = 0; index < entity_count(); ++index) {
        if (const creatures1::objects::Entity* entity = entity_at(index)) {
            previous_entity_positions_[entity] = {entity->world_x(),
                                                  entity->world_y()};
        }
    }
    previous_body_frames_.clear();
    for (std::size_t index = 0; index < object_count(); ++index) {
        if (const auto* skeleton = dynamic_cast<const creatures1::creatures::Skeleton*>(
                object_at(index));
            skeleton != nullptr && skeleton->body != nullptr) {
            previous_body_frames_[skeleton->body.get()] =
                body_frame_of(*skeleton->body);
        }
    }
    previous_view_left_ = renderer_->viewport_left();
    previous_view_top_ = renderer_->viewport_top();
    tick_started_ms_ = performance_counter_ms();
    motion_snapshot_valid_ = true;
}

float C1WindowsDocument::tick_progress() const {
    // Paused, the world is shown as it is.
    if (!smooth_motion_ || !motion_snapshot_valid_ || !world_timer_is_armed() ||
        world_update_timer_interval_ms_ == 0) {
        return 1.0f;
    }
    // A step lasts the interval over View > World speed.
    const double progress = (performance_counter_ms() - tick_started_ms_) *
                            world_speed() /
                            static_cast<double>(world_update_timer_interval_ms_);
    return progress >= 1.0 ? 1.0f
           : progress <= 0.0 ? 0.0f
                             : static_cast<float>(progress);
}

void C1WindowsDocument::present_between_ticks() {
    if (sdl_view_ == nullptr || renderer_ == nullptr) {
        return;
    }
    // The camera eases on real time (WorldRenderer::advance_frame_camera)
    // when the SDL view draws with Smooth motion on; otherwise it keeps the
    // native per-tick steps.
    renderer_->set_frame_camera(smooth_motion_);
    const double now = performance_counter_ms();
    const double elapsed = camera_advanced_ms_ == 0.0
                               ? 0.0
                               : (std::min)(now - camera_advanced_ms_, 100.0);
    camera_advanced_ms_ = now;
    const int left_before = renderer_->viewport_left();
    const int top_before = renderer_->viewport_top();
    const bool camera_moved = renderer_->advance_frame_camera(elapsed);
    if (camera_moved) {
        // The eased move is already smooth: carry the tick-start view along
        // with it, so the between-tick glide (still used for per-tick moves
        // such as keyboard scrolling) does not drag it back.
        previous_view_left_ +=
            wrapped_world_delta(renderer_->viewport_left() - left_before);
        previous_view_top_ += renderer_->viewport_top() - top_before;
    }
    // A frame whenever something glides, the camera moves or the mouse has
    // moved, and one more when a glide has just finished.
    if (!camera_moved && tick_progress() >= 1.0f && drawn_tick_progress_ >= 1.0f &&
        mouse_client_x() == drawn_mouse_client_x_ &&
        mouse_client_y() == drawn_mouse_client_y_) {
        return;
    }
    present_sdl_frame();
}

namespace {

// Every sprite an object draws with.  The objects the hand can hold are
// simple objects, compound objects and creatures.
void collect_object_entities(
    const creatures1::objects::Object& object,
    std::unordered_set<const creatures1::objects::Entity*>& out) {
    if (const auto* simple =
            dynamic_cast<const creatures1::objects::SimpleObject*>(&object)) {
        if (simple->entity() != nullptr) {
            out.insert(simple->entity());
        }
    } else if (const auto* compound =
                   dynamic_cast<const creatures1::objects::CompoundObject*>(
                       &object)) {
        for (int part = 0; part < compound->part_count(); ++part) {
            if (compound->part(static_cast<std::size_t>(part)).entity != nullptr) {
                out.insert(compound->part(static_cast<std::size_t>(part)).entity.get());
            }
        }
    } else if (const auto* skeleton =
                   dynamic_cast<const creatures1::creatures::Skeleton*>(&object)) {
        if (skeleton->body != nullptr) {
            out.insert(skeleton->body.get());
        }
        for (const creatures1::creatures::LimbPart* limb :
             skeleton->limb_chain_heads) {
            for (; limb != nullptr; limb = limb->next_in_chain) {
                out.insert(limb);
            }
        }
    }
}

// The sprite an object's others move with: a simple object's own, a
// compound object's first part, a creature's body.
creatures1::objects::Entity* main_entity_of(
    creatures1::objects::Object& object) {
    if (auto* simple = dynamic_cast<creatures1::objects::SimpleObject*>(&object)) {
        return simple->entity();
    }
    if (auto* compound =
            dynamic_cast<creatures1::objects::CompoundObject*>(&object)) {
        return compound->part_count() > 0 ? compound->part(0).entity.get()
                                          : nullptr;
    }
    if (auto* skeleton = dynamic_cast<creatures1::creatures::Skeleton*>(&object)) {
        return skeleton->body.get();
    }
    return nullptr;
}

} // namespace

int C1WindowsDocument::body_frame_of(const creatures1::objects::Entity& body) {
    return body.image_index_base() * 256 + body.current_image_index();
}

void C1WindowsDocument::glide_scene_items(
    std::vector<creatures1::display::SceneItem>& scene, float progress) {
    // Each object glides as one rigid piece: every sprite it draws with
    // moves by its main sprite's glide (a creature's body, a compound
    // object's first part).  Gliding each sprite on its own path pulled a
    // norn's limbs apart between ticks whenever it changed pose -- each limb
    // jumps to a new frame and a new place against the body every tick --
    // so its walk looked chaotic.  Now its travel glides and its poses
    // change a whole frame at a time, as the native animates them.
    std::unordered_map<const creatures1::objects::Entity*,
                       const creatures1::objects::Entity*>
        main_sprite;
    std::unordered_set<const creatures1::objects::Entity*> sprites;
    // A walking creature's heading (+1 east, -1 west), by its body sprite.
    std::unordered_map<const creatures1::objects::Entity*, int> heading;
    for (std::size_t index = 0; index < object_count(); ++index) {
        creatures1::objects::Object* object = object_at(index);
        if (object == nullptr) {
            continue;
        }
        const creatures1::objects::Entity* main = main_entity_of(*object);
        if (main == nullptr) {
            continue;
        }
        // A creature whose body changed frame (turning, stopping, a new
        // gait) is shown where the tick left it, as the native does: its
        // body shifts against the planted foot, and gliding that shift
        // slid the whole norn sideways and back.
        if (const auto frame = previous_body_frames_.find(main);
            frame != previous_body_frames_.end() &&
            frame->second != body_frame_of(*main)) {
            main = nullptr;
        }
        if (const auto* skeleton =
                dynamic_cast<const creatures1::creatures::Skeleton*>(object);
            skeleton != nullptr && main != nullptr) {
            if (skeleton->facing_direction == creatures1::creatures::FacingDirection::east) {
                heading[main] = 1;
            } else if (skeleton->facing_direction ==
                       creatures1::creatures::FacingDirection::west) {
                heading[main] = -1;
            }
        }
        sprites.clear();
        collect_object_entities(*object, sprites);
        for (const creatures1::objects::Entity* sprite : sprites) {
            main_sprite[sprite] = main;
        }
    }
    for (creatures1::display::SceneItem& item : scene) {
        if (item.entity == nullptr) {
            continue;
        }
        const auto owner = main_sprite.find(item.entity);
        const creatures1::objects::Entity* reference =
            owner == main_sprite.end() ? item.entity : owner->second;
        if (reference == nullptr) {
            continue;
        }
        const auto previous = previous_entity_positions_.find(reference);
        if (previous == previous_entity_positions_.end()) {
            continue;
        }
        const int dx = wrapped_world_delta(reference->world_x() -
                                           previous->second.first);
        const int dy = reference->world_y() - previous->second.second;
        if (std::abs(dx) > kMaximumGlidePerTick ||
            std::abs(dy) > kMaximumGlidePerTick) {
            continue;
        }
        // Back from where the tick left it by the part of the step not yet
        // shown.  Not a creature's step against its heading: a walking norn
        // rocks back on its planted foot as its legs change pose (9 px once
        // a stride), and gliding that slid the whole norn, planted foot and
        // all, backwards and forwards again -- rubber banding.  The native
        // shows it as a twitch within the step, and so does this.
        if (const auto way = heading.find(reference);
            way == heading.end() || dx * way->second >= 0) {
            item.world_x -= dx - glide(dx, progress);
        }
        item.world_y -= dy - glide(dy, progress);
    }
}

void C1WindowsDocument::draw_hand_at_mouse(
    std::vector<creatures1::display::SceneItem>& scene,
    const creatures1::world::WorldRect& viewport) {
    drawn_mouse_client_x_ = mouse_client_x();
    drawn_mouse_client_y_ = mouse_client_y();
    // Only while the world runs: paused, the hand stays where the world has
    // it, as it always has.
    if (!world_timer_is_armed()) {
        return;
    }
    // Where the mouse is over the view as it is drawn (which, with smooth
    // motion, may be a little behind the world's own view).
    const int delta_x = wrapped_world_delta(
        drawn_mouse_client_x_ + viewport.min_x - tick_mouse_world_x_);
    const int delta_y =
        drawn_mouse_client_y_ + viewport.min_y - tick_mouse_world_y_;
    // The hand, and whatever follows the mouse with it (a carried object,
    // an object being placed): the objects with an unbounded position.
    std::unordered_set<const creatures1::objects::Entity*> moving;
    if (const creatures1::objects::Object* pointer = pointer_tool()) {
        collect_object_entities(*pointer, moving);
    }
    for (std::size_t index = 0; index < object_count(); ++index) {
        const creatures1::objects::Object* object = object_at(index);
        if (object != nullptr && object->uses_unbounded_world_position()) {
            collect_object_entities(*object, moving);
        }
    }
    // The scroll's view anchoring (UpdateViewAnchoredObjects) puts the
    // hand 16 pixels up whenever any unbounded object exists, until the
    // hand's own tick puts it back: drawn as is, the hand jumps up while
    // the view scrolls.  The hand is drawn where it rests from the mouse.
    const auto* pointer_object =
        dynamic_cast<const creatures1::objects::SimpleObject*>(pointer_tool());
    const creatures1::objects::Entity* hand =
        pointer_object == nullptr ? nullptr : pointer_object->entity();
    // From where the tick put them, whatever smooth motion did.
    for (creatures1::display::SceneItem& item : scene) {
        if (item.entity == nullptr || moving.count(item.entity) == 0) {
            continue;
        }
        if (item.entity == hand) {
            item.world_x =
                drawn_mouse_client_x_ + viewport.min_x + hand_rest_offset_x_;
            item.world_y =
                drawn_mouse_client_y_ + viewport.min_y + hand_rest_offset_y_;
            continue;
        }
        item.world_x = item.entity->world_x() + delta_x;
        item.world_y = item.entity->world_y() + delta_y;
    }
}

void C1WindowsDocument::note_hand_after_tick(int mouse_client_x,
                                             int mouse_client_y,
                                             bool scrolled) {
    // A scroll moves the hand with the view, so the tick's mouse is
    // measured over the view as the tick left it, not as it found it.
    tick_mouse_world_x_ = mouse_client_x + renderer_viewport_left();
    tick_mouse_world_y_ = mouse_client_y + renderer_viewport_top();
    if (scrolled) {
        return;
    }
    const auto* pointer =
        dynamic_cast<const creatures1::objects::SimpleObject*>(pointer_tool());
    const creatures1::objects::Entity* entity =
        pointer == nullptr ? nullptr : pointer->entity();
    if (entity != nullptr) {
        hand_rest_offset_x_ =
            wrapped_world_delta(entity->world_x() - tick_mouse_world_x_);
        hand_rest_offset_y_ = entity->world_y() - tick_mouse_world_y_;
    }
}

const std::uint8_t* C1WindowsDocument::indexed_image_pixels(
    creatures1::display::Image& image) {
    if (resources_ == nullptr) {
        return nullptr;
    }
    return image.get_pixel_data(pixel_cache_, sprite_files_,
                                sprite_file_search_paths(), *resources_);
}

creatures1::display::ImageTier C1WindowsDocument::draw_tier_for(
    const creatures1::display::Gallery& gallery, std::size_t index,
    float zoom) {
    // @2x only pays when the view is magnified; at 1x or smaller the .s32
    // is the most that is drawn.
    const creatures1::display::ImageTier cap =
        zoom <= 1.0f && max_image_detail_ > creatures1::display::ImageTier::s32
            ? creatures1::display::ImageTier::s32
            : max_image_detail_;
    return image_tiers_.best_tier(gallery, index, cap,
                                  sprite_file_search_paths(), tier_files());
}

bool C1WindowsDocument::decode_image_tier(
    const creatures1::display::Gallery& gallery, std::size_t index,
    creatures1::display::ImageTier tier, creatures1::display::RgbaImage& out) {
    return image_tiers_.decode(gallery, index, tier,
                               sprite_file_search_paths(), tier_files(), out);
}

const std::array<creatures1::display::FrameColour, 256>&
C1WindowsDocument::frame_palette() {
    if (!frame_palette_valid_ && gdi_host_ != nullptr) {
        const auto entries = gdi_host_->read_palette_entries(game_palette());
        for (std::size_t index = 0; index < frame_palette_.size(); ++index) {
            frame_palette_[index] = {entries[index].red, entries[index].green,
                                     entries[index].blue};
        }
        frame_palette_valid_ = game_palette() != nullptr;
    }
    return frame_palette_;
}

creatures1::display::TierFileSource& C1WindowsDocument::tier_files() {
    if (tier_files_ == nullptr) {
        tier_files_ = std::make_unique<WindowsTierFiles>();
    }
    return *tier_files_;
}

bool C1WindowsDocument::report_image_tiers(const std::string& path) {
    if (world_runtime_ == nullptr) {
        return false;
    }
    std::ofstream out(path);
    const auto paths = sprite_file_search_paths();
    for (std::size_t index = 0; index < world_runtime_->gallery_count();
         ++index) {
        const creatures1::display::Gallery* gallery =
            world_runtime_->gallery_at(index);
        if (gallery == nullptr) {
            continue;
        }
        const std::uint8_t tiers =
            image_tiers_.tiers_for(*gallery, paths, tier_files());
        out << creatures1::display::tier_file_name(
                   gallery->sprite_file_id, creatures1::display::ImageTier::spr)
            << " frames " << gallery->header_record_index << "+"
            << gallery->image_count << ": spr"
            << ((tiers & 2) ? " s32" : "") << ((tiers & 4) ? " @2x" : "")
            << "\n";
    }
    for (const std::string& message : image_tiers_.take_log()) {
        out << "refused: " << message << "\n";
    }
    for (const std::string& message : files_.take_log()) {
        out << "spr from s32: " << message << "\n";
    }
    return static_cast<bool>(out);
}

void C1WindowsDocument::dump_renderer_frames(const std::string& directory) {
    const std::string stem =
        directory + "frame-" + std::to_string(world_tick_count());
    dump_renderer_frame(stem + "-gdi.bmp");
    if (sdl_view_ == nullptr || renderer_ == nullptr ||
        renderer_->dib_pixels() == nullptr) {
        return;
    }
    // The 8-bit back buffer, expanded, against an SDL frame drawn now from
    // the same scene.
    const auto& palette = frame_palette();
    const creatures1::display::RgbFrame gdi =
        creatures1::display::expand_indexed_frame(
            renderer_->dib_pixels(), renderer_->dib_width(),
            renderer_->dib_height(), (renderer_->dib_width() + 3) & ~3,
            palette);
    const creatures1::world::WorldRect viewport{
        renderer_->viewport_left(), renderer_->viewport_top(),
        renderer_->viewport_right(), renderer_->viewport_bottom()};
    renderer_->collect_scene(viewport, sdl_scene_);
    creatures1::display::RgbFrame sdl;
    sdl_view_->render_frame(*this, sdl_scene_, viewport, 1.0f,
                            &renderer_->debug_highlight_rect(), nullptr, &sdl);
    const std::vector<std::uint8_t> bmp = creatures1::display::encode_bmp24(sdl);
    std::ofstream(stem + "-sdl.bmp", std::ios::binary)
        .write(reinterpret_cast<const char*>(bmp.data()),
               static_cast<std::streamsize>(bmp.size()));
    // SDL can only read back the window's client area, which may be a
    // pixel or so narrower than the 4-aligned back buffer: compare the
    // area both have.
    const int shared_width = (std::min)(gdi.width, sdl.width);
    const int shared_height = (std::min)(gdi.height, sdl.height);
    std::ofstream log(directory + "compare.log", std::ios::app);
    log << "tick=" << world_tick_count() << " driver=" << sdl_view_->driver_name()
        << " gdi=" << gdi.width << "x" << gdi.height << " sdl=" << sdl.width
        << "x" << sdl.height << " differing="
        << creatures1::display::count_differing_pixels(
               creatures1::display::crop_frame(gdi, shared_width, shared_height),
               creatures1::display::crop_frame(sdl, shared_width, shared_height))
        << " compared=" << shared_width << "x" << shared_height
        << " textures=" << sdl_view_->texture_bytes()
        << " frames=" << sdl_view_->frame_count() << "\n";
}

bool C1WindowsDocument::dump_renderer_frame(const std::string& path) {
    if (renderer_ == nullptr || gdi_host_ == nullptr ||
        renderer_->dib_pixels() == nullptr || renderer_->dib_width() <= 0 ||
        renderer_->dib_height() <= 0) {
        return false;
    }
    const auto entries = gdi_host_->read_palette_entries(game_palette());
    std::array<creatures1::display::FrameColour, 256> palette{};
    for (std::size_t index = 0; index < palette.size(); ++index) {
        palette[index] = {entries[index].red, entries[index].green,
                          entries[index].blue};
    }
    // The back buffer is a top-down 8-bit DIB, rows padded to four bytes.
    const int width = renderer_->dib_width();
    const creatures1::display::RgbFrame frame =
        creatures1::display::expand_indexed_frame(
            renderer_->dib_pixels(), width, renderer_->dib_height(),
            (width + 3) & ~3, palette);
    const std::vector<std::uint8_t> bmp =
        creatures1::display::encode_bmp24(frame);
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bmp.data()),
              static_cast<std::streamsize>(bmp.size()));
    return static_cast<bool>(out);
}

bool C1WindowsDocument::write_renderer_dib_rect(
    const creatures1::world::WorldRect& world_rect,
    std::string_view output_path) {
    if (renderer_ == nullptr || renderer_->dib_pixels() == nullptr ||
        renderer_->dib_width() <= 0 || renderer_->dib_height() <= 0) {
        return false;
    }

    const creatures1::world::ViewportBounds viewport{
        renderer_->viewport_left(), renderer_->viewport_top(),
        renderer_->viewport_right(), renderer_->viewport_bottom()};
    creatures1::world::WorldRect viewport_rect{};
    creatures1::world::convert_world_rect_to_viewport_rect(
        viewport, viewport_rect, world_rect);
    if (viewport_rect.min_x < 0 || viewport_rect.min_y < 0 ||
        viewport_rect.max_x > renderer_->dib_width() ||
        viewport_rect.max_y > renderer_->dib_height() ||
        viewport_rect.max_x <= viewport_rect.min_x ||
        viewport_rect.max_y <= viewport_rect.min_y) {
        return false;
    }

    // The back buffer is a top-down DIB (biHeight = -height, as
    // CreateBackBufferDIB @ 0x00413a20 makes it), and WriteDibRectToFile
    // turns a top-down DIB's rows over so the file is bottom-up, as the
    // kits read it.  Passing the height as positive wrote every Owner's Kit
    // photograph upside down.
    const creatures1::display::IndexedDib dib{
        8, renderer_->dib_width(), -renderer_->dib_height(),
        renderer_->dib_pixels()};
    const creatures1::display::PixelRect source_rect{
        viewport_rect.min_x, viewport_rect.min_y, viewport_rect.max_x,
        viewport_rect.max_y};
    WindowsDibFileSystem files;
    return creatures1::display::write_dib_rect_to_file(
        dib, source_rect, output_path, files);
}

void C1WindowsDocument::request_renderer_origin(int world_x, int world_y) {
    if (renderer_ != nullptr) {
        renderer_->request_viewport_origin(world_x, world_y);
        return;
    }
    // Native constructs CWorldRenderer in the SFCView constructor (0x00436440),
    // so SFCDoc::Serialize's RequestViewportOrigin always reaches a live
    // renderer and the world opens at its saved camera position.  This port
    // creates the renderer later (initial update / first draw); hold the
    // request and apply it when the renderer is created instead of dropping it
    // and opening every world at 0,0.
    pending_renderer_origin_ = std::make_pair(world_x, world_y);
}

// A loaded world opens at its saved camera position.  Requested (scrolled
// to) with Smooth Scrolling on, a saved spot within a screen of 0,0 panned
// in from the corner over several seconds.
void C1WindowsDocument::place_renderer_origin(int world_x, int world_y) {
    creatures1::common::lab_trace(creatures1::common::LabTrace::camera,
                                  "place saved origin to=%d,%d renderer=%d",
                                  world_x, world_y, renderer_ != nullptr ? 1 : 0);
    if (renderer_ != nullptr) {
        renderer_->reset_navigation();
        renderer_->set_viewport_origin(world_x, world_y);
        return;
    }
    pending_renderer_origin_ = std::make_pair(world_x, world_y);
}

// SFCDoc::Serialize @004317d5 reads the mode of g_SFCView, which native
// constructs, in follow mode (SFCView's constructor @004366ab), before the
// first world loads.  This port initialises the view's state in
// OnInitialUpdate, after that load, so the switch is held and applied once
// the state exists (C1WindowsView::OnInitialUpdate); a later load finds the
// view and switches it at once.
void C1WindowsDocument::leave_follow_navigation_after_load() {
    if (world_view_ != nullptr) {
        world_view_->set_navigation_mode(
            creatures1::ui::ViewportNavigationMode::manual);
        return;
    }
    manual_navigation_pending_ = true;
}

bool C1WindowsDocument::take_manual_navigation_pending() {
    const bool pending = manual_navigation_pending_;
    manual_navigation_pending_ = false;
    return pending;
}

void C1WindowsDocument::center_renderer_on_world_point_if_in_navigation_bounds(
    int world_x, int world_y) {
    if (renderer_ != nullptr) {
        renderer_->center_viewport_on_world_point_if_in_navigation_bounds(
            world_x, world_y);
    }
}

void C1WindowsDocument::set_renderer_debug_highlight_rect(int left, int top,
                                                          int right,
                                                          int bottom) {
    if (renderer_ != nullptr) {
        renderer_->set_debug_highlight_rect(left, top, right, bottom);
    }
}

void C1WindowsDocument::queue_renderer_dirty_world_rect(
    const creatures1::world::WorldRect& rect) {
    if (renderer_ != nullptr) {
        renderer_->queue_dirty_world_rect(rect.min_x, rect.min_y, rect.max_x,
                                          rect.max_y);
    }
}

void C1WindowsDocument::set_renderer_smooth_scrolling(bool enabled) {
    if (renderer_ != nullptr) {
        renderer_->set_smooth_scrolling_enabled(enabled);
    }
}

void C1WindowsDocument::present_renderer_view(void* device_context) {
    if (renderer_ != nullptr && device_context != nullptr) {
        renderer_->redraw_full_view(device_context);
    }
}

void C1WindowsDocument::fill_view_background_black(void* device_context) const {
    if (renderer_view_ == nullptr || device_context == nullptr) {
        return;
    }
    CDC* dc = CDC::FromHandle(static_cast<HDC>(device_context));
    if (dc == nullptr) {
        return;
    }
    CRect client_rect;
    renderer_view_->GetClientRect(&client_rect);
    dc->FillSolidRect(&client_rect, RGB(0, 0, 0));
}

bool C1WindowsDocument::is_live_object(
    const creatures1::objects::Object* object) const {
    return world_runtime_ != nullptr && world_runtime_->is_live_object(object);
}

std::size_t C1WindowsDocument::non_scenery_object_count() const {
    return world_runtime_ == nullptr ? 0 : world_runtime_->object_count();
}

creatures1::objects::Object* C1WindowsDocument::non_scenery_object_at( std::size_t index) const {
    return world_runtime_ == nullptr ? nullptr
                                      : world_runtime_->object_at(index);
}

creatures1::objects::Object* C1WindowsDocument::pointer_tool() const {
    return pointer_tool_;
}

bool C1WindowsDocument::has_favourite_place(std::size_t index) const {
    return semantic_document_ != nullptr &&
           index < semantic_document_->favourite_place_count;
}

std::size_t C1WindowsDocument::favourite_place_count() const {
    return semantic_document_ == nullptr
               ? 0
               : semantic_document_->favourite_place_count;
}

std::string C1WindowsDocument::favourite_place_name(std::size_t index) const {
    return has_favourite_place(index)
               ? semantic_document_->favourite_places[index].name
               : std::string();
}

namespace {

// DocumentFavouritePlaceHost for the Add command.  The name comes from the
// recovered dialog 142; the viewport origin and the menu append are the
// document's and the frame's existing operations.
class AddFavouritePlaceHost final
    : public creatures1::application::DocumentFavouritePlaceHost {
public:
    explicit AddFavouritePlaceHost(C1WindowsDocument& document)
        : document_(document) {}

    bool prompt_for_favourite_place_name(std::string& out_name) override {
        C1AddFavouritePlaceDialog dialog;
        if (dialog.DoModal() != IDOK || dialog.place_name().IsEmpty()) {
            return false;
        }
        out_name = dialog.place_name().GetString();
        return true;
    }

    std::int16_t current_viewport_origin_x() const override {
        return static_cast<std::int16_t>(document_.renderer_viewport_left());
    }

    std::int16_t current_viewport_origin_y() const override {
        return static_cast<std::int16_t>(document_.renderer_viewport_top());
    }

    bool append_favourite_place_menu(std::uint32_t command_id,
                                     const std::string& name) override {
        C1MainFrame* frame = active_main_frame();
        if (frame == nullptr) {
            return false;
        }
        // Both operations are MainFrameActivationPlatform members; reach them
        // through that interface rather than widening the frame's access.
        auto& activation =
            static_cast<creatures1::application::MainFrameActivationPlatform&>(
                *frame);
        creatures1::ui::MenuHandle* menu = activation.favourite_places_menu();
        if (menu == nullptr) {
            return false;
        }
        activation.append_favourite_place_menu_item(*menu, command_id, name);
        return true;
    }

private:
    C1WindowsDocument& document_;
};

} // namespace

void C1WindowsDocument::add_favourite_place_from_viewport() {
    if (semantic_document_ == nullptr) {
        return;
    }
    AddFavouritePlaceHost host(*this);
    semantic_document_->add_favourite_place_from_current_viewport(host);
}

namespace {

// FavouritePlaceRemovalHost over the document's six places and the frame's
// Camera menu.  Without a menu only the places change.
class RemoveFavouritePlaceHost final
    : public creatures1::application::FavouritePlaceRemovalHost {
public:
    RemoveFavouritePlaceHost(creatures1::application::Document& document,
                             HMENU menu)
        : document_(document), menu_(menu) {}

    std::size_t favourite_place_count() const override {
        return document_.favourite_place_count;
    }
    creatures1::application::FavouritePlace& favourite_place_at(
        std::size_t index) override {
        return document_.favourite_places[index];
    }
    void set_favourite_place_count(std::size_t count) override {
        document_.favourite_place_count = count;
    }
    void modify_favourite_place_menu(std::uint32_t menu_id,
                                     std::string_view name) override {
        if (menu_ != nullptr) {
            ::ModifyMenuA(menu_, menu_id, MF_BYCOMMAND | MF_STRING, menu_id,
                          std::string(name).c_str());
        }
    }
    void remove_favourite_place_menu(std::uint32_t menu_id) override {
        if (menu_ != nullptr) {
            ::RemoveMenu(menu_, menu_id, MF_BYCOMMAND);
        }
    }

private:
    creatures1::application::Document& document_;
    HMENU menu_;
};

} // namespace

void C1WindowsDocument::remove_favourite_place_at(std::size_t index) {
    if (semantic_document_ == nullptr ||
        index >= semantic_document_->favourite_place_count) {
        return;
    }
    C1MainFrame* frame = active_main_frame();
    HMENU camera_menu = nullptr;
    if (frame != nullptr) {
        auto& activation = static_cast<
            creatures1::application::MainFrameActivationPlatform&>(*frame);
        const auto* menu = dynamic_cast<C1NativeMenuHandle*>(
            activation.favourite_places_menu());
        if (menu != nullptr) {
            camera_menu = menu->native_menu();
        }
    }
    // RemoveFavouritePlaceAtIndex @ 0x00435200 moves the later places and
    // their Camera menu entries (command 0x8053 + slot) down, removes the
    // last entry and empties the free slots' names.
    RemoveFavouritePlaceHost host(*semantic_document_, camera_menu);
    creatures1::application::remove_favourite_place_at_index(
        host, static_cast<int>(index));
    if (camera_menu != nullptr) {
        frame->DrawMenuBar();
    }
}

namespace {

class FavouritePlaceViewport final
    : public creatures1::application::DocumentViewportHost {
public:
    FavouritePlaceViewport(C1WindowsDocument& document, C1WindowsView* view)
        : document_(document), view_(view) {}
    void set_viewport_navigation_mode(std::uint32_t mode) override {
        if (view_ != nullptr) {
            view_->set_navigation_mode(
                static_cast<creatures1::ui::ViewportNavigationMode>(mode));
        }
    }
    void request_viewport_origin(std::uint32_t origin_x,
                                 std::uint32_t origin_y) override {
        document_.request_renderer_origin(static_cast<int>(origin_x),
                                          static_cast<int>(origin_y));
    }

private:
    C1WindowsDocument& document_;
    C1WindowsView* view_;
};

} // namespace

void C1WindowsDocument::request_favourite_place(std::size_t index) {
    if (semantic_document_ == nullptr) {
        return;
    }
    FavouritePlaceViewport viewport(*this, world_view_);
    semantic_document_->go_to_favourite_place(viewport, index);
}

bool C1WindowsDocument::read_view_setting(std::string_view name, std::uint32_t& value, std::uint32_t default_value) const {
    HKEY key = nullptr;
    if (!open_c1_secondary_registry(key, KEY_READ)) {
        value = default_value;
        return false;
    }
    const std::string value_name(name);
    const bool present = read_registry_dword(
        key, value_name.c_str(), value);
    RegCloseKey(key);
    if (!present) {
        value = default_value;
    }
    return present;
}

void C1WindowsDocument::write_view_setting(std::string_view name, std::uint32_t value) {
    HKEY key = nullptr;
    if (open_c1_secondary_registry(key, KEY_SET_VALUE)) {
        const std::string value_name(name);
        write_registry_dword(key, value_name.c_str(), value);
        RegCloseKey(key);
    }
}

bool C1WindowsDocument::read_view_setting_pair(std::string_view name, std::uint32_t (&values)[2]) const {
    HKEY key = nullptr;
    if (!open_c1_secondary_registry(key, KEY_READ)) {
        return false;
    }
    const std::string value_name(name);
    std::uint32_t buffer[2] = {};
    DWORD byte_count = sizeof(buffer);
    const bool present =
        RegQueryValueExA(key, value_name.c_str(), nullptr, nullptr,
                         reinterpret_cast<LPBYTE>(buffer),
                         &byte_count) == ERROR_SUCCESS;
    RegCloseKey(key);
    if (present) {
        values[0] = buffer[0];
        values[1] = buffer[1];
    }
    return present;
}

void C1WindowsDocument::write_view_setting_pair(std::string_view name, const std::uint32_t (&values)[2]) {
    HKEY key = nullptr;
    if (open_c1_secondary_registry(key, KEY_SET_VALUE)) {
        const std::string value_name(name);
        RegSetValueExA(key, value_name.c_str(), 0, REG_BINARY,
                       reinterpret_cast<const BYTE*>(values),
                       sizeof(values));
        RegCloseKey(key);
    }
}

void C1WindowsDocument::resize_renderer_for_view(CWnd& view, int client_width, int client_height) {
    ensure_renderer(view);
    if (renderer_ != nullptr) {
        // neorender: the renderer works in world pixels; with the view
        // zoomed, that is the client size divided by the zoom, rounded up
        // so the last partly shown world pixel is still drawn.
        const float zoom = world_zoom_factor();
        if (zoom != 1.0f && zoom > 0.0f && client_width > 0 && client_height > 0) {
            client_width = (std::max)(
                1, static_cast<int>(std::ceil(
                       static_cast<float>(client_width) / zoom - 0.001f)));
            client_height = (std::max)(
                1, static_cast<int>(std::ceil(
                       static_cast<float>(client_height) / zoom - 0.001f)));
        }
        renderer_->resize_back_buffer_for_viewport(
            view.GetSafeHwnd(), client_width, client_height);
    }
}

void C1WindowsDocument::invalidate_renderer_view() {
    if (renderer_view_ != nullptr && renderer_view_->GetSafeHwnd() != nullptr) {
        renderer_view_->Invalidate(FALSE);
    }
}

bool C1WindowsDocument::world_renderer_exists() const { return renderer_ != nullptr; }


std::uint32_t C1WindowsDocument::query_new_palette() {
    return renderer_ == nullptr ? 1 : renderer_->realize_palette();
}

void C1WindowsDocument::realize_world_renderer_palette() {
    if (renderer_ != nullptr) {
        static_cast<void>(renderer_->realize_palette());
    }
}

bool C1WindowsDocument::palette_focus_is_view(const CWnd* palette_focus_window) const {
    return palette_focus_window != nullptr &&
           renderer_view_ != nullptr &&
           palette_focus_window->GetSafeHwnd() ==
               renderer_view_->GetSafeHwnd();
}

void* C1WindowsDocument::game_palette() const {
    return creatures1::platform::WindowsPalettePlatform::native_handle(
        game_palette_.native_palette.get());
}

std::uint32_t C1WindowsDocument::realize_palette(void* owner_window, void* palette) {
    return gdi_host_ == nullptr
               ? 0
               : gdi_host_->realize_palette(owner_window, palette);
}

void C1WindowsDocument::invalidate_window(void* owner_window) {
    if (gdi_host_ != nullptr) {
        gdi_host_->invalidate_window(owner_window);
    }
}

bool C1WindowsDocument::owner_is_minimized(void* owner_window) const {
    return gdi_host_ != nullptr &&
           gdi_host_->owner_is_minimized(owner_window);
}

creatures1::display::Gallery* C1WindowsDocument::background_gallery() const {
    return world_runtime_ == nullptr
               ? nullptr
               : world_runtime_->map_data().background_gallery();
}

std::size_t C1WindowsDocument::entity_count() const {
    return world_runtime_ == nullptr ? 0 : world_runtime_->entity_count();
}

const creatures1::objects::Entity* C1WindowsDocument::entity_at( std::size_t index) const {
    return world_runtime_ == nullptr ? nullptr
                                      : world_runtime_->entity_at(index);
}

// The hand is the cursor: drawn over everything, what it holds included.
const creatures1::objects::Entity* C1WindowsDocument::topmost_entity() const {
    return pointer_tool_ == nullptr ? nullptr : pointer_tool_->entity();
}

void C1WindowsDocument::report_invalid_render_registry_index() const {
    // The render policy plate @ 00412aa0 names invalid-index/MFC exception
    // behaviour as a host contract; same convention as the other registries.
    throw std::out_of_range("C1 render entity registry index");
}


void C1WindowsDocument::report_invalid_sprite_image(
    const creatures1::objects::Entity& entity) const {
    // Logged under the Log menu's Graphics category (bit 3), the same console
    // path as world-save failures, rather than to a file of its own.
    C1DebugConsoleDialog* console = active_debug_console();
    if (console == nullptr) {
        return;
    }
    constexpr std::uint32_t kGraphicsLogCategory = 1u << 3;
    const creatures1::display::Gallery* gallery = entity.gallery();
    creatures1::common::debug_log(
        *console, kGraphicsLogCategory,
        "Invalid render image: entity=%p gallery=%p index=%u count=%u x=%d y=%d\n",
        static_cast<const void*>(&entity), static_cast<const void*>(gallery),
        static_cast<unsigned>(entity.current_image_index()),
        gallery == nullptr ? 0U : static_cast<unsigned>(gallery->image_count),
        entity.world_x(), entity.world_y());
}

void C1WindowsDocument::blit_image_to_dib( creatures1::display::Image& image, std::uint8_t* dib_pixels, int world_x, int world_y, const creatures1::world::WorldRect& clip_rect, const creatures1::world::WorldRect& view_rect, bool direct_copy) {
    if (resources_ == nullptr || dib_pixels == nullptr) {
        return;
    }
    image.blit_to_dib(
        dib_pixels, world_x, world_y, clip_rect, view_rect, direct_copy,
        pixel_cache_, sprite_files_,
        sprite_file_search_paths(),
        *resources_);
}

creatures1::display::Gallery* C1WindowsDocument::acquire_overlay_gallery( std::uint32_t gallery_identifier) {
    return acquire_gallery(gallery_identifier, 0, 1, false);
}

void* C1WindowsDocument::create_memory_dc() {
    return gdi_host_ == nullptr ? nullptr : gdi_host_->create_memory_dc();
}

void* C1WindowsDocument::create_indexed_dib(void* memory_dc, int width, int height, std::uint8_t*& pixels) {
    return gdi_host_ == nullptr
               ? nullptr
               : gdi_host_->create_indexed_dib(memory_dc, width, height,
                                               pixels);
}

void* C1WindowsDocument::select_bitmap(void* memory_dc, void* bitmap) {
    return gdi_host_ == nullptr
               ? nullptr
               : gdi_host_->select_bitmap(memory_dc, bitmap);
}

void C1WindowsDocument::delete_object(void* object) {
    if (gdi_host_ != nullptr) {
        gdi_host_->delete_object(object);
    }
}

void C1WindowsDocument::delete_dc(void* memory_dc) {
    if (gdi_host_ != nullptr) {
        gdi_host_->delete_dc(memory_dc);
    }
}

void C1WindowsDocument::bit_blt(void* target_context, int destination_x, int destination_y, int width, int height, void* source_context, int source_x, int source_y, std::uint32_t raster_operation) {
    // neorender: the 8-bit renderer has updated its back buffer; with SDL
    // drawing the main view, that becomes one SDL frame instead of a blit.
    if (presents_through_sdl(target_context)) {
        request_sdl_frame_for(target_context);
        return;
    }
    if (gdi_host_ != nullptr) {
        gdi_host_->bit_blt(target_context, destination_x, destination_y,
                           width, height, source_context, source_x,
                           source_y, raster_operation);
    }
}

void C1WindowsDocument::draw_dirty_world_outline( void* target_context, const creatures1::world::WorldRect& dirty_world_rect, const creatures1::world::WorldRect& viewport_rect) {
    if (presents_through_sdl(target_context)) {
        return;  // the SDL frame draws the outline
    }
    if (gdi_host_ != nullptr) {
        gdi_host_->draw_dirty_world_outline(target_context,
                                            dirty_world_rect,
                                            viewport_rect);
    }
}

std::array<creatures1::display::RendererPaletteEntry, 0x100> C1WindowsDocument::read_palette_entries(void* palette) const {
    return gdi_host_ == nullptr
               ? std::array<creatures1::display::RendererPaletteEntry,
                            0x100>{}
               : gdi_host_->read_palette_entries(palette);
}

void C1WindowsDocument::set_dib_colour_table( void* memory_dc, const std::array<creatures1::display::RendererDibColour, 0x100>& colours) {
    if (gdi_host_ != nullptr) {
        gdi_host_->set_dib_colour_table(memory_dc, colours);
    }
}

void C1WindowsDocument::fill_client_background_black(void* device_context) {
    if (presents_through_sdl(device_context)) {
        request_sdl_frame_for(device_context);  // a GDI fill would only flash
        return;
    }
    if (gdi_host_ != nullptr) {
        gdi_host_->fill_client_background_black(device_context);
    }
}

void C1WindowsDocument::present_dirty_world_rect(
    void* owner_window, const creatures1::world::WorldRect& world_rect,
    const creatures1::world::WorldRect& /*viewport_rect*/) {
    // A document can own both the main world renderer and the creature eye
    // renderer.  Dirty rectangles are emitted by WorldRenderer, so retain
    // that owner identity all the way to presentation; otherwise an eye-view
    // follow tick repaints the main view with the eye renderer's coordinates.
    if (eye_view_ != nullptr &&
        owner_window == static_cast<void*>(eye_view_->GetSafeHwnd())) {
        eye_view_->present_world_rect(world_rect);
        return;
    }
    present_renderer_rect(world_rect);
}

void C1WindowsDocument::present_current_view(
    void* owner_window, const creatures1::world::WorldRect& viewport_rect) {
    const TickDrawScope draw_timing;
    // The eye view owns a second, separate WorldRenderer (windows_views_
    // host.cpp), but it too is constructed with this document as its
    // WorldRendererHost -- the same interface the main view's renderer
    // uses. Without checking owner_window, every present_current_view
    // callback (from either renderer) always drew into the MAIN view's
    // DC via present_renderer_rect()'s hardcoded renderer_/gdi_host_,
    // regardless of which window's WorldRenderer actually triggered it.
    // The eye view's own window therefore never received a single real
    // paint -- it stayed black -- while the main view silently absorbed
    // extra redraws it didn't ask for.
    if (eye_view_ != nullptr &&
        owner_window == static_cast<void*>(eye_view_->GetSafeHwnd())) {
        eye_view_->present_world_rect(viewport_rect);
        return;
    }
    present_renderer_rect(viewport_rect);
}

void C1WindowsDocument::move_renderable_objects(int delta_x, int delta_y) {
    // ScrollViewport @ 00412f30 shifts every renderable object by the same
    // effective delta after the viewport origin moves.
    if (world_runtime_ == nullptr) {
        return;
    }
    for (std::size_t index = 0; index < world_runtime_->renderable_count();
         ++index) {
        creatures1::objects::Object* object =
            world_runtime_->renderable_at(index);
        if (object != nullptr) {
            object->move_by(delta_x, delta_y);
        }
    }
}


namespace {

// UpdateViewAnchoredObjects @ 00413950 works through the object's own
// bounds mode, classifier and slot-21 move operation. Creature's Skeleton
// additionally needs the document's layout hosts to reposition its feet.
class ObjectViewAnchor final : public creatures1::objects::ViewAnchorObject {
public:
    ObjectViewAnchor(creatures1::objects::Object& object,
                     C1WindowsDocument& document)
        : object_(object), document_(document) {}

    bool is_view_unbounded() const override {
        return object_.uses_unbounded_world_position();
    }
    bool is_creature() const override {
        return ((object_.classifier_base() >> 24) & 0xff) == 4;
    }
    int current_visual_height() const override {
        return object_.current_visual_height();
    }
    int current_visual_width() const override {
        return object_.current_visual_width();
    }
    void move_to(int world_x, int world_y) override {
        if (auto* compound =
                dynamic_cast<creatures1::objects::CompoundObject*>(&object_)) {
            compound->move_to(world_x, world_y);
            return;
        }
        if (auto* simple =
                dynamic_cast<creatures1::objects::SimpleObject*>(&object_)) {
            simple->move_to(world_x, world_y);
            return;
        }
        if (auto* scenery =
                dynamic_cast<creatures1::objects::Scenery*>(&object_)) {
            scenery->move_to(world_x, world_y);
            return;
        }
        if (auto* skeleton =
                dynamic_cast<creatures1::creatures::Skeleton*>(&object_)) {
            // Native slot 21 @ 0043c070, including held/edit creatures.
            skeleton->set_down_foot_position_and_recompute_layout(
                world_x, world_y, document_, document_);
        }
    }

private:
    creatures1::objects::Object& object_;
    C1WindowsDocument& document_;
};

} // namespace

void C1WindowsDocument::update_view_anchored_objects() {
    if (world_runtime_ == nullptr) {
        return;
    }

    // ViewAnchorInput's first two fields are the CLIENT position;
    // update_view_anchored_objects adds the viewport itself.  Passing the
    // world position here counted the viewport twice.
    const creatures1::objects::ViewAnchorInput view{
        mouse_client_x(), mouse_client_y(), renderer_viewport_left(),
        renderer_viewport_top()};

    creatures1::objects::Object* pointer = pointer_tool();
    creatures1::objects::Object* edit = edit_object();
    std::optional<ObjectViewAnchor> pointer_anchor;
    std::optional<ObjectViewAnchor> edit_anchor;
    if (pointer != nullptr) {
        pointer_anchor.emplace(*pointer, *this);
    }
    if (edit != nullptr) {
        edit_anchor.emplace(*edit, *this);
    }

    // The anchoring skips the pointer tool in the renderable list by
    // identity, as the native compares object pointers, so the hand's entry
    // must be the same anchor that is passed as the pointer tool.  A separate
    // wrapper made the empty hand the first unbounded object: it was moved to
    // the mouse and then 16 pixels above it, as if it held itself.
    std::vector<ObjectViewAnchor> anchors;
    std::vector<creatures1::objects::ViewAnchorObject*> anchor_pointers;
    anchors.reserve(world_runtime_->renderable_count());
    anchor_pointers.reserve(world_runtime_->renderable_count());
    for (std::size_t index = 0; index < world_runtime_->renderable_count();
         ++index) {
        creatures1::objects::Object* object =
            world_runtime_->renderable_at(index);
        if (object == nullptr) {
            continue;
        }
        if (object == pointer) {
            anchor_pointers.push_back(&*pointer_anchor);
            continue;
        }
        anchors.emplace_back(*object, *this);
        anchor_pointers.push_back(&anchors.back());
    }
    creatures1::objects::update_view_anchored_objects(
        &view, {anchor_pointers.data(), anchor_pointers.size()},
        pointer_anchor ? &*pointer_anchor : nullptr,
        edit_anchor ? &*edit_anchor : nullptr);
}


bool C1WindowsDocument::selected_creature_is_edit_object() const {
    const creatures1::creatures::Creature* creature = selected_creature();
    if (creature == nullptr || edit_object_ == nullptr) {
        return false;
    }

    // The application stores a Creature separately from the Object registry;
    // its Skeleton is the Object identity used by the edit-object state.
    // Native follow-selection skips viewport tracking while that same
    // Skeleton is being carried, so compare through the existing ownership
    // adapter rather than comparing unrelated Creature/Object addresses.
    return edit_object_ == &creature->skeleton();
}


bool C1WindowsDocument::selected_creature_is_bounded() const {
    const creatures1::creatures::Creature* creature = selected_creature();
    return creature != nullptr &&
           creature->skeleton().bounds_mode() !=
               creatures1::objects::Object::BoundsMode::unbounded_1;
}


bool C1WindowsDocument::selected_creature_down_foot(int& world_x, int& world_y) const {
    const creatures1::creatures::Creature* creature = selected_creature();
    if (creature == nullptr) {
        return false;
    }
    world_x = creature->skeleton().down_foot_x;
    world_y = creature->skeleton().down_foot_y;
    return true;
}

creatures1::world::WorldRect C1WindowsDocument::navigation_bounds() const {
    return {0, 0, creatures1::world::kWorldWidth,
            creatures1::world::kWorldHeight};
}

bool C1WindowsDocument::contains_point(const creatures1::world::WorldRect& bounds, int world_x, int world_y) const {
    if (world_y < bounds.min_y || world_y >= bounds.max_y) {
        return false;
    }
    int left = bounds.min_x;
    int right = bounds.max_x;
    if (right - left >= creatures1::world::kWorldWidth) {
        return true;
    }
    if (right > creatures1::world::kWorldWidth) {
        return world_x >= left ||
               world_x < right - creatures1::world::kWorldWidth;
    }
    return world_x >= left && world_x < right;
}

void C1WindowsDocument::ensure_resource_hosts() {
    if (resources_ != nullptr) {
        return;
    }

    const std::string fallback = current_directory_with_separator();
    for (std::size_t index = 0; index < resource_paths_.size(); ++index) {
        if (g_active_primary_directories != nullptr &&
            !g_active_primary_directories->paths[index].empty()) {
            resource_paths_[index] =
                g_active_primary_directories->paths[index];
        } else {
            resource_paths_[index] = fallback;
        }
    }

    creatures1::application::C1ResourceDirectories directories;
    directories.primary_resource_directories = resource_paths_;
    for (std::size_t index = 0; index < resource_paths_.size(); ++index) {
        directories.secondary_resource_directories[index] =
            secondary_resource_directory(index);
    }
    directories.body_data_directory =
        resource_paths_[kBodyDataDirectoryIndex];
    creature_resources_ = std::make_unique<
        creatures1::platform::C1CreatureResourceHost>(
            files_,
            secondary_resource_directory(kGeneticsDirectoryIndex),
            resource_paths_[kGeneticsDirectoryIndex],
            resource_paths_[kMainDirectoryIndex]);
    resources_ = std::make_unique<
        creatures1::application::C1ResourceHost>(
        std::move(directories), files_);
    palette_files_ = std::make_unique<
        creatures1::application::C1PaletteDtaHost>(files_);
    palette_platform_ = std::make_unique<
        creatures1::platform::WindowsPalettePlatform>(nullptr);
    files_.set_sources(
        {[this] { return s32_sprite_colours(); },
         [this] { return sprite_file_search_paths(); }});
}

const creatures1::display::PaletteDtaBuffer*
C1WindowsDocument::s32_sprite_colours() {
    // Read here rather than taken from the game palette: a world's sprite
    // indexes are read while its file loads, before the palette is set up.
    // PALETTE.DTA is the install's, the same for every world.
    if (!s32_sprite_colours_loaded_ && palette_files_ != nullptr) {
        s32_sprite_colours_loaded_ = creatures1::display::load_palette_dta_into_buffer(
            s32_sprite_colours_, *palette_files_,
            resource_paths_[kPaletteDirectoryIndex]);
    }
    return s32_sprite_colours_loaded_ ? &s32_sprite_colours_ : nullptr;
}

void C1WindowsDocument::forget_made_sprites() {
    files_.clear();
    s32_sprite_colours_loaded_ = false;
}

void C1WindowsDocument::ensure_renderer(CWnd& view, bool smooth_scrolling_enabled) {
    if (renderer_ != nullptr) {
        return;
    }
    CRect client_rect;
    view.GetClientRect(&client_rect);
    gdi_host_ = std::make_unique<
        creatures1::platform::WindowsWorldRendererGdiHost>(
            view.GetSafeHwnd());
    renderer_view_ = &view;
    renderer_ = std::make_unique<creatures1::display::WorldRenderer>(
        *this, view.GetSafeHwnd(), view.GetScrollPos(SB_HORZ),
        view.GetScrollPos(SB_VERT), renderer_initial_viewport_width_,
        renderer_initial_viewport_height_, nullptr,
        smooth_scrolling_enabled, 0);
    renderer_->resize_back_buffer_for_viewport(
        view.GetSafeHwnd(), (std::max)(1, client_rect.Width()),
        (std::max)(1, client_rect.Height()));
    renderer_->realize_palette();
    create_sdl_view(view);
    if (pending_renderer_origin_.has_value()) {
        const auto [origin_x, origin_y] = *pending_renderer_origin_;
        pending_renderer_origin_.reset();
        creatures1::common::lab_trace(creatures1::common::LabTrace::camera,
                                      "place pending origin to=%d,%d",
                                      origin_x, origin_y);
        // Placed, not scrolled to (see place_renderer_origin).
        renderer_->set_viewport_origin(origin_x, origin_y);
    }
}

void C1WindowsDocument::present_renderer_rect(const creatures1::world::WorldRect& rect) {
    if (renderer_ == nullptr || gdi_host_ == nullptr) {
        return;
    }
    void* device_context = gdi_host_->acquire_client_context();
    if (device_context != nullptr) {
        renderer_->present_world_rect(device_context, rect);
        gdi_host_->release_client_context(device_context);
    }
}

C1WindowsDocument::ArchiveHost::ArchiveHost(C1WindowsDocument& document, CArchive& archive) : document_(document), stream_(archive) {
    objects_ = std::make_unique<creatures1::platform::MfcDynamicObjectTable>(
        stream_,
        [this](std::string_view name, std::uint16_t schema) {
            return create_object(name, schema);
        },
        [this](void* object, std::string_view name,
               creatures1::platform::MfcObjectArchive& archive) {
            read_object(object, name, archive);
        },
        [this](const void* object, std::string_view name,
               creatures1::platform::MfcObjectArchive& archive) {
            write_object(object, name, archive);
        },
        [this](const void* object, std::string_view requested) {
            return runtime_class(object, requested);
        },
        [](std::string_view name) { return class_schema(name); },
        [](std::string_view actual, std::string_view requested) {
            return compatible_class(actual, requested);
        });
    // Objects reading their own scripts install them into the document's
    // script table, as native Object::Serialize does on load.
    objects_->set_script_install_host(&document_);
    document_.active_archive_stream_ = &stream_;
    document_.active_object_table_ = objects_.get();
}

C1WindowsDocument::ArchiveHost::~ArchiveHost() {
    document_.active_object_table_ = nullptr;
    document_.active_archive_stream_ = nullptr;
}

bool C1WindowsDocument::ArchiveHost::loading() const { return stream_.loading(); }


void C1WindowsDocument::ArchiveHost::serialize_map_data() {
    require_runtime();
    // MapData is the document root object and is streamed as a dynamic MFC
    // object, not as inline content: World.sfc opens with the class record
    // ffff 0001 0007 "MapData".  Reading its payload directly consumed that
    // header as map bytes and desynchronised every later object reference.
    if (loading()) {
        objects_->read_object_reference("MapData");
        return;
    }
    objects_->write_object_reference(&document_.world_runtime_->map_data(),
                                     "MapData");
}

void C1WindowsDocument::ArchiveHost::serialize_map_data_payload() {
    creatures1::platform::MfcMapDataArchive archive(
        stream_,
        [this]() {
            return static_cast<creatures1::display::Gallery*>(
                objects_->read_object_reference("CGallery"));
        },
        [this](creatures1::display::Gallery* gallery) {
            objects_->write_object_reference(gallery, "CGallery");
        });
    creatures1::world::serialize_map_data(
        document_.world_runtime_->map_data(), archive);
}

std::size_t C1WindowsDocument::ArchiveHost::non_scenery_object_count() const {
    return document_.world_runtime_ == nullptr
               ? 0
               : document_.world_runtime_->object_count();
}

std::int32_t C1WindowsDocument::ArchiveHost::read_non_scenery_object_count() {
    return stream_.read_int32();
}

void C1WindowsDocument::ArchiveHost::write_non_scenery_object_count(std::int32_t count) {
    stream_.write_int32(count);
}

void C1WindowsDocument::ArchiveHost::serialize_non_scenery_object(std::size_t index) {
    require_runtime();
    if (loading()) {
        // The registry position is NOT the archive slot.  An object first
        // reached as a nested reference inside an earlier record is
        // constructed -- and so registered -- at that point, and its own slot
        // later in the list is only a back-reference; worldpopulated has two.
        // The load simply reads each slot and lets construction populate the
        // registry, exactly as the native does.
        // SFCDoc::Serialize @ 0x004311a0 reads the count and then calls
        // ReadObject(Object) that many times, discarding every result: the
        // objects register themselves as they are constructed.  A slot can
        // legitimately be null, because the save loop writes whatever the
        // registry holds and the registry can carry holes -- rejecting one
        // turns a world the original loads into a startup failure.
        (void)objects_->read_object_reference("Object");
        (void)index;
        return;
    }
    try {
        objects_->write_object_reference(
            document_.world_runtime_->object_at(index), "Object");
    } catch (const std::exception& error) {
        throw annotate_archive_failure("non-scenery", index,
                                       stream_.stream_position(), error);
    } catch (CException* error) {
        char message[512] = {};
        if (error != nullptr) {
            error->GetErrorMessage(message, sizeof(message));
            error->Delete();
        }
        throw annotate_archive_failure("non-scenery", index,
                                       stream_.stream_position(), message);
    }
}

std::size_t C1WindowsDocument::ArchiveHost::scenery_object_count() const {
    return document_.world_runtime_ == nullptr
               ? 0
               : document_.world_runtime_->scenery_count();
}

std::int32_t C1WindowsDocument::ArchiveHost::read_scenery_object_count() {
    return stream_.read_int32();
}

void C1WindowsDocument::ArchiveHost::write_scenery_object_count(std::int32_t count) {
    stream_.write_int32(count);
}

void C1WindowsDocument::ArchiveHost::serialize_scenery_object(std::size_t index) {
    require_runtime();
    if (loading()) {
        // Same rule as the non-scenery list: the registry position is the
        // construction order, not the archive slot.
        // The scenery loop has the same shape in the native: read, discard,
        // and let construction do the registering.  It asserts nothing about
        // what came back.
        (void)objects_->read_object_reference("Object");
        (void)index;
        return;
    }
    try {
        objects_->write_object_reference(
            document_.world_runtime_->scenery_at(index), "Object");
    } catch (const std::exception& error) {
        throw annotate_archive_failure("scenery", index,
                                       stream_.stream_position(), error);
    } catch (CException* error) {
        char message[512] = {};
        if (error != nullptr) {
            error->GetErrorMessage(message, sizeof(message));
            error->Delete();
        }
        throw annotate_archive_failure("scenery", index,
                                       stream_.stream_position(), message);
    }
}

void C1WindowsDocument::ArchiveHost::serialize_classifier_scripts() {
    if (loading()) {
        creatures1::scripting::deserialize_all_scripts(*object_archive(),
                                                        document_);
    } else {
        creatures1::scripting::serialize_all_scripts(*object_archive());
    }
}

std::int32_t C1WindowsDocument::ArchiveHost::read_viewport_origin_x() {
    return stream_.read_int32();
}

std::int32_t C1WindowsDocument::ArchiveHost::read_viewport_origin_y() {
    return stream_.read_int32();
}

std::int32_t C1WindowsDocument::ArchiveHost::viewport_origin_x() const {
    return document_.renderer_viewport_left();
}

std::int32_t C1WindowsDocument::ArchiveHost::viewport_origin_y() const {
    return document_.renderer_viewport_top();
}

void C1WindowsDocument::ArchiveHost::write_viewport_origin(std::int32_t x, std::int32_t y) {
    stream_.write_int32(x);
    stream_.write_int32(y);
}

void C1WindowsDocument::ArchiveHost::serialize_selected_creature() {
    if (loading()) {
        document_.selected_creature_entry_ = creature_for_archive_object(
            objects_->read_object_reference("Creature"));
        return;
    }
    objects_->write_object_reference(
        archive_object_for_creature(document_.selected_creature()),
        "Creature");
}

void C1WindowsDocument::ArchiveHost::serialize_favourite_place( creatures1::application::FavouritePlace& place) {
    creatures1::platform::MfcFavouritePlaceArchive archive(stream_);
    place.serialize(archive);
}

void C1WindowsDocument::ArchiveHost::serialize_main_toolbar() {
    C1MainFrame* frame = active_main_frame();
    if (frame == nullptr) {
        throw std::logic_error("C1 document archive has no main frame");
    }
    creatures1::platform::MfcToolbarArchive archive(stream_);
    frame->serialize_main_toolbar(archive);
}

std::size_t C1WindowsDocument::ArchiveHost::running_macro_count() const {
    return creatures1::scripting::g_running_macros.size();
}

std::int32_t C1WindowsDocument::ArchiveHost::read_running_macro_count() {
    return stream_.read_int32();
}

void C1WindowsDocument::ArchiveHost::write_running_macro_count(std::int32_t count) {
    stream_.write_int32(count);
}

void C1WindowsDocument::ArchiveHost::serialize_running_macro(std::size_t index) {
    // Each running macro is a dynamic MFC object record (class tag, schema and
    // name), not inline content: reading its fields directly consumed the tag
    // as macro data and desynchronised the rest of the archive.
    if (loading()) {
        objects_->read_object_reference("Macro");
        return;
    }
    if (index >= running_macro_count() ||
        creatures1::scripting::g_running_macros[index] == nullptr) {
        throw std::logic_error("C1 running macro table index mismatch");
    }
    objects_->write_object_reference(
        creatures1::scripting::g_running_macros[index], "Macro");
}

std::size_t C1WindowsDocument::ArchiveHost::world_object_count() const {
    return document_.world_runtime_ == nullptr
               ? 0
               : document_.world_runtime_->world_object_count();
}

std::int32_t C1WindowsDocument::ArchiveHost::read_world_object_count() {
    return stream_.read_int32();
}

void C1WindowsDocument::ArchiveHost::write_world_object_count(std::int32_t count) {
    stream_.write_int32(count);
}

void C1WindowsDocument::ArchiveHost::serialize_world_object(std::size_t index) {
    require_runtime();
    if (loading()) {
        auto* object = static_cast<creatures1::objects::Object*>(
            objects_->read_object_reference("Object"));
        if (object == nullptr) {
            throw std::logic_error("C1 archive has a null world object");
        }
        document_.world_runtime_->add_world_object(*object);
        return;
    }
    try {
        objects_->write_object_reference(
            document_.world_runtime_->world_object_at(index), "Object");
    } catch (const std::exception& error) {
        throw annotate_archive_failure("world", index,
                                       stream_.stream_position(), error);
    } catch (CException* error) {
        char message[512] = {};
        if (error != nullptr) {
            error->GetErrorMessage(message, sizeof(message));
            error->Delete();
        }
        throw annotate_archive_failure("world", index,
                                       stream_.stream_position(), message);
    }
}

void C1WindowsDocument::ArchiveHost::disable_loaded_world_object_ticks(std::size_t index) {
    require_runtime();
    if (index >= document_.world_runtime_->world_object_count()) {
        throw std::out_of_range("C1 loaded world-object index");
    }
    document_.world_runtime_->world_object_at(index)->disable_ticking();
}

void C1WindowsDocument::ArchiveHost::serialize_event_bar() {
    C1MainFrame* frame = active_main_frame();
    if (frame == nullptr) {
        throw std::logic_error("C1 document archive has no main frame");
    }
    creatures1::platform::MfcEventBarArchive archive(stream_, *objects_);
    frame->serialize_event_bar(archive);
}

void C1WindowsDocument::ArchiveHost::serialize_score(
    creatures1::application::DocumentScore& score) {
    creatures1::ui::Score value;
    value.hatchery_eggs_used = static_cast<int>(score.hatchery_eggs_used);
    value.natural_eggs_laid = static_cast<int>(score.natural_eggs_laid);
    value.dead_norns = static_cast<int>(score.dead_norns);
    value.living_norns = static_cast<int>(score.living_norns);
    value.population_time_accumulator =
        static_cast<int>(score.population_time_accumulator);
    creatures1::platform::MfcScoreArchive archive(stream_);
    value.serialize(archive);
    score.hatchery_eggs_used = static_cast<std::uint32_t>(
        value.hatchery_eggs_used);
    score.natural_eggs_laid = static_cast<std::uint32_t>(
        value.natural_eggs_laid);
    score.dead_norns = static_cast<std::uint32_t>(value.dead_norns);
    score.living_norns = static_cast<std::uint32_t>(value.living_norns);
    score.population_time_accumulator = static_cast<std::uint32_t>(
        value.population_time_accumulator);
}

std::uint32_t C1WindowsDocument::ArchiveHost::world_tick_count() const {
    return document_.world_tick_count_;
}

void C1WindowsDocument::ArchiveHost::write_world_tick_count(std::uint32_t count) {
    stream_.write_uint32(count);
}

std::uint32_t C1WindowsDocument::ArchiveHost::read_world_tick_count() {
    return stream_.read_uint32();
}

void C1WindowsDocument::ArchiveHost::set_world_tick_count(std::uint32_t count) {
    document_.set_world_tick_count(count);
}

std::uint32_t C1WindowsDocument::ArchiveHost::read_document_state_word_count() {
    return stream_.read_uint32();
}

void C1WindowsDocument::ArchiveHost::write_document_state_word_count(std::uint32_t count) {
    stream_.write_uint32(count);
}

std::uint32_t C1WindowsDocument::ArchiveHost::read_document_state_word() {
    return stream_.read_uint32();
}

void C1WindowsDocument::ArchiveHost::write_document_state_word(std::uint32_t word) {
    stream_.write_uint32(word);
}

void C1WindowsDocument::ArchiveHost::leave_follow_navigation_after_load() {
    document_.leave_follow_navigation_after_load();
}

void C1WindowsDocument::ArchiveHost::request_viewport_origin(std::int32_t x, std::int32_t y) {
    document_.place_renderer_origin(x, y);
}

void C1WindowsDocument::ArchiveHost::load_default_first_favourite_place_name(
    creatures1::application::FavouritePlace& place) {
    // SFCDoc::Serialize @ 004311a0 pushes string id 0xef31 exactly once in the
    // whole image, at 004318ad, right after the favourite-place loop.  That
    // string is "The Incubator", the fixed name of the first place.
    CStringA value;
    value.LoadStringA(0xef31);
    place.name = value.GetString();
}


void C1WindowsDocument::ArchiveHost::dispatch_loaded_non_scenery_bounds_update(std::size_t index) {
    require_runtime();
    if (index >= document_.world_runtime_->object_count()) {
        throw std::out_of_range("C1 loaded object bounds index");
    }
    // SFCDoc::Serialize @004311a0 calls vtable slot 14 on every loaded
    // object (00431a12): DispatchEvent7AfterBoundsUpdate @00425c00 updates
    // the movement bounds and then runs the object's event 7 (initialise)
    // script.  A creature runs it through its own dispatch, as the event 8
    // handler does (WindowsObjectEventRuntime::handle_event_8).
    creatures1::objects::Object* object = document_.world_runtime_->object_at(index);
    // The loaded object of a creature is its Skeleton, so the Creature is
    // found through the registry (a cast of the object never matches).
    if (auto* creature = document_.mutable_creature_for_object(*object)) {
        object->update_movement_bounds(document_);
        WindowsCreatureAttentionHost attention(document_);
        creature->dispatch_script_event(
            static_cast<std::uint32_t>(creatures1::objects::ObjectEventId::event_7),
            object, false, attention, attention);
        return;
    }
    WindowsObjectScriptDispatchHost scripts(document_);
    object->dispatch_event_7_after_bounds_update(document_, scripts);
}

void C1WindowsDocument::ArchiveHost::rebuild_missing_unbounded_renderable_entry(
    std::size_t index) {
    // The renderable object set is not serialized, so SFCDoc::Serialize @
    // 004311a0 rebuilds the entry for any object whose position is relative
    // rather than absolute -- BOTH unbounded modes, not just the first -- and
    // only when the set has no node for it yet.  It restores membership and
    // nothing else: the object keeps its loaded bounds mode, bounds reference,
    // render plane and position.
    require_runtime();
    if (index >= document_.world_runtime_->object_count()) {
        throw std::out_of_range("C1 loaded object renderable index");
    }
    creatures1::objects::Object* object =
        document_.world_runtime_->object_at(index);
    if (object == nullptr ||
        !object->uses_relative_world_position()) {
        return;
    }
    if (document_.world_runtime_->contains(*object)) {
        return;
    }
    document_.world_runtime_->insert(*object);
}


bool C1WindowsDocument::ArchiveHost::has_unbounded_stage_one_object() const {
    // SFCDoc::Serialize @ 004311a0 scans the non-scenery registry once the
    // state words are read and abandons the pointer-tool event when any object
    // is still in bounds mode UNBOUNDED_1.  Such an object is mid-placement and
    // is following the mouse; handing the pointer tool back its
    // viewport-relative position while one is outstanding would strand it.
    if (document_.world_runtime_ == nullptr) {
        return false;
    }
    const std::size_t count = document_.world_runtime_->object_count();
    for (std::size_t index = 0; index < count; ++index) {
        const creatures1::objects::Object* object =
            document_.world_runtime_->object_at(index);
        if (object != nullptr && object->uses_unbounded_world_position()) {
            return true;
        }
    }
    return false;
}


void C1WindowsDocument::ArchiveHost::queue_pointer_tool_event_four() {
    // The recovered load path queues EVENT_4 on the pointer tool once the
    // world has no unbounded stage-one object; PointerTool's event-4 handler
    // @ 00429620 is what makes the tool viewport-relative again.
    creatures1::objects::Object* pointer_tool = document_.pointer_tool();
    if (pointer_tool == nullptr) {
        return;
    }
    document_.event_scheduler_.queue_object_event(
        pointer_tool, pointer_tool, creatures1::objects::ObjectEventId::event_4,
        0, 0, 0, static_cast<std::int32_t>(document_.world_tick_count()));
}


void C1WindowsDocument::ArchiveHost::rebuild_creature_selection_menu() {
    document_.rebuild_creature_selection_menu();
}

creatures1::creatures::Creature*
C1WindowsDocument::ArchiveHost::creature_for_archive_object(void* object) const {
    return object == nullptr
               ? nullptr
               : document_.mutable_creature_for_object(
                     *static_cast<creatures1::objects::Object*>(object));
}

const void* C1WindowsDocument::ArchiveHost::archive_object_for_creature(
    const creatures1::creatures::Creature* creature) const {
    return creature == nullptr ? nullptr : &creature->skeleton();
}

void C1WindowsDocument::ArchiveHost::require_runtime() const {
    if (document_.world_runtime_ == nullptr) {
        throw std::logic_error("C1 document archive has no WorldRuntime");
    }
}

creatures1::platform::MfcObjectArchive* C1WindowsDocument::ArchiveHost::object_archive() {
    object_archive_ = std::make_unique<creatures1::platform::MfcObjectArchive>(
        stream_,
        [this](std::string_view name) {
            return objects_->read_object_reference(name);
        },
        [this](const void* object, std::string_view name) {
            objects_->write_object_reference(object, name);
        });
    return object_archive_.get();
}

namespace {

// CGenome::Serialize @ 004185c0 speaks the same byte/word protocol as every
// other record, so the genome's own serializer runs over the object archive.
class GenomeObjectArchive final : public creatures1::creatures::GenomeArchive {
public:
    explicit GenomeObjectArchive(creatures1::platform::MfcObjectArchive& archive)
        : archive_(archive) {}

    bool is_loading() const override { return archive_.is_loading(); }
    creatures1::creatures::GenomePayloadByteCount read_u32() override {
        return archive_.read_uint32();
    }
    std::uint8_t read_u8() override { return archive_.read_byte(); }
    void write_u32(std::uint32_t value) override {
        archive_.write_uint32(value);
    }
    void write_u8(std::uint8_t value) override { archive_.write_byte(value); }
    std::vector<std::uint8_t> read_bytes(
        creatures1::creatures::GenomePayloadByteCount count) override {
        std::vector<std::uint8_t> bytes(count);
        if (count != 0) {
            archive_.read_bytes(bytes.data(), count);
        }
        return bytes;
    }
    void write_bytes(const std::vector<std::uint8_t>& bytes) override {
        if (!bytes.empty()) {
            archive_.write_bytes(bytes.data(), bytes.size());
        }
    }

private:
    creatures1::platform::MfcObjectArchive& archive_;
};

} // namespace

void* C1WindowsDocument::ArchiveHost::create_object(std::string_view name, std::uint16_t schema) {
    if (schema != 1) {
        throw std::logic_error("unsupported C1 MFC runtime-class schema");
    }
    require_runtime();
    if (name == "CGallery") {
        auto gallery = std::make_unique<creatures1::display::Gallery>();
        return document_.world_runtime_->add_gallery(std::move(gallery));
    }
    if (name == "Creature") {
        // Creature is not an Object in this port -- it owns a Skeleton, and
        // the Skeleton is what the non-scenery registry holds.  The archive
        // therefore identifies a Creature record by its Skeleton, so a
        // back-reference from any Object slot resolves to a real Object.
        // A new creature's Skeleton gets the document as its lifetime host
        // from Skeleton::load_genome; a loaded one only reaches that when its
        // body sprites are rebuilt.  Without the host ~Skeleton skipped the
        // limbs, the body gallery and the continuous sound.
        auto creature = std::make_unique<creatures1::creatures::Creature>();
        creature->prepare_for_load(document_);
        creature->skeleton().set_lifetime_host(&document_);
        return &document_.world_runtime_->adopt_creature(std::move(creature))
                    .skeleton();
    }
    if (name == "CGenome") {
        // Only an .exp stream carries CGenome records (Creature::Deserialize
        // @ 0040dda0 reads them with ReadObject).  The reader takes ownership.
        return new creatures1::creatures::Genome();
    }
    if (name == "CEgg") {
        // Only an .egg file carries one (not native).  The reader takes
        // ownership.
        return new creatures1::creatures::Egg();
    }
    if (name == "CBrain") {
        auto* brain = new (std::nothrow) creatures1::brain::Brain();
        if (brain == nullptr) {
            throw std::bad_alloc();
        }
        return brain;
    }
    if (name == "CBiochemistry") {
        auto* biochemistry =
            new (std::nothrow) creatures1::biochemistry::Biochemistry();
        if (biochemistry == nullptr) {
            throw std::bad_alloc();
        }
        return biochemistry;
    }
    if (name == "CInstinct") {
        auto instinct = std::make_unique<creatures1::brain::Instinct>();
        auto* raw = instinct.get();
        archive_instincts_.push_back(std::move(instinct));
        return raw;
    }
    if (name == "MapData") {
        // The world runtime already owns the single MapData instance; the
        // archive only needs its identity.
        return &document_.world_runtime_->map_data();
    }
    if (name == "PointerTool") {
        // The document owns exactly one pointer tool for the world's life, so
        // the archive record restores that instance rather than adding a
        // second one to the registry.
        if (document_.pointer_tool_ == nullptr) {
            auto tool = std::make_unique<creatures1::ui::PointerTool>();
            tool->set_gallery_owner(&document_);
            document_.pointer_tool_ = tool.get();
            document_.world_runtime_->adopt_non_scenery_object(
                std::move(tool));
        }
        return document_.pointer_tool_;
    }
    if (name == "Bubble") {
        auto bubble = std::unique_ptr<creatures1::objects::Bubble>(
            new (std::nothrow) creatures1::objects::Bubble());
        auto* raw = bubble.get();
        if (raw != nullptr) {
            raw->set_gallery_owner(&document_);
            document_.world_runtime_->adopt_non_scenery_object(
                std::move(bubble));
        }
        return raw;
    }
    if (name == "COwner") {
        // COwner::CreateObject @ 0042d890 is reached only through MFC dynamic
        // creation from the archive stream, so the object is constructed here
        // rather than by an explicit call anywhere in startup.
        auto owner = std::make_unique<creatures1::creatures::Owner>();
        auto* raw = owner.get();
        archive_owners_.push_back(std::move(owner));
        return raw;
    }
    if (name == "Entity") {
        return new (std::nothrow) creatures1::objects::Entity(
            document_.world_runtime_.get());
    }
    if (name == "Body") {
        // Skeleton::serialize adopts the Body it reads back, so the factory
        // only has to allocate one against the entity registry.
        return new (std::nothrow) creatures1::creatures::Body(
            document_.world_runtime_.get());
    }
    if (name == "Limb") {
        return new (std::nothrow) creatures1::creatures::LimbPart(
            document_.world_runtime_.get());
    }
    if (name == "Macro") {
        // SFCDoc::Serialize streams the running-macro list through
        // CArchive::ReadObject, so each Macro arrives as a dynamic object
        // record and is registered here rather than by the list loop.
        auto* macro = new (std::nothrow) creatures1::scripting::Macro();
        if (macro == nullptr) {
            throw std::bad_alloc();
        }
        creatures1::scripting::g_running_macros.push_back(macro);
        return macro;
    }

    std::unique_ptr<creatures1::objects::Object> object;
    if (name == "Scenery") {
        auto scenery = std::make_unique<creatures1::objects::Scenery>();
        scenery->set_gallery_owner(&document_);
        return &document_.world_runtime_->adopt_scenery_object(
            std::move(scenery));
    } else if (name == "CallButton") {
        // A CallButton is a SimpleObject: it needs the owner that stops its
        // sound and releases its gallery, as a new one gets from its
        // construction host.
        auto button = std::make_unique<creatures1::objects::CallButton>();
        button->set_gallery_owner(&document_);
        object = std::move(button);
    } else if (name == "Lift" || name == "Vehicle" || name == "Blackboard" ||
               name == "CompoundObject") {
        std::unique_ptr<creatures1::objects::CompoundObject> compound;
        if (name == "Lift") {
            compound = std::make_unique<creatures1::objects::Lift>();
        } else if (name == "Vehicle") {
            compound = std::make_unique<creatures1::objects::Vehicle>();
        } else if (name == "Blackboard") {
            compound = std::make_unique<creatures1::brain::Blackboard>();
        } else {
            compound = std::make_unique<creatures1::objects::CompoundObject>();
        }
        // As for a new object (WindowsNewObjectHost::create_compound_object):
        // without the host, ~CompoundObject skips releasing its gallery and
        // stopping its sound, so a loaded object deleted later kept its
        // gallery reference.
        compound->set_lifetime_host(&document_);
        object = std::move(compound);
    } else if (name == "SimpleObject") {
        auto simple = std::make_unique<creatures1::objects::SimpleObject>();
        simple->set_gallery_owner(&document_);
        object = std::move(simple);
    } else if (name == "Object") {
        object = std::make_unique<creatures1::objects::Object>();
    } else {
        throw std::logic_error("unsupported C1 MFC runtime class: " +
                               std::string(name));
    }
    return &document_.world_runtime_->adopt_non_scenery_object(
        std::move(object));
}

std::uint16_t C1WindowsDocument::ArchiveHost::class_schema(std::string_view name) {
    if (name == "Object" || name == "SimpleObject" ||
        name == "CompoundObject" || name == "Vehicle" ||
        name == "Lift" || name == "CallButton" || name == "Scenery" ||
        name == "Entity" || name == "CGallery" || name == "Creature" ||
        name == "CBrain" || name == "CBiochemistry" || name == "CGenome" ||
        name == "CEgg" ||
        name == "CInstinct" || name == "Blackboard" || name == "COwner" ||
        name == "MapData" || name == "PointerTool" ||
        name == "Bubble" || name == "Macro" || name == "Body" ||
        name == "Limb") {
        return 1;
    }
    throw std::logic_error("unknown C1 MFC runtime class: " +
                           std::string(name));
}

bool C1WindowsDocument::ArchiveHost::compatible_class(std::string_view actual, std::string_view requested) {
    if (requested == actual) {
        return true;
    }
    if (requested == "Object") {
        // Every concrete class the archive can store in a world object slot.
        // PointerTool and Bubble are SimpleObject subclasses and Skeleton is
        // a direct Object subclass; omitting them rejected a real World.sfc
        // at the first PointerTool record.
        return actual == "SimpleObject" || actual == "CompoundObject" ||
               actual == "Vehicle" || actual == "Lift" ||
               actual == "CallButton" || actual == "Scenery" ||
               actual == "Blackboard" || actual == "PointerTool" ||
               actual == "Bubble" || actual == "Skeleton" ||
               actual == "Creature";
    }
    if (requested == "SimpleObject") {
        // CallButton, PointerTool, and Bubble all carry the SimpleObject
        // base record.  MFC's IsKindOf accepts any of those leaf records when
        // a SimpleObject reference is read; rejecting CallButton here loses
        // the lift/button relationship during archive load.
        return actual == "CallButton" || actual == "PointerTool" ||
               actual == "Bubble";
    }
    if (requested == "CompoundObject") {
        // Vehicle and Lift extend CompoundObject, while Blackboard is the
        // other concrete compound leaf.  The requested class is a base-class
        // constraint, not an exact runtime-class selector.
        return actual == "Vehicle" || actual == "Lift" ||
               actual == "Blackboard";
    }
    if (requested == "Vehicle") {
        // Lift is the only concrete class below Vehicle.  Keep this explicit
        // because MFC reference validation is used for more than the current
        // call-button path.
        return actual == "Lift";
    }
    return false;
}

std::string C1WindowsDocument::ArchiveHost::runtime_class(const void* object, std::string_view requested) const {
    if (object == nullptr) {
        return {};
    }
    if (requested == "CGallery") {
        return "CGallery";
    }
    if (requested == "CGenome") {
        return "CGenome";
    }
    if (requested == "CEgg") {
        return "CEgg";
    }
    if (requested == "Creature") {
        return "Creature";
    }
    if (requested == "CBrain") {
        return "CBrain";
    }
    if (requested == "CBiochemistry") {
        return "CBiochemistry";
    }
    if (requested == "CInstinct") {
        return "CInstinct";
    }
    if (requested == "COwner") {
        return "COwner";
    }
    if (requested == "MapData") {
        return "MapData";
    }
    if (requested == "Entity") {
        return "Entity";
    }
    if (requested == "Macro") {
        return "Macro";
    }
    if (requested == "Body") {
        return "Body";
    }
    if (requested == "Limb") {
        return "Limb";
    }
    // "Object" and "SimpleObject" are both base-class requests: the record has
    // to be written under the reference's ACTUAL leaf class, which the dynamic
    // resolution below works out.  Creature::Serialize asks for the sleep
    // indicator by "SimpleObject", so leaving it out threw on every creature
    // write -- which meant every autosave threw, and update_world aborted
    // before its closing set_world_tick_count.  The world tick never advanced.
    // The same goes for a request by a leaf class name that is not written
    // yet: a Lift's pending calls ask for "CallButton", and the button comes
    // after the lift in the object list, so saving while a call was waiting
    // threw here and the world was not saved.  A CallButton's "Lift" has the
    // same shape.  Every Object-family name resolves the leaf the same way.
    const bool object_family =
        requested == "Object" || requested == "SimpleObject" ||
        requested == "CompoundObject" || requested == "Vehicle" ||
        requested == "Lift" || requested == "CallButton" ||
        requested == "Scenery" || requested == "Blackboard" ||
        requested == "PointerTool" || requested == "Bubble";
    if (!object_family) {
        throw std::logic_error("unsupported C1 MFC reference request: " +
                               std::string(requested));
    }
    const auto* value = static_cast<const creatures1::objects::Object*>(
        object);
    if (document_.creature_for_object(*value) != nullptr) {
        return "Creature";
    }
    if (dynamic_cast<const creatures1::objects::Scenery*>(value) != nullptr)
        return "Scenery";
    if (dynamic_cast<const creatures1::objects::CallButton*>(value) != nullptr)
        return "CallButton";
    if (dynamic_cast<const creatures1::objects::Lift*>(value) != nullptr)
        return "Lift";
    if (dynamic_cast<const creatures1::objects::Vehicle*>(value) != nullptr)
        return "Vehicle";
    // Every leaf class has to be named before the base it derives from, or the
    // record is written under the base name and the class is lost on reload:
    // Blackboard degraded to CompoundObject, and PointerTool and Bubble to
    // SimpleObject, so a saved world came back with no pointer tool, no
    // bubbles and a blackboard stripped of its own state.
    if (dynamic_cast<const creatures1::brain::Blackboard*>(value) != nullptr)
        return "Blackboard";
    if (dynamic_cast<const creatures1::objects::CompoundObject*>(value) != nullptr)
        return "CompoundObject";
    if (dynamic_cast<const creatures1::ui::PointerTool*>(value) != nullptr)
        return "PointerTool";
    if (dynamic_cast<const creatures1::objects::Bubble*>(value) != nullptr)
        return "Bubble";
    if (dynamic_cast<const creatures1::objects::SimpleObject*>(value) != nullptr)
        return "SimpleObject";
    return "Object";
}

void C1WindowsDocument::ArchiveHost::read_object(void* object, std::string_view name, creatures1::platform::MfcObjectArchive& archive) {
    if (name == "Creature") {
        creatures1::creatures::Creature* creature =
            creature_for_archive_object(object);
        if (creature == nullptr) {
            throw std::logic_error(
                "C1 archive Creature record has no owning Creature");
        }
        creatures1::platform::MfcCreatureArchive creature_archive(archive);
        creature->serialize(creature_archive);
        return;
    }
    if (name == "CGenome") {
        GenomeObjectArchive genome_archive(archive);
        static_cast<creatures1::creatures::Genome*>(object)->serialize(
            genome_archive);
        return;
    }
    if (name == "CEgg") {
        static_cast<creatures1::creatures::Egg*>(object)->serialize(archive);
        return;
    }
    if (name == "CBrain") {
        creatures1::platform::MfcBrainArchive brain_archive(archive);
        static_cast<creatures1::brain::Brain*>(object)->serialize(
            brain_archive);
        return;
    }
    if (name == "CBiochemistry") {
        auto* value =
            static_cast<creatures1::biochemistry::Biochemistry*>(object);
        creatures1::platform::MfcBiochemistryArchive biochemistry_archive(
            archive,
            [this](void* owner) { return creature_for_archive_object(owner); },
            [this](const creatures1::creatures::Creature* creature) {
                return archive_object_for_creature(creature);
            });
        creatures1::platform::MfcBiochemistryLocusHost locus_host(*value);
        value->serialize(biochemistry_archive, locus_host);
        return;
    }
    if (name == "CInstinct") {
        creatures1::platform::MfcInstinctArchive instinct_archive(archive);
        static_cast<creatures1::brain::Instinct*>(object)->serialize(
            instinct_archive);
        return;
    }
    if (name == "COwner") {
        // COwner::Serialize @ 0042da60 streams exactly six MFC strings.
        creatures1::platform::MfcStringArchive string_archive(archive);
        static_cast<creatures1::creatures::Owner*>(object)->serialize(
            string_archive);
        return;
    }
    if (name == "Macro") {
        creatures1::platform::MfcMacroArchive macro_archive(stream_, *objects_);
        static_cast<creatures1::scripting::Macro*>(object)->serialize(
            macro_archive);
        return;
    }
    if (name == "MapData") {
        static_cast<void>(object);
        serialize_map_data_payload();
        return;
    }
    if (name == "CGallery") {
        creatures1::platform::MfcMapDataArchive gallery_archive(
            stream_,
            [this]() { return static_cast<creatures1::display::Gallery*>(
                objects_->read_object_reference("CGallery")); },
            [this](creatures1::display::Gallery* gallery) {
                objects_->write_object_reference(gallery, "CGallery");
            });
        creatures1::display::serialize_gallery(
            *static_cast<creatures1::display::Gallery*>(object),
            gallery_archive);
        return;
    }
    if (name == "Body" || name == "Limb") {
        // Body and Limb are BodyParts, which are Entities: their records use
        // the same entity archive as a plain Entity record.
        creatures1::platform::MfcEntityArchive entity_archive(
            stream_,
            [this](std::string_view requested) {
                return objects_->read_object_reference(requested);
            },
            [this](const void* value, std::string_view requested) {
                objects_->write_object_reference(value, requested);
            });
        static_cast<creatures1::creatures::BodyPart*>(object)->serialize(
            entity_archive);
        return;
    }
    if (name == "Entity") {
        creatures1::platform::MfcEntityArchive entity_archive(
            stream_,
            [this](std::string_view requested) {
                return objects_->read_object_reference(requested);
            },
            [this](const void* value, std::string_view requested) {
                objects_->write_object_reference(value, requested);
            });
        static_cast<creatures1::objects::Entity*>(object)->serialize(
            entity_archive);
        return;
    }
    serialize_object_payload(object, name, archive);
}

void C1WindowsDocument::ArchiveHost::write_object(const void* object, std::string_view name, creatures1::platform::MfcObjectArchive& archive) {
    if (name == "Creature") {
        creatures1::creatures::Creature* creature =
            creature_for_archive_object(const_cast<void*>(object));
        if (creature == nullptr) {
            throw std::logic_error(
                "C1 archive Creature record has no owning Creature");
        }
        creatures1::platform::MfcCreatureArchive creature_archive(archive);
        creature->serialize(creature_archive);
        return;
    }
    if (name == "CGenome") {
        GenomeObjectArchive genome_archive(archive);
        const_cast<creatures1::creatures::Genome*>(
            static_cast<const creatures1::creatures::Genome*>(object))
            ->serialize(genome_archive);
        return;
    }
    if (name == "CEgg") {
        const_cast<creatures1::creatures::Egg*>(
            static_cast<const creatures1::creatures::Egg*>(object))
            ->serialize(archive);
        return;
    }
    if (name == "CBrain") {
        creatures1::platform::MfcBrainArchive brain_archive(archive);
        const_cast<creatures1::brain::Brain*>(
            static_cast<const creatures1::brain::Brain*>(object))
            ->serialize(brain_archive);
        return;
    }
    if (name == "CBiochemistry") {
        auto* value = const_cast<creatures1::biochemistry::Biochemistry*>(
            static_cast<const creatures1::biochemistry::Biochemistry*>(
                object));
        creatures1::platform::MfcBiochemistryArchive biochemistry_archive(
            archive,
            [this](void* owner) { return creature_for_archive_object(owner); },
            [this](const creatures1::creatures::Creature* creature) {
                return archive_object_for_creature(creature);
            });
        creatures1::platform::MfcBiochemistryLocusHost locus_host(*value);
        value->serialize(biochemistry_archive, locus_host);
        return;
    }
    if (name == "CInstinct") {
        creatures1::platform::MfcInstinctArchive instinct_archive(archive);
        const_cast<creatures1::brain::Instinct*>(
            static_cast<const creatures1::brain::Instinct*>(object))
            ->serialize(instinct_archive);
        return;
    }
    if (name == "COwner") {
        creatures1::platform::MfcStringArchive string_archive(archive);
        const_cast<creatures1::creatures::Owner*>(
            static_cast<const creatures1::creatures::Owner*>(object))
            ->serialize(string_archive);
        return;
    }
    if (name == "Macro") {
        creatures1::platform::MfcMacroArchive macro_archive(stream_, *objects_);
        const_cast<creatures1::scripting::Macro*>(
            static_cast<const creatures1::scripting::Macro*>(object))
            ->serialize(macro_archive);
        return;
    }
    if (name == "MapData") {
        static_cast<void>(object);
        serialize_map_data_payload();
        return;
    }
    if (name == "CGallery") {
        creatures1::platform::MfcMapDataArchive gallery_archive(
            stream_,
            [this]() { return static_cast<creatures1::display::Gallery*>(
                objects_->read_object_reference("CGallery")); },
            [this](creatures1::display::Gallery* gallery) {
                objects_->write_object_reference(gallery, "CGallery");
        });
        creatures1::display::serialize_gallery(
            *const_cast<creatures1::display::Gallery*>(
                static_cast<const creatures1::display::Gallery*>(object)),
            gallery_archive);
        return;
    }
    if (name == "Entity" || name == "Body" || name == "Limb") {
        // Entity/BodyPart use one serialize() for both directions, so writing
        // needs a non-const object exactly like every other class here; the
        // archive hands writers a const void* and each branch casts it back.
        // Throwing instead meant no world containing an Entity -- that is,
        // any world -- could ever be saved.
        creatures1::platform::MfcEntityArchive entity_archive(
            stream_,
            [this](std::string_view requested) {
                return objects_->read_object_reference(requested);
            },
            [this](const void* value, std::string_view requested) {
                objects_->write_object_reference(value, requested);
            });
        if (name == "Entity") {
            const_cast<creatures1::objects::Entity*>(
                static_cast<const creatures1::objects::Entity*>(object))
                ->serialize(entity_archive);
        } else {
            const_cast<creatures1::creatures::BodyPart*>(
                static_cast<const creatures1::creatures::BodyPart*>(object))
                ->serialize(entity_archive);
        }
        return;
    }
    serialize_object_payload(const_cast<void*>(object), name, archive);
}

void C1WindowsDocument::ArchiveHost::serialize_object_payload( void* object, std::string_view name, creatures1::platform::MfcObjectArchive& archive) {
    auto* value = static_cast<creatures1::objects::Object*>(object);
    if (name == "Scenery") {
        static_cast<creatures1::objects::Scenery*>(value)->serialize(archive);
    } else if (name == "CallButton") {
        static_cast<creatures1::objects::CallButton*>(value)->serialize(archive);
    } else if (name == "Lift") {
        static_cast<creatures1::objects::Lift*>(value)->serialize(archive);
    } else if (name == "Vehicle") {
        static_cast<creatures1::objects::Vehicle*>(value)->serialize(archive);
    } else if (name == "Blackboard") {
        static_cast<creatures1::brain::Blackboard*>(value)->serialize(archive);
    } else if (name == "CompoundObject") {
        static_cast<creatures1::objects::CompoundObject*>(value)->serialize(archive);
    } else if (name == "SimpleObject") {
        static_cast<creatures1::objects::SimpleObject*>(value)->serialize(archive);
    } else if (name == "PointerTool") {
        // PointerTool's record carries its text buffer, so its archive host
        // also owns the text-input activation the recovered load performs.
        class PointerToolArchive final
            : public creatures1::ui::PointerToolArchiveHost {
        public:
            explicit PointerToolArchive(C1WindowsDocument& document)
                : document_(document) {}

            creatures1::objects::ObjectRenderableSetHost& renderables()
                override {
                return document_.renderables();
            }
            int mouse_world_x() const override {
                return document_.mouse_world_x();
            }
            int mouse_world_y() const override {
                return document_.mouse_world_y();
            }
            void redraw_after_simple_object_move(
                creatures1::objects::SimpleObject& object,
                const creatures1::world::WorldRect& old_bounds,
                const creatures1::world::WorldRect& new_bounds) override {
                document_.redraw_after_simple_object_move(object, old_bounds,
                                                          new_bounds);
            }
            void activate_pointer_tool_text_input(
                creatures1::ui::PointerTool& tool,
                std::uint32_t maximum_length,
                std::uint32_t allowed_characters) override {
                static_cast<void>(tool);
                static_cast<void>(maximum_length);
                static_cast<void>(allowed_characters);
                // The saved world can restore a pointer tool mid-text-entry.
                // The port's text input is driven from the view's key ring,
                // which is not live during load, so nothing is armed here.
            }

        private:
            C1WindowsDocument& document_;
        };

        PointerToolArchive runtime(document_);
        static_cast<creatures1::ui::PointerTool*>(value)->serialize(archive,
                                                                    runtime);
    } else if (name == "Bubble") {
        static_cast<creatures1::objects::Bubble*>(value)->serialize(archive);
    } else if (name == "Object") {
        value->serialize(archive);
    } else {
        throw std::logic_error("unsupported C1 object payload: " +
                               std::string(name));
    }
}

namespace {

// Not native: the field dump of the load equivalence test
// (tests/equivalence/run_world.sh --lc-dump).  After the load, every field
// in creatures/load_dump_fields.inc, read from LibreCreatures' own state,
// through the formatters the original's side uses (load_dump.hpp), so a
// field that the load puts in the wrong place shows up even when the save
// puts it back (a round trip cannot see that).
namespace dump = creatures1::load_dump;

void write_field_dump(const char* path,
                      const creatures1::world::WorldRuntime* runtime) {
    std::FILE* file = std::fopen(path, "w");
    if (file == nullptr) {
        return;
    }
    using dump::U8; using dump::Bool; using dump::U32; using dump::I32; using dump::Ptr;
    using dump::Rect; using dump::Text; using dump::Bytes; using dump::CursorFrom; using dump::CStr;
    using P = creatures1::creatures::CreatureFieldDump;
    const std::size_t count = runtime == nullptr ? 0 : runtime->creature_count();
    std::fprintf(file, "creatures %u\n", static_cast<unsigned>(count));
    for (std::size_t index = 0; index < count; ++index) {
        auto* creature = dynamic_cast<creatures1::creatures::Creature*>(
            runtime->creature_at(index));
        if (creature == nullptr) {
            std::fprintf(file, "creature %u missing\n", static_cast<unsigned>(index));
            continue;
        }
        auto& c = *creature;
        auto& s = c.skeleton();
#define LOAD_DUMP_FIELD(name, offset, kind, count_, stride, proven_by, lc)          \
        for (std::size_t i = 0; i < (count_); ++i) {                                \
            dump::write_line(file, index, #name, (count_), i, lc_text(kind, lc));   \
        }
#include "../creatures/load_dump_fields.inc"
#undef LOAD_DUMP_FIELD
        // The brain (load_dump_brain.inc), lobes and neurons in order.
        creatures1::brain::Brain* brain = c.brain();
        if (brain == nullptr) {
            std::fprintf(file, "creature %u brain null\n", static_cast<unsigned>(index));
            continue;
        }
        using B = creatures1::brain::LobeFieldDump;
        std::fprintf(file, "creature %u lobes %u\n", static_cast<unsigned>(index),
                     static_cast<unsigned>(brain->lobe_count()));
        for (std::uint32_t lobe_index = 0; lobe_index < brain->lobe_count(); ++lobe_index) {
            auto& l = brain->lobe(lobe_index);
#define LOAD_DUMP_LOBE_FIELD(name, offset, kind, count_, stride, proven_by, lc)            \
            for (std::size_t i = 0; i < (count_); ++i) {                                 \
                dump::write_brain_line(file, index, lobe_index, -1, #name, (count_), i,   \
                                       lc_text(kind, lc));                                \
            }
#define LOAD_DUMP_NEURON_FIELD(name, offset, kind, count_, stride, proven_by, lc)
#include "../creatures/load_dump_brain.inc"
#undef LOAD_DUMP_LOBE_FIELD
#undef LOAD_DUMP_NEURON_FIELD
            for (std::uint32_t n = 0; n < l.neuron_count_value(); ++n) {
                const auto& nr = l.neuron(n);
#define LOAD_DUMP_LOBE_FIELD(name, offset, kind, count_, stride, proven_by, lc)
#define LOAD_DUMP_NEURON_FIELD(name, offset, kind, count_, stride, proven_by, lc)          \
                for (std::size_t i = 0; i < (count_); ++i) {                             \
                    dump::write_brain_line(file, index, lobe_index, static_cast<long>(n), \
                                           #name, (count_), i, lc_text(kind, lc));        \
                }
#include "../creatures/load_dump_brain.inc"
#undef LOAD_DUMP_LOBE_FIELD
#undef LOAD_DUMP_NEURON_FIELD
            }
        }
    }
    // The objects of the object registry, in its order, as the original's
    // dump walks its registry (load_dump_objects.inc).
    using O = creatures1::objects::ObjectFieldDump;
    const std::size_t object_count = runtime == nullptr ? 0 : runtime->object_count();
    std::fprintf(file, "objects %u\n", static_cast<unsigned>(object_count));
    for (std::size_t n = 0; n < object_count; ++n) {
        creatures1::objects::Object* object = runtime->object_at(n);
        if (object == nullptr) {
            std::fprintf(file, "object %u missing\n", static_cast<unsigned>(n));
            continue;
        }
#define LOAD_DUMP_OBJECT_FIELD(cls, name, offset, kind, count_, stride, proven_by, lc)       \
        if (auto* typed = dynamic_cast<creatures1::objects::cls*>(object)) {                  \
            auto& x = *typed;                                                                 \
            for (std::size_t i = 0; i < (count_); ++i) {                                      \
                dump::write_object_line(file, n, #name, (count_), i, lc_text(kind, lc));      \
            }                                                                                 \
        }
#include "../creatures/load_dump_objects.inc"
#undef LOAD_DUMP_OBJECT_FIELD
    }
    std::fclose(file);
}

} // namespace

// Options of the world test hook for long unattended runs, each from the
// environment and off when unset:
//   C1_HEADLESS_REPAIR=1       run repair_world_data after the load, as an
//                              ordinary open does
//   C1_HEADLESS_SWEEP=<ticks>  every <ticks> ticks do what a save does before
//                              it writes (free the objects `kill` parked);
//                              the wall-clock autosave is then off
//   C1_HEADLESS_SNAP=<prefix>  write <prefix><tick>.sfc after each sweep
//   C1_HEADLESS_EVENTS=<file>  births, life stage changes, deaths,
//                              pregnancies and removals with their tick, and
//                              the output of the script lines
//   C1_HEADLESS_SUM=<period>   with EVENTS: every <period> ticks a SUM line
//                              per creature (age, hash of its chemicals,
//                              down foot position)
//                              and an OBJ line (count and order-independent
//                              hash of the objects that are not creatures)
//   C1_HEADLESS_OBJDUMP=<from>:<to>  with SUM: an OBJD line with the hashed
//                              fields of each object on those ticks
//   C1_HEADLESS_POSELOG=<1|2>  with EVENTS: a POSE line per creature when
//                              its target pose, animation sequence,
//                              selected action or involuntary action
//                              changes (1) or every tick (2): the current
//                              and target poses, the sequence and its
//                              cursor, the facing, the down foot and its
//                              position, whether the creature is aboard a
//                              vehicle, the west and east edges of its
//                              outline, life stage, sleep, eyes, face, the
//                              drives, the gait inputs and the motion link
//   C1_HEADLESS_OBJ_BUBBLES=1  keep speech bubble bounds in the object hash
//                              (a bubble is placed from the viewport)
//   C1_HEADLESS_SCRIPT=<file>  "<tick>[+<period>] <caos>" lines, run before
//                              that tick as the CAOS console runs a line, a
//                              Duplicate Script question answered Yes; in
//                              place of CAOS: "hand <x> <y>" moves the hand,
//                              "type <text>" queues typed characters ("\n" =
//                              Enter), "export <path>" / "import <path>" run
//                              those menu commands with the file dialog
//                              answered by the path
//   C1_HEADLESS_HAND="<x> <y>" the hand's world position from the start; while
//                              the hand is set, the viewport the game logic
//                              sees is 640 x 480 with the hand at its top
//                              left corner
//   C1_HEADLESS_PIN=1          (brain/neuron.cpp) fixed neuron addresses for
//                              native's address-based migration test; the
//                              idle measure of the infection rate reads 0
//   C1_HEADLESS_SEED=<n>       (windows_application_host.cpp) the random
//                              seed in place of 1
//   C1_HEADLESS_RND=1          with EVENTS: a RND line per tick (how many
//                              rand() calls the tick took, the last value)
//   C1_HEADLESS_RANDLOG=<from>:<to>  with EVENTS: a RAND line per rand() call
//                              in those ticks (the caller's return address
//                              relative to the image base, the value)
//   C1_HEADLESS_SCRLOG=<from>:<to>  with EVENTS: after each of those ticks a
//                              SCR line per running script (owner class or
//                              creature moniker, cursor offset, wait ticks,
//                              hash and start of the script text, the text
//                              around the cursor)
// A page fault writes its address and the return addresses on the stack to
// <out>.crash.txt and ends the process with code 99.
namespace headless {

std::string g_crash_path;
long g_tick = 0;
std::FILE* g_events = nullptr;

int(__cdecl* g_real_rand)() = nullptr;
long g_rand_calls = 0;
int g_rand_last = 0;
long g_rand_from = 0;
long g_rand_to = -1;

int __cdecl counted_rand() {
    const int value = g_real_rand();
    ++g_rand_calls;
    g_rand_last = value;
    if (g_events != nullptr && g_tick >= g_rand_from && g_tick <= g_rand_to) {
        const auto base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleA(nullptr));
        const auto caller = reinterpret_cast<std::uintptr_t>(_ReturnAddress());
        std::fprintf(g_events, "%ld\tRAND\t%08x\t%d\n", g_tick,
                     static_cast<unsigned>(caller - base), value);
    }
    return value;
}

// Routes this module's rand() import through counted_rand.  Returns whether
// an import slot was found.
bool count_rand_calls() {
    const HMODULE runtime = ::GetModuleHandleA("ucrtbase.dll");
    void* real =
        runtime == nullptr ? nullptr : reinterpret_cast<void*>(::GetProcAddress(runtime, "rand"));
    if (real == nullptr) {
        return false;
    }
    auto* base = reinterpret_cast<std::uint8_t*>(::GetModuleHandleA(nullptr));
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    const IMAGE_DATA_DIRECTORY& imports =
        nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (imports.VirtualAddress == 0) {
        return false;
    }
    bool found = false;
    for (auto* descriptor =
             reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + imports.VirtualAddress);
         descriptor->Name != 0; ++descriptor) {
        for (auto** slot = reinterpret_cast<void**>(base + descriptor->FirstThunk);
             *slot != nullptr; ++slot) {
            if (*slot != real) {
                continue;
            }
            DWORD protection = 0;
            if (::VirtualProtect(slot, sizeof *slot, PAGE_READWRITE, &protection)) {
                *slot = reinterpret_cast<void*>(&counted_rand);
                ::VirtualProtect(slot, sizeof *slot, protection, &protection);
                g_real_rand = reinterpret_cast<int(__cdecl*)()>(real);
                found = true;
            }
        }
    }
    return found;
}

LONG WINAPI report_page_fault(EXCEPTION_POINTERS* info) {
    const EXCEPTION_RECORD* record = info->ExceptionRecord;
    if (record->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    // Only the game's own code: a system library may probe memory and
    // handle its own fault.
    const auto base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleA(nullptr));
    const auto code = reinterpret_cast<std::uintptr_t>(record->ExceptionAddress);
    if (code < base || code >= base + 0x1000000) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    std::FILE* file = std::fopen(g_crash_path.c_str(), "w");
    if (file != nullptr) {
        std::fprintf(file, "page fault at tick %ld code address %p data address %p module base %p\n",
                     g_tick, record->ExceptionAddress,
                     reinterpret_cast<void*>(record->ExceptionInformation[1]),
                     reinterpret_cast<void*>(base));
#if defined(_M_IX86)
        const auto* stack = reinterpret_cast<const std::uintptr_t*>(info->ContextRecord->Esp);
#else
        const auto* stack = reinterpret_cast<const std::uintptr_t*>(info->ContextRecord->Rsp);
#endif
        MEMORY_BASIC_INFORMATION region{};
        std::size_t readable = 0;
        if (::VirtualQuery(stack, &region, sizeof(region)) != 0) {
            readable = (reinterpret_cast<std::uintptr_t>(region.BaseAddress) + region.RegionSize -
                        reinterpret_cast<std::uintptr_t>(stack)) / sizeof(std::uintptr_t);
        }
        for (std::size_t i = 0; i < readable && i < 2000; ++i) {
            if (stack[i] >= base + 0x1000 && stack[i] < base + 0x1000000) {
                std::fprintf(file, "  [sp+%04x] %p\n",
                             static_cast<unsigned>(i * sizeof(std::uintptr_t)),
                             reinterpret_cast<void*>(stack[i]));
            }
        }
        std::fclose(file);
    }
    ::ExitProcess(99);
}

struct ScriptLine {
    long tick = 0;
    long period = 0;
    std::string caos;
};

std::vector<ScriptLine> load_script(const char* path) {
    std::vector<ScriptLine> lines;
    std::FILE* file = std::fopen(path, "r");
    if (file == nullptr) {
        throw std::runtime_error(std::string("cannot read ") + path);
    }
    char text[8192];
    while (std::fgets(text, sizeof(text), file) != nullptr) {
        std::string line(text);
        while (!line.empty() && (line.back() == '\n' || line.back() == '\r' || line.back() == ' ')) {
            line.pop_back();
        }
        if (line.empty() || line[0] == '#') {
            continue;
        }
        char* end = nullptr;
        ScriptLine entry;
        entry.tick = std::strtol(line.c_str(), &end, 10);
        if (*end == '+') {
            entry.period = std::strtol(end + 1, &end, 10);
        }
        while (*end == ' ' || *end == '\t') {
            ++end;
        }
        entry.caos = end;
        lines.push_back(entry);
    }
    std::fclose(file);
    return lines;
}

std::string one_line(std::string text) {
    for (char& c : text) {
        if (c == '\n' || c == '\r' || c == '\t') {
            c = ' ';
        }
    }
    return text;
}

// As C1CaosConsoleHost runs a typed line: now, with its output returned.
std::string run_caos(C1WindowsDocument& document, const std::string& command) {
    WindowsMacroHost host(document);
    creatures1::scripting::MacroHolder holder(
        creatures1::scripting::MacroExecutionMode::execute_to_output, host);
    creatures1::scripting::Macro* macro = holder.macro();
    if (macro == nullptr) {
        return "<no macro>";
    }
    macro->load_script_text(command);
    macro->object_context.script_owner = nullptr;
    if (creatures1::creatures::Creature* creature = document.selected_creature()) {
        try {
            macro->object_context.script_owner = &document.object_for_creature(*creature);
        } catch (const std::out_of_range&) {
        }
    }
    std::vector<char> output(0x10000, '\0');
    if (!holder.reset_result_and_invoke_result_entry(output.data(), output.size())) {
        return "<failed>";
    }
    output.back() = '\0';
    // The callback result is the reply length; its last byte is the NUL that
    // replaced the final separator.  A binary reply (dde: lobe, gene, cell)
    // can hold NUL bytes before that, so it is reported in hex.
    std::size_t length = holder.callback_result();
    if (length > output.size() - 1) {
        length = output.size() - 1;
    }
    if (length > 0 && output[length - 1] == '\0') {
        --length;
    }
    bool text = true;
    for (std::size_t i = 0; i < length; ++i) {
        const unsigned char c = static_cast<unsigned char>(output[i]);
        if ((c < 0x20 || c >= 0x7f) && c != '\n' && c != '\r' && c != '\t') {
            text = false;
            break;
        }
    }
    if (text) {
        return std::string(output.data(), length);
    }
    std::string hex_text("hex:");
    char hex[4];
    for (std::size_t i = 0; i < length; ++i) {
        std::snprintf(hex, sizeof hex, " %02x", static_cast<unsigned char>(output[i]));
        hex_text += hex;
    }
    return hex_text;
}

struct SeenCreature {
    std::string moniker;
    unsigned stage = 0;
    unsigned death = 0;
    bool pregnant = false;
    bool live = false;
};
std::map<const creatures1::creatures::Creature*, SeenCreature> g_seen;

void scan_creatures(const C1WindowsDocument& document, long tick, bool first) {
    for (auto& entry : g_seen) {
        entry.second.live = false;
    }
    for (std::size_t index = 0; index < document.creature_count(); ++index) {
        const auto* creature = dynamic_cast<const creatures1::creatures::Creature*>(
            document.creature_at(index));
        if (creature == nullptr) {
            continue;
        }
        const std::uint32_t id = creature->skeleton().genome_source_filename;
        char moniker[5] = {};
        std::memcpy(moniker, &id, 4);
        for (char& c : moniker) {
            if (c != 0 && (c < 32 || c > 126)) {
                c = '?';
            }
        }
        const unsigned stage = static_cast<unsigned>(creature->genome_life_stage());
        const unsigned death = creature->death_state();
        const bool pregnant = creature->has_child_genome_source();
        const unsigned age = creature->age_in_ticks();
        const unsigned genus = (creature->skeleton().classifier_base() >> 16) & 255;
        // C1_HEADLESS_SUM=<period>: age and an FNV-1a hash of the 256
        // chemical concentrations of each creature every <period> ticks.
        static const long sum_period =
            std::getenv("C1_HEADLESS_SUM") ? std::atol(std::getenv("C1_HEADLESS_SUM")) : 0;
        if (sum_period > 0 && tick % sum_period == 0) {
            std::uint32_t hash = 2166136261U;
            for (std::uint32_t chemical = 0; chemical < 256; ++chemical) {
                hash = (hash ^ (creature->chemical_concentration(chemical) & 255U)) * 16777619U;
            }
            std::fprintf(g_events, "%ld\tSUM\t%s\tage=%u\tchems=%08x\tfoot=%d,%d\n", tick, moniker,
                         age, hash, creature->skeleton().down_foot_x,
                         creature->skeleton().down_foot_y);
        }
        // C1_HEADLESS_POSELOG=1: a POSE line whenever the creature's target
        // pose, animation sequence, selected action or involuntary action
        // changes; 2: a POSE line every tick.
        static const int pose_log =
            std::getenv("C1_HEADLESS_POSELOG") ? std::atoi(std::getenv("C1_HEADLESS_POSELOG")) : 0;
        if (pose_log > 0) {
            static std::map<std::string, std::string> last_pose_key;
            const creatures1::creatures::Skeleton& skeleton = creature->skeleton();
            const auto printable = [](const char* text, std::size_t size) {
                std::string out(text, strnlen(text, size));
                for (char& c : out) {
                    if (c < 32 || c > 126) {
                        c = '#';
                    }
                }
                return out;
            };
            const std::string current = printable(skeleton.current_pose.characters.data(),
                                                  skeleton.current_pose.characters.size());
            const std::string target = printable(skeleton.target_pose.characters.data(),
                                                 skeleton.target_pose.characters.size());
            const std::string sequence = printable(skeleton.animation_sequence.data(),
                                                   skeleton.animation_sequence.size());
            const unsigned action = creature->selected_action_id() & 255U;
            const unsigned involuntary =
                creatures1::creatures::CreatureFieldDump::active_involuntary(*creature);
            const std::string key = target + "|" + sequence + "|" + std::to_string(action) + "|" +
                                    std::to_string(involuntary);
            std::string& last = last_pose_key[moniker];
            if (pose_log > 1 || last != key) {
                last = key;
                const creatures1::objects::Object* link = skeleton.motion_link;
                std::fprintf(g_events,
                             "%ld\tPOSE\t%s\tcur=%s\ttgt=%s\tseq=%s\tcursor=%d\taction=%u\tinvol=%u\tit=%u"
                             "\tface=%u\tfoot=%u,%d,%d\tride=%u\tbox=%d,%d\tstage=%u\tasleep=%u\teyes=%u"
                             "\texpr=%u\tdrives=",
                             tick, moniker, current.c_str(), target.c_str(), sequence.c_str(),
                             static_cast<int>(skeleton.animation_cursor), action, involuntary,
                             link != nullptr ? 1U : 0U, static_cast<unsigned>(skeleton.facing_direction),
                             static_cast<unsigned>(skeleton.down_foot), skeleton.down_foot_x,
                             skeleton.down_foot_y,
                             skeleton.bounds_mode() == creatures1::objects::Object::BoundsMode::vehicle_local
                                 ? 1U
                                 : 0U,
                             skeleton.sprite_bounds.min_x, skeleton.sprite_bounds.max_x, stage,
                             skeleton.sleep_indicator_active ? 1U : 0U,
                             skeleton.eyes_open ? 1U : 0U,
                             static_cast<unsigned>(skeleton.drive_threshold_state));
                const auto& control = creature->control_state();
                for (std::size_t drive = 0; drive < control.goal_direction_drive_levels.size(); ++drive) {
                    std::fprintf(g_events, "%s%u", drive != 0 ? "," : "",
                                 static_cast<unsigned>(control.goal_direction_drive_levels[drive]));
                }
                std::fprintf(g_events, "\tgaits=");
                for (std::size_t gait = 0; gait < control.gait_locus_levels.size(); ++gait) {
                    std::fprintf(g_events, "%s%u", gait != 0 ? "," : "",
                                 static_cast<unsigned>(control.gait_locus_levels[gait]));
                }
                // The motion link: its classifier, the point the creature
                // aims at, whether the creature carries it, whether it is
                // the creature itself.
                if (link != nullptr) {
                    std::fprintf(g_events, "\titc=%06x\titxy=%d,%d\titmine=%u\titself=%u",
                                 link->classifier_base() >> 8, skeleton.motion_target_x,
                                 skeleton.motion_target_y,
                                 link->bounds_reference_object() == &skeleton ? 1U : 0U,
                                 link == &skeleton ? 1U : 0U);
                }
                std::fprintf(g_events, "\n");
            }
        }
        auto found = g_seen.find(creature);
        if (found == g_seen.end() || found->second.moniker != moniker) {
            std::fprintf(g_events, "%ld\t%s\t%s\tgenus=%u\tsex=%u\tstage=%u\tage=%u\n", tick,
                         first ? "HERE" : "BORN", moniker, genus,
                         static_cast<unsigned>(creature->genome_sex()), stage, age);
            SeenCreature seen;
            seen.moniker = moniker;
            seen.stage = stage;
            seen.death = death;
            seen.pregnant = pregnant;
            seen.live = true;
            g_seen[creature] = seen;
            continue;
        }
        SeenCreature& seen = found->second;
        seen.live = true;
        if (stage != seen.stage) {
            std::fprintf(g_events, "%ld\tSTAGE\t%s\t%u>%u\tage=%u\n", tick, moniker, seen.stage, stage, age);
        }
        if (death != seen.death) {
            std::fprintf(g_events, "%ld\tDEATH\t%s\t%u>%u\tage=%u\n", tick, moniker, seen.death, death, age);
        }
        if (pregnant != seen.pregnant) {
            std::fprintf(g_events, "%ld\t%s\t%s\tage=%u\n", tick, pregnant ? "PREGNANT" : "LAID", moniker, age);
        }
        seen.stage = stage;
        seen.death = death;
        seen.pregnant = pregnant;
    }
    for (auto it = g_seen.begin(); it != g_seen.end();) {
        if (!it->second.live) {
            std::fprintf(g_events, "%ld\tGONE\t%s\n", tick, it->second.moniker.c_str());
            it = g_seen.erase(it);
        } else {
            ++it;
        }
    }
}

} // namespace headless

bool C1WindowsDocument::round_trip_world_for_test(const CString& in_path,
                                                  const CString& out_path,
                                                  long ticks,
                                                  std::string& error) {
    // As open_framework_document and CDocument::OnOpenDocument do, without
    // the rest of the open (repair_world_data and the work after it).
    construct_semantic_document();
    const std::string in_text(CStringA(in_path).GetString());
    save_world_directory_.clear();
    save_image_directory_.clear();
    const std::size_t separator = in_text.find_last_of("/\\");
    if (separator != std::string::npos) {
        save_world_directory_ = in_text.substr(0, separator + 1);
        save_image_directory_ = save_world_directory_ + "Images\\";
    }
    try {
        framework_opening_ = true;
        DeleteContents();
        CFile in(in_path, CFile::modeRead | CFile::shareDenyWrite);
        CArchive load(&in, CArchive::load);
        load.m_pDocument = this;
        Serialize(load);
        load.Close();
        in.Close();
        framework_opening_ = false;
        if (const char* dump = std::getenv("C1_WORLD_FIELD_DUMP")) {
            write_field_dump(dump, world_runtime_.get());
        }
        // The test's native side has no sound manager, so its ticks play no
        // ambient sound and take no random number for one; muted, ours do
        // the same.
        semantic_document_->mute_setting = true;
        // An ordinary open makes the resource hosts in initialize_game_palette,
        // which this path skips.  Loading a creature makes them too; a world
        // without creatures had none when its first egg hatched.
        ensure_resource_hosts();
        headless::g_crash_path = std::string(CStringA(out_path).GetString()) + ".crash.txt";
        ::AddVectoredExceptionHandler(1, headless::report_page_fault);
        if (const char* repair = std::getenv("C1_HEADLESS_REPAIR");
            repair != nullptr && repair[0] == '1') {
            repair_world_data();
        }
        set_headless_hand(std::getenv("C1_HEADLESS_HAND"));
        const char* sweep_text = std::getenv("C1_HEADLESS_SWEEP");
        const long sweep = sweep_text == nullptr ? 0 : std::strtol(sweep_text, nullptr, 10);
        const char* snap = std::getenv("C1_HEADLESS_SNAP");
        std::vector<headless::ScriptLine> script;
        if (const char* script_path = std::getenv("C1_HEADLESS_SCRIPT")) {
            script = headless::load_script(script_path);
        }
        if (const char* events = std::getenv("C1_HEADLESS_EVENTS")) {
            headless::g_events = std::fopen(events, "w");
            if (headless::g_events == nullptr) {
                throw std::runtime_error(std::string("cannot write ") + events);
            }
            headless::scan_creatures(*this, 0, true);
        }
        const bool rnd_lines = std::getenv("C1_HEADLESS_RND") != nullptr;
        if (headless::g_events != nullptr &&
            (rnd_lines || std::getenv("C1_HEADLESS_RANDLOG") != nullptr)) {
            if (const char* range = std::getenv("C1_HEADLESS_RANDLOG")) {
                std::sscanf(range, "%ld:%ld", &headless::g_rand_from, &headless::g_rand_to);
            }
            if (!headless::count_rand_calls()) {
                std::fprintf(headless::g_events, "0\tNOTE\tno rand import slot found\n");
            }
        }
        // Document::save's sweep, without the write.
        const auto sweep_killed_objects = [this]() {
            clear_sprite_file_cache();
            for (std::size_t remaining = world_object_count(); remaining != 0; --remaining) {
                const std::size_t index = remaining - 1;
                if (!world_object_can_be_destroyed(index)) {
                    continue;
                }
                if (world_object_is_generated(index)) {
                    initialize_generated_object_runtime(index);
                    remove_generated_image(generated_image_filename(index));
                }
                destroy_world_object(index);
                remove_world_object(index);
            }
        };
        // With C1_HEADLESS_SUM=<period>: one OBJ line per period for every
        // registered object that is not a creature: the count and the sum of an
        // FNV-1a hash per object over its classifier, movement bounds, object
        // variables, timer period and countdown, its bounds and whether it
        // has a bounds reference.  The sum does not depend on the list order.
        // C1_HEADLESS_OBJDUMP=<from>:<to>: an OBJD line per object.
        const auto object_digest = [this](long tick) {
            static const long period =
                std::getenv("C1_HEADLESS_SUM") ? std::atol(std::getenv("C1_HEADLESS_SUM")) : 0;
            static long dump_from = -1;
            static long dump_to = -1;
            static bool parsed = false;
            if (!parsed) {
                parsed = true;
                if (const char* range = std::getenv("C1_HEADLESS_OBJDUMP")) {
                    std::sscanf(range, "%ld:%ld", &dump_from, &dump_to);
                }
            }
            if (period <= 0 || headless::g_events == nullptr || tick % period != 0 ||
                world_runtime_ == nullptr) {
                return;
            }
            std::uint32_t total = 0;
            int counted = 0;
            for (std::size_t index = 0; index < world_runtime_->object_count(); ++index) {
                const creatures1::objects::Object* object = world_runtime_->object_at(index);
                if (object == nullptr || (object->classifier_base() >> 24) == 4) {
                    continue;
                }
                creatures1::world::WorldRect bounds{};
                object->get_bounds(&bounds);
                // A speech bubble (2 1 2) is placed from the viewport: its
                // bounds stay out unless C1_HEADLESS_OBJ_BUBBLES is set.
                static const bool bubbles = std::getenv("C1_HEADLESS_OBJ_BUBBLES") != nullptr;
                if (!bubbles && (object->classifier_base() >> 8) == 0x020102U) {
                    bounds = {};
                }
                const creatures1::world::WorldRect& movement = object->movement_bounds();
                const std::uint32_t fields[] = {
                    object->classifier_base() >> 8,
                    static_cast<std::uint32_t>(movement.min_x),
                    static_cast<std::uint32_t>(movement.min_y),
                    static_cast<std::uint32_t>(movement.max_x),
                    static_cast<std::uint32_t>(movement.max_y),
                    object->object_variable(0),
                    object->object_variable(1),
                    object->object_variable(2),
                    static_cast<std::uint32_t>(
                        creatures1::objects::ObjectFieldDump::timer_period(*object)),
                    static_cast<std::uint32_t>(object->timer_countdown_for_script()),
                    static_cast<std::uint32_t>(bounds.min_x),
                    static_cast<std::uint32_t>(bounds.min_y),
                    static_cast<std::uint32_t>(bounds.max_x),
                    static_cast<std::uint32_t>(bounds.max_y),
                    object->bounds_reference_object() != nullptr ? 1U : 0U};
                std::uint32_t hash = 2166136261U;
                for (const std::uint32_t field : fields) {
                    for (int byte = 0; byte < 4; ++byte) {
                        hash = (hash ^ ((field >> (8 * byte)) & 255U)) * 16777619U;
                    }
                }
                total += hash;
                ++counted;
                if (tick >= dump_from && tick <= dump_to) {
                    std::fprintf(headless::g_events, "%ld\tOBJD", tick);
                    for (const std::uint32_t field : fields) {
                        std::fprintf(headless::g_events, "\t%d", static_cast<int>(field));
                    }
                    std::fprintf(headless::g_events, "\n");
                }
            }
            std::fprintf(headless::g_events, "%ld\tOBJ\tn=%d\thash=%08x\n", tick, counted, total);
        };
        // C1_HEADLESS_SCRLOG=<from>:<to>: a SCR line per running script.
        const auto script_log = [this](long tick) {
            static long log_from = 0;
            static long log_to = -1;
            static bool parsed = false;
            if (!parsed) {
                parsed = true;
                if (const char* range = std::getenv("C1_HEADLESS_SCRLOG")) {
                    std::sscanf(range, "%ld:%ld", &log_from, &log_to);
                }
            }
            if (headless::g_events == nullptr || tick < log_from || tick > log_to) {
                return;
            }
            for (const creatures1::scripting::Macro* macro :
                 creatures1::scripting::g_running_macros) {
                if (macro == nullptr) {
                    continue;
                }
                const creatures1::objects::Object* owner = macro->object_context.script_owner;
                char owner_text[16] = "none";
                if (owner != nullptr) {
                    std::snprintf(owner_text, sizeof owner_text, "%u",
                                  static_cast<unsigned>(owner->classifier_base() >> 8));
                    for (std::size_t index = 0; index < creature_count(); ++index) {
                        const auto* creature =
                            dynamic_cast<const creatures1::creatures::Creature*>(
                                creature_at(index));
                        if (creature == nullptr || &creature->skeleton() != owner) {
                            continue;
                        }
                        const std::uint32_t id = creature->skeleton().genome_source_filename;
                        char moniker[5] = {};
                        std::memcpy(moniker, &id, 4);
                        for (char& c : moniker) {
                            if (c != 0 && (c < 32 || c > 126)) {
                                c = '?';
                            }
                        }
                        std::snprintf(owner_text, sizeof owner_text, "%s", moniker);
                    }
                }
                std::uint32_t hash = 2166136261U;
                for (const char c : macro->script_buffer) {
                    hash = (hash ^ static_cast<unsigned char>(c)) * 16777619U;
                }
                std::string start = macro->script_buffer.substr(0, 60);
                for (char& c : start) {
                    if (c == '\t' || c == '\n' || c == '\r') {
                        c = ' ';
                    }
                }
                // The text around the cursor: 16 characters before it, ^, 28 after.
                const std::size_t cursor =
                    (std::min)(macro->script_cursor_offset, macro->script_buffer.size());
                const std::size_t before = cursor < 16 ? cursor : 16;
                std::string at = macro->script_buffer.substr(cursor - before, before) + "^" +
                                 macro->script_buffer.substr(cursor, 28);
                for (char& c : at) {
                    if (c == '\t' || c == '\n' || c == '\r') {
                        c = ' ';
                    }
                }
                std::fprintf(headless::g_events,
                             "%ld\tSCR\t%s\tip=%u\twait=%u\t%08x\t%s\tat=%s\n", tick, owner_text,
                             static_cast<unsigned>(cursor),
                             static_cast<unsigned>(macro->wait_ticks_remaining), hash,
                             start.c_str(), at.c_str());
            }
        };
        if (sweep > 0) {
            semantic_document_->autosave_blocked = true;
        }
        for (long tick = 0; tick < ticks; ++tick) {
            headless::g_tick = tick;
            headless::g_rand_calls = 0;
            for (const headless::ScriptLine& line : script) {
                const bool due = tick == line.tick ||
                                 (line.period > 0 && tick > line.tick &&
                                  (tick - line.tick) % line.period == 0);
                if (!due) {
                    continue;
                }
                if (line.caos.compare(0, 5, "hand ") == 0) {
                    set_headless_hand(line.caos.c_str() + 5);
                    if (headless::g_events != nullptr) {
                        std::fprintf(headless::g_events, "%ld\tHAND\t%d %d\n", tick,
                                     g_headless_hand_x, g_headless_hand_y);
                    }
                    continue;
                }
                if (line.caos.compare(0, 5, "type ") == 0) {
                    // Typed characters, as SFCView::OnCharQueueTextInput
                    // @00437270 queues them; "\n" in the text is Enter.
                    int queued = 0;
                    for (std::size_t i = 5; i < line.caos.size(); ++i) {
                        char character = line.caos[i];
                        if (character == '\\' && i + 1 < line.caos.size() &&
                            line.caos[i + 1] == 'n') {
                            character = '\r';
                            ++i;
                        }
                        if (enqueue_text_input(character)) {
                            ++queued;
                        }
                    }
                    if (headless::g_events != nullptr) {
                        std::fprintf(headless::g_events, "%ld\tTYPE\t%d\n", tick,
                                     queued);
                    }
                    continue;
                }
                if (line.caos.compare(0, 7, "export ") == 0 ||
                    line.caos.compare(0, 7, "import ") == 0) {
                    // The Export and Import menu commands
                    // (OnExportCurrentCreature @00431d20, OnImportCreature
                    // @00431fb0) with the file dialog answered by the path.
                    const bool exporting = line.caos[0] == 'e';
                    g_headless_transfer_path = line.caos.substr(7);
                    if (exporting) {
                        WindowsCreatureExportHost host(*this);
                        creatures1::application::export_current_creature(host);
                    } else {
                        WindowsCreatureImportHost host(*this);
                        creatures1::application::import_creature(host);
                    }
                    g_headless_transfer_path.clear();
                    if (headless::g_events != nullptr) {
                        std::fprintf(headless::g_events, "%ld\t%s\n", tick,
                                     exporting ? "EXPORT" : "IMPORT");
                    }
                    continue;
                }
                const std::string output = headless::run_caos(*this, line.caos);
                if (headless::g_events != nullptr) {
                    std::fprintf(headless::g_events, "%ld\tCAOS\t%s\t%s\n", tick,
                                 line.caos.c_str(), headless::one_line(output).c_str());
                }
            }
            update_world_tick();
            if (headless::g_events != nullptr && rnd_lines && headless::g_real_rand != nullptr) {
                std::fprintf(headless::g_events, "%ld\tRND\tn=%ld\tlast=%d\n", tick + 1,
                             headless::g_rand_calls, headless::g_rand_last);
            }
            if (headless::g_events != nullptr) {
                script_log(tick + 1);
                object_digest(tick + 1);
                headless::scan_creatures(*this, tick + 1, false);
            }
            if (sweep > 0 && tick % sweep == sweep - 1) {
                sweep_killed_objects();
                if (snap != nullptr && tick + 1 < ticks) {
                    const CString snap_path(
                        (std::string(snap) + std::to_string(tick + 1) + ".sfc").c_str());
                    CFile snap_file(snap_path, CFile::modeCreate | CFile::modeWrite |
                                                   CFile::shareExclusive);
                    CArchive snap_store(&snap_file, CArchive::store);
                    snap_store.m_pDocument = this;
                    Serialize(snap_store);
                    snap_store.Close();
                    snap_file.Close();
                }
            }
        }
        if (sweep > 0 && ticks > 0) {
            sweep_killed_objects();
        }
        if (headless::g_events != nullptr) {
            std::fclose(headless::g_events);
            headless::g_events = nullptr;
        }
        CFile out(out_path, CFile::modeCreate | CFile::modeWrite | CFile::shareExclusive);
        CArchive store(&out, CArchive::store);
        store.m_pDocument = this;
        Serialize(store);
        store.Close();
        out.Close();
    } catch (CException* exception) {
        framework_opening_ = false;
        char text[512] = {};
        exception->GetErrorMessage(text, sizeof(text));
        exception->Delete();
        error = text;
        return false;
    } catch (const std::exception& exception) {
        framework_opening_ = false;
        error = exception.what();
        return false;
    }
    return true;
}

void C1WindowsDocument::Serialize(CArchive& archive) {
    if (semantic_document_ == nullptr) {
        throw std::logic_error("C1 document serialization has no semantic document");
    }
    if (!archive.IsStoring()) {
        ArchiveHost host(*this, archive);
        semantic_document_->serialize(host);
        return;
    }
    // Not native: a save that fails in our own code throws a C++ exception,
    // which CDocument::OnSaveDocument does not catch (it catches CException).
    // It left the mirror temp file (MFCxxxx.tmp) open beside the world and
    // skipped MFC's failure path.  Record the reason, then hand MFC its own
    // exception: it aborts the temp file, leaves World.sfc as it was and
    // reports through ReportSaveLoadException.
    try {
        ArchiveHost host(*this, archive);
        semantic_document_->serialize(host);
    } catch (const std::exception& error) {
        log_world_save_failure(save_path_in_progress_.c_str(), error.what());
        save_reason_recorded_ = true;
        AfxThrowArchiveException(CArchiveException::genericException);
    }
}

void C1WindowsDocument::pan_view_to_selected_creature() {
    // `dde: panc` sets viewport navigation to manual and then centres on the
    // selected creature only when it is inside the pan region -- it is not the
    // unconditional origin request return_viewport_navigation_to_selection
    // performs.
    if (world_view_ != nullptr) {
        world_view_->set_navigation_mode(
            creatures1::ui::ViewportNavigationMode::manual);
    }
    if (renderer_ != nullptr) {
        renderer_->center_viewport_on_selected_creature_if_in_pan_region();
    }
}

void C1WindowsDocument::apply_view_sound_policy(
    creatures1::ui::SfcViewSoundPolicy policy) {
    if (world_view_ != nullptr) {
        world_view_->apply_sound_policy(policy);
    }
}

void C1WindowsDocument::update_keyboard_scroll() {
    if (world_view_ != nullptr) {
        world_view_->update_keyboard_scroll_for_world_tick();
    }
}

bool C1WindowsDocument::manual_viewport_navigation() const {
    return world_view_ != nullptr &&
           world_view_->manual_navigation_for_world_tick();
}

bool C1WindowsDocument::follows_selected_creature_viewport() const {
    return world_view_ != nullptr &&
           world_view_->camera_tracks_selected_creature();
}

void C1WindowsDocument::resume_following_selected_creature() {
    if (world_view_ != nullptr) {
        world_view_->resume_follow_navigation_for_world_tick();
    }
}

void C1WindowsDocument::reset_manual_navigation_safe_frame_count() {
    manual_navigation_safe_frame_count_ = 0;
    if (world_view_ != nullptr) {
        world_view_->set_manual_navigation_safe_frame_count_for_world_tick(0);
    }
}

std::uint32_t C1WindowsDocument::manual_navigation_safe_frame_count() const {
    return world_view_ == nullptr
               ? manual_navigation_safe_frame_count_
               : world_view_->manual_navigation_safe_frame_count_for_world_tick();
}

void C1WindowsDocument::reset_world_scrollbars() {
    reset_renderer_navigation();
    if (world_view_ != nullptr) {
        world_view_->reset_world_scrollbars_for_world_tick();
    }
}

IMPLEMENT_DYNCREATE(C1WindowsDocument, CDocument)

} // namespace creatures1::platform

namespace creatures1::platform {

creatures1::creatures::SkeletonSpriteBuildServices
C1WindowsDocument::skeleton_services(
    creatures1::creatures::SkeletonLifetimeHost& /*lifetime_host*/) {
    if (world_runtime_ == nullptr) {
        throw std::logic_error(
            "C1 skeleton sprite build has no active WorldRuntime");
    }
    return creatures1::creatures::SkeletonSpriteBuildServices{
        *resources_,      // body_resources
        *this,            // gallery_lifetime_host; document lifetime
                          // outlives every world-owned Skeleton
        *resources_,      // gallery_host
        // The registry must be the one the lifetime host releases into.  This
        // used to be *resources_, whose C1ResourceHost keeps a second,
        // unrelated gallery vector -- so a creature's body sprites were
        // registered there and then released through WorldRuntime, which threw
        // "gallery release for unknown gallery" and killed the application the
        // moment anything built a creature sprite.
        *world_runtime_,  // gallery_registry
        *resources_,      // output_files
        *resources_,      // binary_files
        pixel_cache_,
        sprite_files_,
        game_palette_.dta_buffers[0],
        palette_build_count_,
        secondary_resource_directory(kImageDirectoryIndex),
        resource_paths_[kImageDirectoryIndex],
        &entity_registry(),
        100,
        &image_tiers_};
}

} // namespace creatures1::platform
