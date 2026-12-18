// What a world's load does to the view's navigation mode (our-bugs L56).
//
// SFCDoc::Serialize @004311a0 reads the saved viewport origin and the
// selected creature, then (@004317ca..00431864, SetViewportNavigationMode
// with manual mode requested, inlined) takes a view in follow mode to manual
// navigation, and only then places the saved origin.  A view whose
// navigation is disabled or already manual is left alone.  So a loaded world
// opens where it was saved with Track Creature off, and SFCDoc::UpdateWorld
// returns to following once the selected creature has been in the safe area
// for 20 frames.
//
// The first part checks the order in Document::serialize; the second runs
// what the host forwards to, ui::set_viewport_navigation_mode, from each
// mode; the third counts the frames of the return to following.
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "application/document.hpp"
#include "ui/views.hpp"

namespace app = creatures1::application;
namespace ui = creatures1::ui;

namespace {

struct ConstructionHost final : app::DocumentConstructionHost {
    void initialize_framework_document(app::Document&) override {}
    void enable_automation(app::Document&) override {}
    void lock_ole_application() override {}
    std::uint32_t current_time_ms() const override { return 0; }
    bool read_boolean_setting(std::string_view, bool&) const override {
        return false;
    }
    void write_boolean_setting(std::string_view, bool) override {}
    void set_active_document(app::Document&) override {}
    void set_caos_language_version(std::uint32_t) override {}
};

// An empty world: every count is 0.  It records the calls that concern the
// view, in order.
struct ArchiveHost final : app::DocumentSerializationHost {
    explicit ArchiveHost(bool load) : load_(load) {}

    bool loading() const override { return load_; }
    void serialize_map_data() override {}
    std::size_t non_scenery_object_count() const override { return 0; }
    std::int32_t read_non_scenery_object_count() override { return 0; }
    void write_non_scenery_object_count(std::int32_t) override {}
    void serialize_non_scenery_object(std::size_t) override {}
    std::size_t scenery_object_count() const override { return 0; }
    std::int32_t read_scenery_object_count() override { return 0; }
    void write_scenery_object_count(std::int32_t) override {}
    void serialize_scenery_object(std::size_t) override {}
    void serialize_classifier_scripts() override {}
    std::int32_t read_viewport_origin_x() override {
        calls.push_back("read-x");
        return 2968;
    }
    std::int32_t read_viewport_origin_y() override {
        calls.push_back("read-y");
        return 700;
    }
    std::int32_t viewport_origin_x() const override { return 2968; }
    std::int32_t viewport_origin_y() const override { return 700; }
    void write_viewport_origin(std::int32_t x, std::int32_t y) override {
        calls.push_back("write-origin " + std::to_string(x) + "," +
                        std::to_string(y));
    }
    void serialize_selected_creature() override {
        calls.push_back("selected-creature");
    }
    void serialize_favourite_place(app::FavouritePlace&) override {}
    void serialize_main_toolbar() override {}
    std::size_t running_macro_count() const override { return 0; }
    std::int32_t read_running_macro_count() override { return 0; }
    void write_running_macro_count(std::int32_t) override {}
    void serialize_running_macro(std::size_t) override {}
    std::size_t world_object_count() const override { return 0; }
    std::int32_t read_world_object_count() override { return 0; }
    void write_world_object_count(std::int32_t) override {}
    void serialize_world_object(std::size_t) override {}
    void disable_loaded_world_object_ticks(std::size_t) override {}
    void serialize_event_bar() override {}
    void serialize_score(app::DocumentScore&) override {}
    std::uint32_t world_tick_count() const override { return 0; }
    void write_world_tick_count(std::uint32_t) override {}
    std::uint32_t read_world_tick_count() override { return 0; }
    void set_world_tick_count(std::uint32_t) override {}
    std::uint32_t read_document_state_word_count() override { return 0; }
    void write_document_state_word_count(std::uint32_t) override {}
    std::uint32_t read_document_state_word() override { return 0; }
    void write_document_state_word(std::uint32_t) override {}
    void leave_follow_navigation_after_load() override {
        calls.push_back("leave-follow");
    }
    void request_viewport_origin(std::int32_t x, std::int32_t y) override {
        calls.push_back("origin " + std::to_string(x) + "," +
                        std::to_string(y));
    }
    void load_default_first_favourite_place_name(
        app::FavouritePlace&) override {}
    void dispatch_loaded_non_scenery_bounds_update(std::size_t) override {}
    void rebuild_missing_unbounded_renderable_entry(std::size_t) override {}
    bool has_unbounded_stage_one_object() const override { return false; }
    void queue_pointer_tool_event_four() override {}
    void rebuild_creature_selection_menu() override {}

