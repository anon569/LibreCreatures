#include "document.hpp"
#include "../common/compat.hpp"
#include "../common/lab_trace.hpp"

#include <array>
#include <chrono>
#include <new>

#include "../scripting/classifier_scripts.hpp"

namespace creatures1::application {

namespace {

// Not native: four coarse timing buckets for one tick (LabTrace::timing),
// logged only when the tick ran long -- std::chrono::steady_clock is
// portable, so this needs no platform host method.  UI is input/viewport
// bookkeeping and the periodic kit/status-pane broadcasts; SIM is every
// object, script and creature update plus the tick-phase dispatch; RENDER is
// the deferred dirty-rectangle flush; IO is the autosave, the one point in a
// tick that touches disk.  Which bucket dominates a slow tick is the
// question to answer before any of them gets its own thread.
using TickClock = std::chrono::steady_clock;
constexpr double kSlowTickTraceThresholdMs = 20.0;

class PhaseTimer {
public:
    explicit PhaseTimer(double& accumulator)
        : accumulator_(accumulator), start_(TickClock::now()) {}
    ~PhaseTimer() {
        accumulator_ += std::chrono::duration<double, std::milli>(
                            TickClock::now() - start_)
                            .count();
    }
    PhaseTimer(const PhaseTimer&) = delete;
    PhaseTimer& operator=(const PhaseTimer&) = delete;

private:
    double& accumulator_;
    TickClock::time_point start_;
};

constexpr std::uint32_t kFavouritePlaceNavigationMode = 1;
constexpr std::uint32_t kWorldUpdateTimerRunning = 1;
constexpr std::uint32_t kWorldUpdateControlState = 9;
constexpr std::uint32_t kMaxWorldUpdateIntervalMs = 300;
constexpr std::size_t kSoundChannelCount = 0x20;
constexpr std::uint32_t kFavouritePlaceMenuIdBase = 0x8053;
// Native (SFCDoc::On{Open,New}Document, confirmed via raw disassembly)
// floors an unset interval to literally 1ms here -- but that 1ms request
// is not what a real player ever experienced.  A minidump-driven live
// comparison against the genuine, unmodified reference Creatures.exe
// (same machine, same Wine setup, same save) measured native's actual
// pace at ~90.2ms/tick even though its own code requests 1ms: native's
// own per-tick cost (period-appropriate rendering/GDI/MFC overhead) is
// itself the real bottleneck, not the timer request. This project's own
// tick body is measurably ~7x lighter, so the identical "request 1ms"
// logic instead bottlenecks on Windows' own SetTimer granularity floor
// (~12ms observed) -- ~7x the intended pace, confirmed by an exploding
// creature population (age/incubation/conception are all tick-gated).
// This is a real behavioral difference from native, not a native
// characteristic merely exposed by faster hardware: the reference exe
// does not exhibit it on the same hardware. 90ms happens to already
// exist as this project's own "select_slow_mode" constant
// (world/update_timer.cpp's kSlowModeIntervalMs) -- given how closely it
// matches the measured native pace, "slow mode" was almost certainly
// mislabeled and is actually native's real, only-ever-reached default.
// This default is used only when nothing has explicitly set an interval
// (a fresh session, no speed command issued yet); the explicit
// user-facing decrement-to-1ms floor in world/update_timer.cpp is left
// untouched, since that really is a deliberate native ludicrous-speed
// feature reachable only by repeatedly requesting it.
constexpr std::uint32_t kDefaultWorldUpdateIntervalMs = 90;
constexpr std::uint32_t kMaximumWorldUpdateIntervalMs = 300;
constexpr std::uint32_t kDefaultMaxNorns = 10;
constexpr std::uint32_t kWorldTickPhaseCount = 16;
// SFCDoc::UpdateWorld @ 0x004324e0 cycles its cohort counter through five
// values (0..4) while the cohort walk steps by four, so a creature at registry
// index 4, 8, 12... is in cohort 0 and in cohort 4 and gets a second brain,
// biochemistry and action pass every five ticks; the others get one.  The
// fix keeps the five-tick pace that the stock genomes and world are tuned to
// and steps by five, so every creature updates once every five ticks.
// (C2, C3 and DS use four cohorts stepped by four, but that is a 25% faster
// creature pace against the world's timers, food regrowth and ageing.)
// original-bugs.md row 1; native mode keeps five cohorts stepped by four.
constexpr std::uint32_t kCreatureUpdateCohortCount = 5;
constexpr std::uint32_t kCreatureUpdateStride = 5;
constexpr std::uint32_t kNativeCreatureUpdateStride = 4;
constexpr std::uint32_t kAmbientSoundCount = 0x1c;
constexpr std::uint32_t kAmbientSoundCooldownMinimum = 0x32;
constexpr std::uint32_t kAmbientSoundCooldownRange = 0x32;
constexpr std::uint32_t kPeriodicWorldUpdateCount = 0x4b0;

constexpr std::string_view kMuteSettingName = "Mute";
constexpr std::string_view kInformativeMenuSettingName = "InformativeMenu";

struct BuiltinScript {
    std::uint32_t packed_classifier;
    std::string_view text;
};

scripting::ScriptClassifier unpack_classifier(std::uint32_t packed) {
    return scripting::ScriptClassifier{
        static_cast<scripting::ScriptEvent>(packed & 0xffU),
        static_cast<std::uint8_t>((packed >> 8) & 0xffU),
        static_cast<std::uint8_t>((packed >> 16) & 0xffU),
        static_cast<std::uint8_t>((packed >> 24) & 0xffU),
    };
}

// These are the executable's built-in CAOS definitions. Keeping them as
// source data makes the recovered startup policy reviewable; parsing,
// storage, and replacement behavior remain in the scripting host.
constexpr std::array<BuiltinScript, 32> kBuiltinScripts{{
    {0x02010132, "anim [233320]"},
    {0x02010133, "anim [233320]"},
    {0x02010134, "anim [233320]"},
    {0x02010135, "pose 6"},
    {0x02010136, "pose 0"},
    {0x02020001, "pose 1,sndv [Bing]"},
    {0x02020000, "pose 0,sndv [Bing]"},
    {0x04000001, "doif from eq pntr,stm# writ targ 1,else,stm# writ targ 2,endi,doif aslp eq 0,say$ [Ooh!],endi"},
    {0x04000000, "doif from eq pntr,stm# writ targ 3,else,stm# writ targ 4,endi,doif aslp eq 0,say$ [Ouch!],endi"},
    {0x04000010, "impt 0,aim: 0,pose 12,loop,wait 50,stm# writ targ 12,ever"},
    {0x04000020, "impt 0,loop,rndv var0 0 1,doif var0 eq 0,pose 57,rndv var0 20 40,wait var0,else,pose 59,rndv var0 1 10,wait var0,pose 60,rndv var0 1 10,wait var0,endi,stm# writ targ 12,ever"},
    {0x04000011, "impt 3,aim: 0,appr,touc,wait 4,mesg writ _it_ 0,stm# writ targ 13,wait 4,pose 12,wait 20,done"},
    {0x02060011, "impt 4,aim: 0,appr,touc,mesg writ _it_ 4,wait 2,reps 3,pose 73,mesg writ _it_ 0,pose 74,wait 4,repe,pose 74,stm# writ targ 13,wait 20,done"},
    {0x020d0211, "impt 3,aim: 0,appr,touc,mesg writ _it_ 4,wait 4,pose 66,mesg writ _it_ 5,wait 4,pose 12,stm# writ targ 13,wait 20,done"},
    {0x04000012, "impt 3,aim: 1,appr,touc,wait 4,mesg writ _it_ 1,stm# writ targ 14,wait 4,pose 12,wait 20,done"},
    {0x04000013, "impt 3,aim: 2,appr,touc,wait 4,mesg writ _it_ 2,stm# writ targ 15,wait 4,pose 12,wait 20,done"},
    {0x04000014, "impt 2,aim: 0,loop,appr,stim writ targ 0 255 0 0 0 0 0 0 0 0 0 0,impt 1,pose 12,wait 30,stm# writ targ 16,ever"},
    {0x04000015, "doif driv 0 le 0,doif driv 8 gt 0,impt 4,aim: 0,anim [49505152R],stm# writ targ 17,stop,endi,else,impt 4,pose 39,wait 7,doif driv 9 gt 0,anim [53545556R],wait 40,endi,pose 12,endi,stm# writ targ 17,wait 20,done"},
    {0x04000016, "impt 3,aim: 0,appr,touc,wait 4,mesg writ _it_ 4,stm# writ targ 18,wait 4,pose 12,wait 20,done"},
    {0x04000017, "appr,drop,stm# writ targ 19,wait 20,done"},
    {0x04000027, "drop,stm# writ targ 19,wait 20,done"},
    {0x04000018, "impt 2,aim: 0,sayn,pose 12,stm# writ targ 20,wait 20,done"},
    {0x04000028, "impt 3,sayn,pose 34,stm# writ targ 20,wait 40,done"},
    {0x04000029, "loop,doif driv 6 gt 0,impt 3,pose 57,wait 25,stm# writ targ 21,impt 4,aslp 1,pose 58,wait 60,stm# writ targ 22,impt 15,pose 58,wait 255,stm# writ targ 22,impt 5,pose 58,wait 200,stm# writ targ 22,impt 4,aslp 0,pose 58,wait 25,stm# writ targ 22,else,doif driv 5 gt 0,impt 3,pose 58,wait 120,stm# writ targ 21,else,impt 1,pose 57,wait 50,stm# writ targ 21,endi,endi,ever"},
    {0x0400002a, "loop,impt 1,pose 60,anim [61626364R],wait 20,stm# writ targ 23,ever"},
    {0x0400001a, "loop,impt 1,pose 60,anim [61626364R],wait 20,stm# writ targ 23,ever"},
    {0x0400002b, "loop,impt 1,pose 59,anim [61626364R],wait 20,stm# writ targ 23,ever"},
    {0x0400001b, "loop,impt 1,pose 59,anim [61626364R],wait 20,stm# writ targ 23,ever"},
    {0x04000040, "pose 75,wait 8"},
    {0x04000048, "setv norn targ,sys: wtop,pose 77,sndv [dead.wav],wait 50,exec [Funeral Kit.exe] [new],wait 3000,kill ownr"},
    {0x04000032, "anim [232323230],sndv [Tckl]"},
    {0x04000034, "anim [1710],sndv [Spnk]"},
}};

void go_to_favourite_place(DocumentViewportHost& host,
                           const FavouritePlace& place) {
    host.set_viewport_navigation_mode(kFavouritePlaceNavigationMode);
    host.request_viewport_origin(
        static_cast<std::uint32_t>(static_cast<std::uint16_t>(
            place.viewport_origin_x)),
        static_cast<std::uint32_t>(static_cast<std::uint16_t>(
            place.viewport_origin_y)));
}

} // namespace

std::unique_ptr<Document> Document::create(DocumentConstructionHost& host) {
    auto document = std::unique_ptr<Document>(new (std::nothrow) Document());
    if (!document) {
        return nullptr;
    }

    host.initialize_framework_document(*document);
    host.enable_automation(*document);
    host.lock_ole_application();
    host.set_caos_language_version(5);
    document->last_autosave_time_ms = host.current_time_ms();
    document->favourite_place_count = 0;

    if (!host.read_boolean_setting(kMuteSettingName,
                                   document->mute_setting)) {
        document->mute_setting = false;
        host.write_boolean_setting(kMuteSettingName, false);
    }
    if (!host.read_boolean_setting(kInformativeMenuSettingName,
                                   document->informative_menu_setting)) {
        document->informative_menu_setting = false;
        host.write_boolean_setting(kInformativeMenuSettingName, false);
    }
    host.set_active_document(*document);
    return document;
}

void Document::destroy(DocumentDestructionHost& host) {
    host.unlock_ole_application();
    host.destroy_framework_document(*this);
}

void Document::delete_contents(DocumentContentsHost& host) {
    host.persist_and_close_eye_view();

    while (host.non_scenery_object_count() != 0) {
        host.delete_first_non_scenery_object();
    }
    while (host.scenery_count() != 0) {
        host.delete_first_scenery();
    }
    if (host.map_loaded()) {
        host.delete_map();
    }

    host.clear_sprite_file_cache();
    host.clear_charset_glyph_cache();
    while (host.gallery_count() != 0) {
        host.release_first_gallery();
    }
    host.remove_running_macros();
    host.clear_script_definitions();
    host.clear_object_registries();
    host.clear_renderable_objects();
    host.delete_framework_contents(*this);
    host.clear_document_selection();
}

void Document::close(DocumentCloseHost& host) {
    host.kill_world_update_timer();
    host.persist_and_close_eye_view();
    if (host.privilege_level() < 2 && !host.save_for_close(*this)) {
        host.report_save_failure();
    }
    host.close_framework_document(*this);
}

bool Document::save(DocumentSaveHost& host, std::string_view path) {
    host.clear_sprite_file_cache();

    for (std::size_t remaining = host.world_object_count(); remaining != 0;
         --remaining) {
        const std::size_t index = remaining - 1;
        if (!host.world_object_can_be_destroyed(index)) {
            continue;
        }
        if (host.world_object_is_generated(index)) {
            host.initialize_generated_object_runtime(index);
            host.remove_generated_image(host.generated_image_filename(index));
        }
        host.destroy_world_object(index);
        host.remove_world_object(index);
    }

    if (host.privilege_level() > 1) {
        host.reset_world_tick_count();
        host.clear_favourite_place_names(*this);
    }
    host.promote_temporary_world_backup();
    host.save_framework_document(*this, path);

    // The native SFCDoc path completes through the MFC save hook and returns
    // success from this wrapper. Failure reporting belongs to that adapter.
    return true;
}

bool Document::open_document(DocumentOpenHost& host, std::string_view path) {
    host.kill_world_update_timer();
    host.set_full_redraw_pending(false);

    if (!host.open_framework_document(*this, path) ||
        !host.initialize_game_palette()) {
        return false;
    }

    for (std::size_t index = 0; index < host.creature_count(); ++index) {
        host.validate_creature_body_sprites(index);
    }

    host.refresh_temporary_world_backup();
    host.load_charset_data();
    host.refresh_event_bar_object_display_panes();
    host.update_event_bar_status_panes();

    std::uint32_t interval_ms = host.world_update_timer_interval_ms();
    if (interval_ms == 0) {
        interval_ms = kDefaultWorldUpdateIntervalMs;
    } else if (interval_ms > kMaximumWorldUpdateIntervalMs) {
        interval_ms = kMaximumWorldUpdateIntervalMs;
    }
    host.set_world_update_timer_interval_ms(interval_ms);

    if (host.has_main_frame()) {
        host.arm_world_update_timer(interval_ms);
    }
    host.set_full_redraw_pending(true);
    host.update_main_window_title_for_selected_creature();

    if (host.max_norns_setting() < 1) {
        std::uint32_t max_norns = 0;
        if (!host.read_max_norns_setting(max_norns)) {
            max_norns = kDefaultMaxNorns;
            host.write_max_norns_setting(max_norns);
        }
        host.set_max_norns_setting(max_norns);
    }
    return true;
}

bool Document::on_new_document(DocumentNewWorldHost& host) {
    host.kill_world_update_timer();
    if (!host.initialize_framework_new_document(*this) ||
        !host.initialize_game_palette()) {
        return false;
    }

    host.seed_random_from_current_time();
    host.load_charset_data();
    host.create_legacy_world();

    const PointerToolInitialization pointer_tool{
        0x74737973, 0, 9, false, 0xa0, 100, 9999, 0,
        0x02010100, 0xff, 0, 0, 0, 0x18, 0x1f};
    host.create_pointer_tool(pointer_tool);
    for (const BuiltinScript& script : kBuiltinScripts) {
        host.install_builtin_script(unpack_classifier(script.packed_classifier),
                                    script.text);
    }

    std::uint32_t interval_ms = host.world_update_timer_interval_ms();
    if (interval_ms == 0) {
        interval_ms = kDefaultWorldUpdateIntervalMs;
    } else if (interval_ms > kMaximumWorldUpdateIntervalMs) {
        interval_ms = kMaximumWorldUpdateIntervalMs;
    }
    host.set_world_update_timer_interval_ms(interval_ms);
    if (host.has_main_frame()) {
        host.arm_world_update_timer(interval_ms);
    }
    return true;
}

CreatureUpdateSchedule creature_update_schedule() {
    return {kCreatureUpdateCohortCount,
            LC_FIX(1) ? kCreatureUpdateStride : kNativeCreatureUpdateStride};
}

void Document::update_world(DocumentWorldUpdateHost& host) {
    if (host.world_update_in_progress()) {
        return;
    }
    host.set_world_update_in_progress(true);

    double ui_ms = 0.0;
    double render_ms = 0.0;
    double io_ms = 0.0;
    // SIM, broken down by sub-phase: which one spikes decides what (if
    // anything) is worth its own thread.
    double objects_ms = 0.0;
    double scripts_ms = 0.0;
    double brain_ms = 0.0;
    double biochem_ms = 0.0;
    double action_ms = 0.0;
    double dreaming_ms = 0.0;
    double sound_ms = 0.0;
    double phase_ms = 0.0;

    {
        PhaseTimer timer(ui_ms);
        if (host.has_edit_object()) {
            host.place_edit_object_at_pointer();
            if (host.pending_right_button()) {
                host.clear_pending_input();
                host.finalize_edit_object();
                host.clear_edit_object();
            }
        }
    }

    // Native enables deferred dirty-rectangle rendering here, immediately
    // before the object registry walk, and drains it after the tick-phase
    // dispatch below.
    host.begin_deferred_dirty_rectangles();

    {
        PhaseTimer timer(objects_ms);
        // Non-scenery objects can add or remove registry entries while
        // ticking; re-read the count after each dispatch just as the
        // native index walk did.
        for (std::size_t index = 0;
             index < host.non_scenery_object_count(); ++index) {
            if (host.non_scenery_object_tick_enabled(index)) {
                host.tick_non_scenery_object(index);
            }
        }
    }

    {
        PhaseTimer timer(ui_ms);
        char input_character = '\0';
        if (host.pop_text_input_character(input_character)) {
            if (input_character == '\r') {
                host.commit_text_input();
            } else if (input_character == '\b') {
                if (host.text_input_length() != 0) {
                    host.erase_last_text_input_character();
                }
                host.update_text_input_target();
            } else if (static_cast<unsigned char>(input_character - 0x20) <
                           0x5b &&
                       host.text_input_length() <
                           host.text_input_max_length() &&
                       host.text_input_character_allowed(
                           input_character,
                           host.text_input_allowed_character_flags())) {
                host.append_text_input_character(input_character);
                host.update_text_input_target();
            } else {
                host.update_text_input_target();
            }
        }

        host.update_selected_creature_follow_viewport();
    }

    {
        PhaseTimer timer(scripts_ms);
        // LibreCreatures deviation.  SFCDoc::UpdateWorld @004324e0 steps its
        // index after every ExecuteInterpreter, but a script that ends is
        // removed from g_running_macro_slots by compacting the array
        // (RemoveFromRunningSchedulerAndDestroy @0041a3e0), so the next
        // script moves into the slot just run and loses its turn that tick.
        // The host returns the next slot with removals accounted for.
        for (std::size_t index = 0; index < host.running_macro_count();) {
            // ExecuteInterpreter remains a separate held semantic row; this
            // adapter is its typed world-scheduler boundary.
            const std::size_t next = host.execute_running_macro(index);
            // Native steps to the next slot whatever was removed (row 61).
            index = LC_FIX(61) ? next : index + 1;
        }
    }

    {
        const CreatureUpdateSchedule schedule = creature_update_schedule();
        const std::uint32_t cohort = host.creature_update_cohort();
        // Creature updates can change the registry.  The native index walk
        // re-read its current size after each update, so keep the bound
        // live instead of freezing the count at the start of the cohort.
        for (std::size_t index = cohort; index < host.creature_count();
             index += schedule.stride) {
            if (!host.creature_tick_enabled(index) ||
                host.creature_is_dreaming(index)) {
                continue;
            }
            if (host.creature_is_alive(index)) {
                PhaseTimer timer(brain_ms);
                if (host.selected_action_is_in_range(index)) {
                    host.boost_selected_action_activation(index);
                }
                host.update_creature_brain(index);
            }
            {
                PhaseTimer timer(biochem_ms);
                host.update_creature_biochemistry(index);
            }
            if (host.creature_is_alive(index)) {
                PhaseTimer timer(action_ms);
                host.update_creature_action_selection(index);
            }
            host.increment_creature_biochemistry_tick(index);
        }

        host.set_creature_update_cohort(
            cohort + 1 < schedule.cohorts ? cohort + 1 : 0);
    }

    {
        PhaseTimer timer(dreaming_ms);
        for (std::size_t index = 0; index < host.creature_count(); ++index) {
            if (host.creature_tick_enabled(index)) {
                host.process_creature_dreaming(index);
            }
        }
    }

    {
        PhaseTimer timer(sound_ms);
        if (host.sound_manager_available()) {
            host.update_sound_system();
            const std::uint32_t cooldown = host.ambient_sound_cooldown_ticks();
            if (cooldown == 0) {
                if (!mute_setting && !host.sound_muted()) {
                    const std::uint32_t random_index =
                        host.random_ambient_sound_index() %
                            kAmbientSoundCount +
                        1;
                    std::uint32_t sound_id =
                        host.ambient_sound_descriptor_override();
                    if (sound_id == 0) {
                        sound_id =
                            (((random_index % 10) << 8) |
                             (random_index / 10))
                            << 16;
                        sound_id += 0x3030554d;
                    }
                    if (host.sound_mixer_ready() &&
                        host.load_ambient_sound(sound_id)) {
                        host.start_ambient_sound(sound_id);
                    }
                    host.set_ambient_sound_cooldown_ticks(
                        host.random_ambient_sound_index() %
                            kAmbientSoundCooldownRange +
                        kAmbientSoundCooldownMinimum);
                } else {
                    host.set_ambient_sound_cooldown_ticks(1);
                }
            } else {
                host.set_ambient_sound_cooldown_ticks(cooldown - 1);
            }
        }
    }

    {
        PhaseTimer timer(ui_ms);
        host.update_keyboard_scroll();
        if (!host.advance_smooth_scroll()) {
            if (host.manual_viewport_navigation()) {
                if (!host.selected_creature_in_safe_area()) {
                    host.reset_manual_navigation_safe_frame_count();
                } else {
                    const std::uint32_t safe_frames =
                        host.manual_navigation_safe_frame_count() + 1;
                    host.set_manual_navigation_safe_frame_count(safe_frames);
                    if (safe_frames == 0x14) {
                        host.reset_world_scrollbars();
                        host.resume_following_selected_creature();
                        host.invalidate_main_toolbar();
                    }
                }
            } else if (host.follows_selected_creature_viewport()) {
                // SFCDoc::UpdateWorld follows only in FOLLOW mode; with
                // Track Creature turned off (mode 0) the camera stays where
                // it is.
                host.follow_selected_creature_viewport();
            }
        }
    }

    std::uint32_t phase = host.world_tick_phase() + 1;
    if (phase >= kWorldTickPhaseCount) {
        phase = 0;
    }
    host.set_world_tick_phase(phase);
    {
        PhaseTimer timer(phase_ms);
        host.dispatch_world_tick_phase(phase);
    }
    {
        PhaseTimer timer(render_ms);
        host.flush_deferred_dirty_rectangles();
    }

    const std::uint32_t world_tick_count = host.world_tick_count();
    {
        PhaseTimer timer(ui_ms);
        if (world_tick_count % kPeriodicWorldUpdateCount ==
            kPeriodicWorldUpdateCount - 1) {
            score.population_time_accumulator +=
                static_cast<std::uint32_t>(host.selected_creature_count());
            host.publish_periodic_score_to_embedded_control(score);
        }
        if (world_tick_count % 100 == 99) {
            host.update_event_bar_status_panes();
        }
    }

    const std::uint32_t now = host.current_time_ms();
    const std::uint32_t elapsed = now - last_autosave_time_ms;
    if (!autosave_blocked &&
        (elapsed >= host.autosave_interval_ms() ||
         now < last_autosave_time_ms) && host.privilege_level() < 2) {
        PhaseTimer timer(io_ms);
        // SFCDoc::UpdateWorld @ 00432be6 broadcasts this same toggle code
        // here, before the save even starts, and again @ 00432c8b once it's
        // done -- a matched pair. Kits treat this code as a toggle, not a
        // set, so sending only the closing half (as this used to) flips
        // every open kit's running/paused belief once per autosave and
        // never flips it back, permanently desyncing it from the real
        // world-update state after the very first autosave.
        host.broadcast_embedded_control_state(kWorldUpdateControlState);
        const std::string old_title = host.capture_main_window_title();
        host.set_temporary_main_window_title();
        host.set_application_busy(true);
        bool saved = false;
        try {
            host.promote_temporary_world_backup();
            saved = host.save_for_autosave(*this);
            if (saved) {
                host.refresh_temporary_world_backup();
            }
        } catch (...) {
            // The document remains playable. The platform save boundary has
            // failed; stop autosaving for this session rather than producing a
            // temp-file storm while an escaped archive exception is diagnosed.
            autosave_blocked = true;
        }
        host.set_application_busy(false);
        host.restore_main_window_title(old_title);
        host.broadcast_embedded_control_state(kWorldUpdateControlState);
        // SFCDoc::UpdateWorld refreshes this gate after the save hook returns,
        // whether the underlying MFC hook reported success or failure.
        last_autosave_time_ms = host.current_time_ms();
    }

    host.set_world_tick_count(world_tick_count + 1);
    host.set_world_update_in_progress(false);

    const double sim_ms = objects_ms + scripts_ms + brain_ms + biochem_ms +
                          action_ms + dreaming_ms + sound_ms + phase_ms;
    const double total_ms = ui_ms + sim_ms + render_ms + io_ms;
    if (total_ms >= kSlowTickTraceThresholdMs) {
        creatures1::common::lab_trace(
            creatures1::common::LabTrace::timing,
            "slow tick breakdown: total=%.1fms sim=%.1fms render=%.1fms "
            "io=%.1fms ui=%.1fms | sim: objects=%.1fms scripts=%.1fms "
            "brain=%.1fms biochem=%.1fms action=%.1fms dreaming=%.1fms "
            "sound=%.1fms phase=%.1fms",
            total_ms, sim_ms, render_ms, io_ms, ui_ms, objects_ms,
            scripts_ms, brain_ms, biochem_ms, action_ms, dreaming_ms,
            sound_ms, phase_ms);
    }
}

void Document::serialize(DocumentSerializationHost& host) {
    if (!host.loading()) {
        host.serialize_map_data();

        host.write_non_scenery_object_count(
            static_cast<std::int32_t>(host.non_scenery_object_count()));
        for (std::size_t index = 0; index < host.non_scenery_object_count();
             ++index) {
            host.serialize_non_scenery_object(index);
        }

        host.write_scenery_object_count(
            static_cast<std::int32_t>(host.scenery_object_count()));
        for (std::size_t index = 0; index < host.scenery_object_count();
             ++index) {
            host.serialize_scenery_object(index);
        }

        host.serialize_classifier_scripts();
        host.write_viewport_origin(host.viewport_origin_x(),
                                   host.viewport_origin_y());
        host.serialize_selected_creature();
        for (FavouritePlace& place : favourite_places) {
            host.serialize_favourite_place(place);
        }
        host.serialize_main_toolbar();

        host.write_running_macro_count(
            static_cast<std::int32_t>(host.running_macro_count()));
        for (std::size_t index = 0; index < host.running_macro_count(); ++index) {
            host.serialize_running_macro(index);
        }

        host.write_world_object_count(
            static_cast<std::int32_t>(host.world_object_count()));
        for (std::size_t index = 0; index < host.world_object_count(); ++index) {
            host.serialize_world_object(index);
        }
        host.serialize_event_bar();
        host.serialize_score(score);
        host.write_world_tick_count(host.world_tick_count());

        serialized_document_state_word_count = static_cast<std::uint32_t>(
            serialized_document_state_words.size());
        host.write_document_state_word_count(
            serialized_document_state_word_count);
        for (std::uint32_t word : serialized_document_state_words) {
            host.write_document_state_word(word);
        }
        host.rebuild_creature_selection_menu();
        return;
    }

    host.serialize_map_data();
    const std::int32_t non_scenery_count =
        host.read_non_scenery_object_count();
    for (std::int32_t index = 0; index < non_scenery_count; ++index) {
        host.serialize_non_scenery_object(static_cast<std::size_t>(index));
    }

    const std::int32_t scenery_count = host.read_scenery_object_count();
    for (std::int32_t index = 0; index < scenery_count; ++index) {
        host.serialize_scenery_object(static_cast<std::size_t>(index));
    }

    host.serialize_classifier_scripts();
    const std::int32_t viewport_x = host.read_viewport_origin_x();
    const std::int32_t viewport_y = host.read_viewport_origin_y();
    host.serialize_selected_creature();
    // SFCDoc::Serialize @004317ca..00431864 is SetViewportNavigationMode
    // with manual mode requested, inlined: it reads the view's navigation
    // mode (g_SFCView +0x124) and, unless that is disabled (0) or already
    // manual (1), sets manual, clears the renderer's navigation, zeroes the
    // safe frame count (+0x128) and invalidates the toolbar.  So a loaded
    // world opens at its saved origin with Track Creature off, and
    // UpdateWorld returns to following once the selected creature has been
    // in the safe area for 20 frames.
    host.leave_follow_navigation_after_load();
    host.request_viewport_origin(viewport_x, viewport_y);

    favourite_place_count = 0;
    for (std::size_t index = 0; index < favourite_places.size(); ++index) {
        FavouritePlace& place = favourite_places[index];
        host.serialize_favourite_place(place);
        if (!place.name.empty()) {
            favourite_place_count = index + 1;
        }
    }
    host.load_default_first_favourite_place_name(favourite_places.front());
    host.serialize_main_toolbar();

    const std::int32_t running_macro_count = host.read_running_macro_count();
    for (std::int32_t index = 0; index < running_macro_count; ++index) {
        host.serialize_running_macro(static_cast<std::size_t>(index));
    }

    const std::int32_t world_object_count = host.read_world_object_count();
    for (std::int32_t index = 0; index < world_object_count; ++index) {
        const std::size_t object_index = static_cast<std::size_t>(index);
        host.serialize_world_object(object_index);
        host.disable_loaded_world_object_ticks(object_index);
    }
    host.serialize_event_bar();

    for (std::size_t index = 0; index < host.non_scenery_object_count(); ++index) {
        host.dispatch_loaded_non_scenery_bounds_update(index);
        host.rebuild_missing_unbounded_renderable_entry(index);
    }
    host.serialize_score(score);
    host.set_world_tick_count(host.read_world_tick_count());

    serialized_document_state_word_count =
        host.read_document_state_word_count();
    serialized_document_state_words.clear();
    serialized_document_state_words.reserve(
        serialized_document_state_word_count);
    for (std::uint32_t index = 0;
         index < serialized_document_state_word_count; ++index) {
        serialized_document_state_words.push_back(
            host.read_document_state_word());
    }

    if (host.has_unbounded_stage_one_object()) {
        return;
    }
    host.queue_pointer_tool_event_four();
}

void Document::toggle_informative_selection_menu(
    DocumentInformativeSelectionHost& host) {
    informative_menu_setting = !informative_menu_setting;
    host.persist_informative_menu_setting(informative_menu_setting);
    host.rebuild_informative_selection_menu(informative_menu_setting);
}

const DocumentRuntimeClass& Document::runtime_class() {
    static const DocumentRuntimeClass descriptor{"SFCDoc"};
    return descriptor;
}

void Document::update_informative_selection_menu(
    DocumentCommandUpdateHost& command_ui, bool world_update_running) const {
    command_ui.set_checked(informative_menu_setting);
    command_ui.set_enabled(world_update_running);
}

void Document::update_mute_menu(DocumentCommandUpdateHost& command_ui,
                                bool world_update_running) const {
    command_ui.set_checked(mute_setting);
    command_ui.set_enabled(world_update_running);
}

void Document::add_favourite_place_from_current_viewport(
    DocumentFavouritePlaceHost& host) {
    std::string name;
    if (!host.prompt_for_favourite_place_name(name) ||
        favourite_place_count == kFavouritePlaceCapacity) {
        return;
    }

    FavouritePlace& place = favourite_places[favourite_place_count];
    place.name = name;
    place.viewport_origin_x = host.current_viewport_origin_x();
    place.viewport_origin_y = host.current_viewport_origin_y();

    const std::uint32_t command_id =
        kFavouritePlaceMenuIdBase +
        static_cast<std::uint32_t>(favourite_place_count);
    if (!host.append_favourite_place_menu(command_id, place.name)) {
        // The original empties the name only; the coordinates stay.
        place.name.clear();
        return;
    }
    ++favourite_place_count;
}

void go_to_first_favourite_place(DocumentViewportHost& host,
                                 const FavouritePlace& place) {
    go_to_favourite_place(host, place);
}

void go_to_second_favourite_place(DocumentViewportHost& host,
                                  const FavouritePlace& place) {
    go_to_favourite_place(host, place);
}

void go_to_third_favourite_place(DocumentViewportHost& host,
                                 const FavouritePlace& place) {
    go_to_favourite_place(host, place);
}

void go_to_fourth_favourite_place(DocumentViewportHost& host,
                                  const FavouritePlace& place) {
    go_to_favourite_place(host, place);
}

void go_to_fifth_favourite_place(DocumentViewportHost& host,
                                 const FavouritePlace& place) {
    go_to_favourite_place(host, place);
}

void go_to_sixth_favourite_place(DocumentViewportHost& host,
                                 const FavouritePlace& place) {
    go_to_favourite_place(host, place);
}

void Document::go_to_favourite_place(DocumentViewportHost& host,
                                     std::size_t index) const {
    // GoToFirstFavouritePlace @ 0x00432320 and its five siblings switch the
    // view to manual navigation before moving it.  Without that, Track
    // Creature pulled the camera straight back to the selected norn.
    using GoTo = void (*)(DocumentViewportHost&, const FavouritePlace&);
    static constexpr GoTo kGoTo[kFavouritePlaceCapacity] = {
        go_to_first_favourite_place,  go_to_second_favourite_place,
        go_to_third_favourite_place,  go_to_fourth_favourite_place,
        go_to_fifth_favourite_place,  go_to_sixth_favourite_place,
    };
    if (index < kFavouritePlaceCapacity) {
        kGoTo[index](host, favourite_places[index]);
    }
}

void service_world_update_timer(DocumentTimerHost& host) {
    if (host.world_update_timer_is_running()) {
        host.broadcast_embedded_control_state(kWorldUpdateControlState);
        host.kill_world_update_timer();

        std::size_t object_index = 0;
        while (object_index < host.non_scenery_object_count()) {
            const std::int32_t channel =
                host.object_sound_channel(object_index);
            if (channel >= 0) {
                if (host.debug_logging_available()) {
                    host.log_continuous_sound_stop(channel);
                }
                if (!host.sound_mixer_is_suspended() &&
                    static_cast<std::size_t>(channel) < kSoundChannelCount) {
                    host.clear_sound_channel_active(
                        static_cast<std::size_t>(channel));
                    host.stop_sound_channel(
                        static_cast<std::size_t>(channel));
                }
                host.release_object_sound_channel(object_index);
            }
            ++object_index;
        }
        host.stop_all_sounds();
        host.mark_world_update_timer_paused();
    } else if (host.privilege_level() > 1) {
        host.update_world();
    }

    host.invalidate_main_toolbar();
}

void arm_world_update_timer(DocumentTimerHost& host) {
    // CApplication::ArmWorldUpdateTimer @ 0x004337e0.  Resume is a no-op when
    // the world is already running, and the interval survives the pause -- it
    // is only clamped, never cleared, so the world comes back at the speed it
    // was stopped at.
    if (!host.world_update_timer_is_running()) {
        host.broadcast_embedded_control_state(kWorldUpdateControlState);

        std::uint32_t interval_ms = host.world_update_timer_interval_ms();
        if (interval_ms == 0) {
            interval_ms = 1;
        } else if (interval_ms > kMaxWorldUpdateIntervalMs) {
            interval_ms = kMaxWorldUpdateIntervalMs;
        }
        host.set_world_update_timer_interval_ms(interval_ms);
        host.arm_world_update_timer(interval_ms);
        host.mark_world_update_timer_running();
    }

    host.invalidate_main_toolbar();
}

} // namespace creatures1::application
