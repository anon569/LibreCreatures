// creatures/head_pictures: which picture of a norn's head is shown for a view
// (original-bugs.md row 117) and where it is put (row 118).  Needs no game
// files: the heads here have only the sizes of the shipped ones.
#include "common/compat.hpp"
#include "creatures/skeleton.hpp"
#include "world/geometry.hpp"

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>

using namespace creatures1;
using namespace creatures1::creatures;

namespace {

void check(bool ok, const std::string& what) {
    if (!ok) {
        std::printf("FAILED: %s\n", what.c_str());
        std::exit(1);
    }
}

struct Size {
    int width;
    int height;
};
using HeadSizes = std::array<Size, 26>;

// A060.spr, the old male Banana norn's head.
constexpr HeadSizes kOldMaleHead{{
    {72, 62}, {76, 62}, {60, 63}, {60, 62}, {60, 62}, {60, 63}, {76, 62},
    {72, 63}, {92, 52}, {92, 49}, {92, 52}, {92, 52}, {92, 52}, {72, 62},
    {72, 62}, {60, 63}, {60, 62}, {64, 63}, {60, 63}, {76, 62}, {72, 63},
    {92, 52}, {92, 49}, {92, 52}, {92, 52}, {92, 52},
}};

// A460.spr, the old female Banana norn's head.
constexpr HeadSizes kOldFemaleHead{{
    {60, 49}, {56, 47}, {56, 46}, {52, 56}, {60, 49}, {56, 46}, {56, 46},
    {52, 56}, {88, 50}, {88, 50}, {88, 50}, {88, 50}, {88, 50}, {68, 52},
    {72, 58}, {60, 54}, {64, 63}, {68, 52}, {72, 58}, {60, 54}, {64, 63},
    {88, 50}, {88, 50}, {88, 50}, {88, 50}, {88, 50},
}};

constexpr int kBodyX = 400;
constexpr int kBodyY = 300;

// The neck in the head's picture of a view, and the mouth.
int neck_x(int view) { return 20 + view; }
int neck_y(int view) { return 40 + view; }

// A body with only a head, whose pictures follow the body's in the gallery.
struct Norn {
    explicit Norn(const HeadSizes& sizes) {
        constexpr std::uint8_t kBodyPictures = 10;
        constexpr std::uint32_t kPictures = kBodyPictures + 26;
        gallery.image_count = kPictures;
        gallery.images = std::make_unique<display::Image[]>(kPictures);
        for (std::uint32_t image = 0; image < kPictures; ++image) {
            const Size size = image < kBodyPictures
                                  ? Size{40, 60}
                                  : sizes[image - kBodyPictures];
            gallery.images[image].configure(&gallery, size.width, size.height,
                                            0);
        }
        skeleton.body = std::make_unique<Body>();
        skeleton.body->configure_render_state(&gallery, 0, 0);
        head.configure_render_state(&gallery, kBodyPictures, 0);
        for (std::size_t view = 0; view < kAttachmentViewCount; ++view) {
            const int number = static_cast<int>(view);
            head.attachment_table.anchor_a_x[view] =
                static_cast<std::uint8_t>(neck_x(number));
            head.attachment_table.anchor_a_y[view] =
                static_cast<std::uint8_t>(neck_y(number));
        }
        skeleton.limb_chain_heads[0] = &head;
        skeleton.down_foot_x = kBodyX;
        skeleton.down_foot_y = kBodyY;
    }
    ~Norn() { skeleton.limb_chain_heads[0] = nullptr; }

    void show(FacingDirection facing, int pose, bool eyes_open, int face = 0) {
        skeleton.facing_direction = facing;
        head.pose_frame_index = static_cast<std::uint8_t>(pose);
        skeleton.eyes_open = eyes_open;
        skeleton.drive_threshold_state = static_cast<std::uint8_t>(face);
        skeleton.recompute_body_part_layout();
    }
    int picture() const {
        return head.current_image_index() - head.image_index_base();
    }
    // How far the head stands from where the joints of a view put it.
    bool is_at(int view, int shift_x, int shift_y) const {
        return head.world_x() == kBodyX - neck_x(view) - shift_x &&
               head.world_y() == kBodyY - neck_y(view) - shift_y;
    }