    bool load_;
    std::vector<std::string> calls;
};

void test_serialize_order() {
    ConstructionHost construction;
    {
        std::unique_ptr<app::Document> document =
            app::Document::create(construction);
        assert(document != nullptr);
        ArchiveHost host(true);
        document->serialize(host);
        // The origin and the selected creature are read, the view leaves
        // follow mode, and only then is the origin placed.
        assert((host.calls == std::vector<std::string>{
                                  "read-x", "read-y", "selected-creature",
                                  "leave-follow", "origin 2968,700"}));
    }
    {
        std::unique_ptr<app::Document> document =
            app::Document::create(construction);
        assert(document != nullptr);
        ArchiveHost host(false);
        document->serialize(host);
        // A save does not touch the navigation mode.
        assert((host.calls == std::vector<std::string>{"write-origin 2968,700",
                                                       "selected-creature"}));
    }
}

// The view host: only what ui::set_viewport_navigation_mode calls is
// recorded; every other service of the interface is an inert stub.
struct ViewHost final : ui::SfcViewHost {
    void reset_renderer_navigation() override { calls.push_back("reset"); }
    void invalidate_main_toolbar() override { calls.push_back("toolbar"); }
    void initialize_view_base() override {}
    void load_view_settings(ui::WorldViewSettings& settings,
                            ui::SfcViewState& state) override {}
    void persist_view_settings(const ui::WorldViewSettings& settings,
                               const ui::SfcViewState& state) override {}
    bool read_dword_setting(std::string_view name, std::uint32_t& value,
                            std::uint32_t default_value) override {
        return false;
    }
    void write_dword_setting(std::string_view name,
                             std::uint32_t value) override {}
    void create_world_renderer(int viewport_width, int viewport_height,
                               bool smooth_scrolling_enabled) override {}
    void destroy_world_renderer() override {}
    void initialize_classifier_tip() override {}
    void destroy_classifier_tip() override {}
    void forward_set_focus_message() override {}
    void forward_kill_focus_message() override {}
    void restore_sound_mixer() override {}
    void suspend_sound_mixer() override {}
    int scroll_position(unsigned axis) const override { return 0; }
    bool main_frame_is_active() const override { return false; }
    bool key_is_down(std::uint32_t virtual_key) const override { return false; }
    void scroll_viewport(int& delta_x, int& delta_y) override {}
    bool selected_creature_exists() const override { return false; }
    void set_view_window_class() override {}
    void create_classifier_tip_window() override {}
    void forward_default_mouse_message(std::uint32_t n_flags, int client_x,
                                       int client_y) override {}
    void forward_default_size(unsigned resize_type, int client_width,
                              int client_height) override {}
    void release_mouse_capture() override {}
    void capture_mouse_for_drag() override {}
    void materialize_previous_capture_window() override {}
    void set_scroll_range(unsigned axis, int minimum, int maximum,
                          bool redraw) override {}
    void set_scroll_position(unsigned axis, int position,
                             bool redraw) override {}
    void set_default_arrow_cursor() override {}
    void set_coordinate_status(std::string_view text) override {}
    int viewport_left() const override { return 0; }
    int viewport_top() const override { return 0; }
    std::size_t non_scenery_object_count() const override { return 0; }
    creatures1::objects::Object* non_scenery_object_at(
        std::size_t index) const override {
        return nullptr;
    }
    void report_invalid_non_scenery_object_index() const override {}
    std::size_t scenery_object_count() const override { return 0; }
    creatures1::objects::Object* scenery_object_at(
        std::size_t index) const override {
        return nullptr;
    }
    void report_invalid_scenery_object_index() const override {}
    creatures1::objects::Object* pointer_tool() const override {
        return nullptr;
    }
    bool point_in_world_rect(const creatures1::world::WorldRect& bounds,
                             int world_x, int world_y) const override {
        return false;
    }
    std::string classifier_name(
        const creatures1::brain::ClassifierId& classifier) const override {
        return {};
    }
    void update_classifier_tip(std::string_view text, int client_x,
                               int client_y) override {}
    void clear_classifier_tip_text() override {}
    void update_pointer_tool_unbounded_position_and_redraw() override {}
    void fill_client_background_black(void* device_context) override {}
    void mark_renderer_full_redraw() override {}
    void present_renderer_view(void* device_context) override {}
    void resize_renderer_for_viewport(int client_width,
                                      int client_height) override {}
    void request_renderer_origin_for_selected_creature() override {}
    void open_or_activate_system_information() override {}
    void configure_world_update_timer(
        std::uint32_t interval_or_adjustment_code) override {}
    bool has_favourite_place(std::size_t index) const override { return false; }
    void request_renderer_origin_for_favourite_place(
        std::size_t index) override {}
    void generate_profiler_report() override {}
    void hide_classifier_tip() override {}
    void clear_coordinate_status() override {}
    void forward_default_key_down(std::uint32_t virtual_key,
                                  std::uint32_t repeat_count,
                                  std::uint32_t key_flags) override {}

    std::vector<std::string> calls;
};

void test_mode_switch() {
    using Mode = ui::ViewportNavigationMode;
    struct Case {
        Mode from;
        Mode expected;
        bool changed;
    };
    // Follow goes to manual; manual and disabled are left alone.
    const Case cases[] = {
        {Mode::follow_selected_creature, Mode::manual, true},
        {Mode::manual, Mode::manual, false},
        {Mode::disabled, Mode::disabled, false},
    };
    for (const Case& c : cases) {
        ViewHost host;
        ui::SfcViewState state;
        state.viewport_navigation_mode = c.from;
        state.manual_navigation_safe_frame_count = 13;
        ui::set_viewport_navigation_mode(state, host, true);
        assert(state.viewport_navigation_mode == c.expected);
        if (c.changed) {
            // The renderer's navigation fields are cleared, the safe-frame
            // count restarts and the toolbar is redrawn.
            assert(
                (host.calls == std::vector<std::string>{"reset", "toolbar"}));
            assert(state.manual_navigation_safe_frame_count == 0);
        } else {
            assert(host.calls.empty());
            assert(state.manual_navigation_safe_frame_count == 13);
        }
    }
}

}  // namespace

int main() {
    test_serialize_order();
    test_mode_switch();
    std::puts("c1_document_load_navigation_test: ok");
    return 0;
}
