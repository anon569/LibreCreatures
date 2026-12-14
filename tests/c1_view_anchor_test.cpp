// UpdateViewAnchoredObjects @ 00413950, run when the view scrolls: the first
// renderable object other than the hand that follows the mouse is put at the
// mouse (a creature hangs below it), the hand goes to the mouse, or 16 pixels
// above it when it holds an object, and the edit object goes to the mouse.
// With row 91, a held object is centred in the hand's grip, where its own
// unbounded step puts it; the runtime build (-DLC_COMPAT_RUNTIME) checks the
// row both ways, the native build (-DLC_NATIVE_MODE) the original's way.

#include "common/compat.hpp"
#include "objects/lifecycle.hpp"
#include "objects/simple_object.hpp"

#include <cassert>
#include <cstdio>
#include <vector>

namespace objects = creatures1::objects;

namespace {

constexpr int kWorldWidth = 0x20a0;

class Anchor final : public objects::ViewAnchorObject {
public:
    Anchor(bool unbounded, bool creature, int width, int height)
        : unbounded_(unbounded), creature_(creature), width_(width),
          height_(height) {}

    bool is_view_unbounded() const override { return unbounded_; }
    bool is_creature() const override { return creature_; }
    int current_visual_height() const override { return height_; }
    int current_visual_width() const override { return width_; }
    void move_to(int world_x, int world_y) override {
        x = world_x;
        y = world_y;
        ++moves;
    }

    int x = -1;
    int y = -1;
    int moves = 0;

private:
    bool unbounded_;
    bool creature_;
    int width_;
    int height_;
};

void run(const objects::ViewAnchorInput& view, std::vector<Anchor*> renderables,
         Anchor* pointer, Anchor* edit = nullptr) {
    std::vector<objects::ViewAnchorObject*> values(renderables.begin(),
                                                   renderables.end());
    objects::update_view_anchored_objects(
        &view, {values.data(), values.size()}, pointer, edit);
}

bool row_91() { return LC_FIX(91); }

// The empty hand is itself a renderable that follows the mouse; it is
// skipped by identity, so it goes to the mouse and nothing else moves.
void test_empty_hand() {
    Anchor scenery(false, false, 40, 30);
    Anchor hand(true, false, 30, 30);
    run({100, 50, 1000, 200}, {&scenery, &hand}, &hand);
    assert(hand.x == 1100 && hand.y == 250);
    assert(hand.moves == 1);
    assert(scenery.moves == 0);
}

// A held object goes to the mouse, centred in the grip with row 91, and the
// hand 16 pixels above the mouse.  Only the first such object moves.
void test_held_object() {
    Anchor hand(false, false, 30, 30);
    Anchor held(true, false, 40, 20);
    Anchor other(true, false, 10, 10);
    run({100, 50, 1000, 200}, {&hand, &held, &other}, &hand);
    const int expected_x = row_91() ? 1100 + 22 - 20 : 1100;
    assert(held.x == expected_x && held.y == 250);
    assert(hand.x == 1100 && hand.y == 250 - 0x10);
    assert(other.moves == 0);
    assert(objects::SimpleObject::centred_held_object_x(1100, 40) == 1102);
}

// Near the world's ends the centred position wraps, as the object's own
// step wraps it.
void test_held_object_wraps() {
    Anchor hand(false, false, 30, 30);
    Anchor held(true, false, 80, 20);
    run({5, 50, 0, 200}, {&held}, &hand);
    const int expected_x = row_91() ? 5 + 22 - 40 + kWorldWidth : 5;
    assert(held.x == expected_x);

    Anchor held_right(true, false, 4, 20);
    run({kWorldWidth - 30, 50, 0, 200}, {&held_right}, &hand);
    const int expected_right =
        row_91() ? kWorldWidth - 30 + 22 - 2 : kWorldWidth - 30;
    assert(held_right.x == expected_right);

    // The mouse past the world's end wraps before anything is placed.
    Anchor held_past(true, false, 40, 20);
    run({20, 50, kWorldWidth - 10, 200}, {&held_past}, &hand);
    const int wrapped = 10;
    assert(hand.x == wrapped);
    assert(held_past.x == (row_91() ? wrapped + 22 - 20 : wrapped));
}

// A held creature hangs below the mouse and the hand stays at the mouse;
// row 91 does not touch it.
void test_held_creature() {
    Anchor hand(false, false, 30, 30);
    Anchor creature(true, true, 50, 60);
    run({100, 50, 1000, 200}, {&creature}, &hand);
    assert(creature.x == 1100 && creature.y == 250 + 60);
    assert(hand.x == 1100 && hand.y == 250);
}

// The edit object follows the mouse with or without a hand.
void test_edit_object() {
    Anchor edit(false, false, 30, 30);
    run({100, 50, 1000, 200}, {}, nullptr, &edit);
    assert(edit.x == 1100 && edit.y == 250);
}

void run_all() {
    test_empty_hand();
    test_held_object();
    test_held_object_wraps();
    test_held_creature();
    test_edit_object();
}

} // namespace

int main() {
#if defined(LC_COMPAT_RUNTIME)
    creatures1::common::set_compat_fixed(91, false);
    run_all();
    creatures1::common::set_compat_fixed(91, true);
    run_all();
#else
    run_all();
#endif
    std::puts("view anchor tests passed");
    return 0;
}