    display::Gallery gallery;
    Skeleton skeleton;
    LimbPart head;
};

void check_reversed_views() {
    const bool fixed = LC_FIX(117);
    Norn norn(kOldMaleHead);
    for (int pose = 0; pose < 4; ++pose) {
        for (const bool open : {true, false}) {
            const int shut = open ? 0 : 13;
            norn.show(FacingDirection::east, pose, open);
            check(norn.picture() == pose + shut && norn.is_at(pose, 0, 0),
                  "the views to the right stay");
            const int view = fixed ? 7 - pose : pose + 4;
            norn.show(FacingDirection::west, pose, open);
            check(norn.picture() == view + shut,
                  "to the left the head is turned as to the right");
            // Picture 17, view 4 with the eyes shut, is one of row 118's.
            const bool moved = LC_FIX(118) && view + shut == 17;
            check(norn.is_at(view, moved ? 2 : 0, moved ? 1 : 0),
                  "the head is joined where its picture needs it");
        }
    }
    norn.show(FacingDirection::south, 0, true);
    check(norn.picture() == 8, "the front view stays");
    norn.show(FacingDirection::west, 5, true);
    check(norn.picture() == 9, "the back view stays");

    HeadSizes other = kOldMaleHead;
    other[25].width += 4;
    Norn another(other);
    another.show(FacingDirection::west, 0, true);
    check(another.picture() == 4, "another head's views stay");
}

void check_shifted_pictures() {
    const bool fixed = LC_FIX(118);
    // The views 0 to 7 with the eyes shut.
    constexpr std::array<std::array<int, 2>, 8> kShut{
        {{2, 2}, {5, 5}, {3, 2}, {10, 5}, {6, 1}, {9, 5}, {2, 2}, {1, 5}}};
    Norn norn(kOldFemaleHead);
    for (int view = 0; view < 8; ++view) {
        const FacingDirection facing =
            view < 4 ? FacingDirection::east : FacingDirection::west;
        const std::size_t index = static_cast<std::size_t>(view);
        norn.show(facing, view % 4, true);
        check(norn.picture() == view && norn.is_at(view, 0, 0),
              "a head with open eyes stays");
        const world::WorldRect bounds = norn.skeleton.sprite_bounds;
        const int mouth_x = norn.skeleton.limb_chain_end_x[0];
        const int mouth_y = norn.skeleton.limb_chain_end_y[0];
        norn.show(facing, view % 4, false);
        check(norn.picture() == view + 13 &&
                  norn.is_at(view, fixed ? kShut[index][0] : 0,
                             fixed ? kShut[index][1] : 0),
              "a head with shut eyes stands where it does with open ones");
        check(norn.skeleton.limb_chain_end_x[0] == mouth_x &&
                  norn.skeleton.limb_chain_end_y[0] == mouth_y &&
                  norn.skeleton.sprite_bounds.min_x == bounds.min_x &&
                  norn.skeleton.sprite_bounds.max_x == bounds.max_x &&
                  norn.skeleton.sprite_bounds.min_y == bounds.min_y &&
                  norn.skeleton.sprite_bounds.max_y == bounds.max_y,
              "the mouth and the creature's bounds stay");
    }
    norn.show(FacingDirection::south, 0, true, 1);
    check(norn.picture() == 10 && norn.is_at(8, 0, 0), "the happy face stays");
    norn.show(FacingDirection::south, 0, true, 2);
    check(norn.picture() == 11 &&
              norn.is_at(8, fixed ? -3 : 0, fixed ? -1 : 0),
          "the sad face stands where the neutral one does");

    // Across the world's edge.
    norn.skeleton.down_foot_x = neck_x(3) + 4;
    norn.show(FacingDirection::east, 3, false);
    check(norn.head.world_x() == (fixed ? world::kWorldWidth - 6 : 4),
          "the head's place wraps round the world");

    HeadSizes other = kOldFemaleHead;
    other[0].height += 1;
    Norn another(other);
    another.show(FacingDirection::east, 3, false);
    check(another.picture() == 16 && another.is_at(3, 0, 0),
          "another head stays");
}

} // namespace

int main() {
    check_reversed_views();
    check_shifted_pictures();
    std::printf("head pictures: PASS\n");
}
