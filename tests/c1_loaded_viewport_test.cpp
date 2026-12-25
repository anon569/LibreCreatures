// The camera of a loaded world (SFCDoc::Serialize's RequestViewportOrigin
// call @ 0043186e).  Moving the view shifts the view-relative objects (held,
// or made by a script and not put down yet) with it; placing the saved origin
// of a world that is already loaded must not, since those objects were saved
// where that view shows them.

#include "display/rendering.hpp"
#include "world/geometry.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace display = creatures1::display;
namespace world = creatures1::world;

namespace {

constexpr int kViewWidth = 640;
constexpr int kViewHeight = 480;

// One view-relative object, and what the renderer asks of its host.
class Host final : public display::WorldRendererHost {
public:
    int object_x = 2520;
    int object_y = 870;
    int anchor_updates = 0;
    std::vector<world::WorldRect> presented;

    void move_renderable_objects(int delta_x, int delta_y) override {
        object_x += delta_x;
        object_y += delta_y;
    }
    void update_view_anchored_objects() override { ++anchor_updates; }
    void present_current_view(void*, const world::WorldRect& view) override {
        presented.push_back(view);
    }

    void* game_palette() const override { return nullptr; }
    std::uint32_t realize_palette(void*, void*) override { return 0; }
    void invalidate_window(void*) override {}
    bool owner_is_minimized(void*) const override { return false; }
    display::Gallery* background_gallery() const override { return nullptr; }
    std::size_t entity_count() const override { return 0; }
    const creatures1::objects::Entity* entity_at(std::size_t) const override {
        return nullptr;
    }
    void report_invalid_render_registry_index() const override {}
    void report_invalid_sprite_image(
        const creatures1::objects::Entity&) const override {}
    void blit_image_to_dib(display::Image&, std::uint8_t*, int, int,
                           const world::WorldRect&, const world::WorldRect&,
                           bool) override {}
    display::Gallery* acquire_overlay_gallery(std::uint32_t) override {
        return nullptr;
    }
    void* create_memory_dc() override { return nullptr; }
    void* create_indexed_dib(void*, int, int, std::uint8_t*&) override {
        return nullptr;
    }
    void* select_bitmap(void*, void*) override { return nullptr; }
    void delete_object(void*) override {}
    void delete_dc(void*) override {}
    void bit_blt(void*, int, int, int, int, void*, int, int,
                 std::uint32_t) override {}
    void draw_dirty_world_outline(void*, const world::WorldRect&,
                                  const world::WorldRect&) override {}
    std::array<display::RendererPaletteEntry, 0x100> read_palette_entries(
        void*) const override {
        return {};
    }
    void set_dib_colour_table(
        void*, const std::array<display::RendererDibColour, 0x100>&) override {}
    void fill_client_background_black(void*) override {}
    void present_dirty_world_rect(void*, const world::WorldRect&,
                                  const world::WorldRect&) override {}
    creatures1::creatures::Creature* selected_creature() const override {
        return nullptr;
    }
    bool selected_creature_is_edit_object() const override { return false; }
    bool selected_creature_is_bounded() const override { return true; }
    bool selected_creature_down_foot(int&, int&) const override {
        return false;
    }
    world::WorldRect navigation_bounds() const override {
        return {0, 0, world::kWorldWidth, world::kWorldHeight};
    }
    bool contains_point(const world::WorldRect&, int, int) const override {
        return true;
    }
};

display::WorldRenderer make_renderer(Host& host) {
    return display::WorldRenderer(host, nullptr, 0, 0, kViewWidth, kViewHeight,
                                  nullptr, false, 0);
}

void assert_view(const display::WorldRenderer& renderer, const Host& host,
                 int left, int top) {
    assert(renderer.viewport_left() == left);
    assert(renderer.viewport_top() == top);
    assert(renderer.viewport_right() == left + kViewWidth);
    assert(renderer.viewport_bottom() == top + kViewHeight);
    assert(!host.presented.empty());
    const world::WorldRect& shown = host.presented.back();
    assert(shown.min_x == left && shown.min_y == top);
    assert(shown.max_x == left + kViewWidth);
    assert(shown.max_y == top + kViewHeight);
}

void test_loaded_origin_leaves_the_objects() {
    Host host;
    display::WorldRenderer renderer = make_renderer(host);
    renderer.place_loaded_viewport_origin(2200, 489);
    assert_view(renderer, host, 2200, 489);
    assert(host.presented.size() == 1);
    assert(host.object_x == 2520 && host.object_y == 870);
    assert(host.anchor_updates == 0);
}

// The same limits as any other origin: x wraps, y stays in the world.
void test_loaded_origin_limits() {
    struct Case {
        int x, y, left, top;
    };
    constexpr int kLowest = world::kWorldHeight - kViewHeight;
    const Case cases[] = {
        {0, 0, 0, 0},
        {world::kWorldWidth - 1, kLowest, world::kWorldWidth - 1, kLowest},
        {world::kWorldWidth, kLowest + 1, 0, kLowest},
        {-1, -1, world::kWorldWidth - 1, 0},
    };
    for (const Case& item : cases) {
        Host host;
        display::WorldRenderer renderer = make_renderer(host);
        renderer.place_loaded_viewport_origin(item.x, item.y);
        assert_view(renderer, host, item.left, item.top);
        assert(host.object_x == 2520 && host.object_y == 870);
    }
}

// Moving the view in play still takes the view-relative objects along, from
// the loaded origin on.
void test_moves_after_the_load_shift_the_objects() {
    Host host;
    display::WorldRenderer renderer = make_renderer(host);
    renderer.place_loaded_viewport_origin(2200, 489);

    renderer.set_viewport_origin(2300, 500);
    assert_view(renderer, host, 2300, 500);
    assert(host.object_x == 2620 && host.object_y == 881);
    assert(host.anchor_updates == 1);

    int delta_x = -50;
    int delta_y = 10;
    renderer.scroll_viewport(delta_x, delta_y);
    assert_view(renderer, host, 2250, 510);
    assert(host.object_x == 2570 && host.object_y == 891);
    assert(host.anchor_updates == 2);
}

}  // namespace

int main() {
    test_loaded_origin_leaves_the_objects();
    test_loaded_origin_limits();
    test_moves_after_the_load_shift_the_objects();
    std::puts("loaded viewport tests passed");
    return 0;
}
