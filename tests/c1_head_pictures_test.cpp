// creatures/head_pictures: which picture of a norn's head is shown for a view
// (original-bugs.md row 117).  Needs no game files: the head here has only the
// sizes of the shipped one.
#include "common/compat.hpp"
#include "creatures/skeleton.hpp"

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

    void show(FacingDirection facing, int pose, bool eyes_open) {
        skeleton.facing_direction = facing;
        head.pose_frame_index = static_cast<std::uint8_t>(pose);
        skeleton.eyes_open = eyes_open;
        skeleton.recompute_body_part_layout();
    }
    int picture() const {
        return head.current_image_index() - head.image_index_base();
    }
    // Whether the head stands where the joints of a view put it.
    bool is_at(int view) const {
        return head.world_x() == kBodyX - neck_x(view) &&
               head.world_y() == kBodyY - neck_y(view);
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
            check(norn.picture() == pose + shut && norn.is_at(pose),
                  "the views to the right stay");
            const int view = fixed ? 7 - pose : pose + 4;
            norn.show(FacingDirection::west, pose, open);
            check(norn.picture() == view + shut,
                  "to the left the head is turned as to the right");
            check(norn.is_at(view),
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

} // namespace

int main() {
    check_reversed_views();
    std::printf("head pictures: PASS\n");
}
