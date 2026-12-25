// creatures/part_pictures: which picture a part shows in a view (original-
// bugs.md row 117).
//
//   c1_part_pictures_test [<game folder>]
//
// Without an argument it needs no game files: the parts have only the sizes of
// the shipped ones.  With a game folder it checks what row 117 says of the
// shipped pictures.
#include "common/compat.hpp"
#include "creatures/part_pictures.hpp"
#include "creatures/skeleton.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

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
using Sizes = std::vector<Size>;

// The heads of the old Banana norns, A060.spr and A460.spr.
const Sizes kOldMaleHead{
    {72, 62}, {76, 62}, {60, 63}, {60, 62}, {60, 62}, {60, 63}, {76, 62},
    {72, 63}, {92, 52}, {92, 49}, {92, 52}, {92, 52}, {92, 52}, {72, 62},
    {72, 62}, {60, 63}, {60, 62}, {64, 63}, {60, 63}, {76, 62}, {72, 63},
    {92, 52}, {92, 49}, {92, 52}, {92, 52}, {92, 52},
};
const Sizes kOldFemaleHead{
    {60, 49}, {56, 47}, {56, 46}, {52, 56}, {60, 49}, {56, 46}, {56, 46},
    {52, 56}, {88, 50}, {88, 50}, {88, 50}, {88, 50}, {88, 50}, {68, 52},
    {72, 58}, {60, 54}, {64, 63}, {68, 52}, {72, 58}, {60, 54}, {64, 63},
    {88, 50}, {88, 50}, {88, 50}, {88, 50}, {88, 50},
};
// The upper arms of the baby male Banana norn, I000.spr and K000.spr.
const Sizes kBabyLeftArm{{12, 12}, {12, 15}, {16, 12}, {12, 13}, {16, 14},
                         {12, 15}, {16, 14}, {16, 15}, {12, 14}, {12, 17}};
const Sizes kBabyRightArm{{16, 15}, {12, 16}, {16, 15}, {16, 16}, {12, 12},
                          {12, 16}, {16, 13}, {16, 14}, {12, 15}, {16, 18}};
// The male grendel's right hand, L100.spr.
const Sizes kGrendelHand{{20, 34}, {20, 31}, {32, 24}, {32, 24}, {12, 29},
                         {16, 27}, {28, 20}, {28, 19}, {16, 32}, {20, 33}};

constexpr int kBodyX = 400;
constexpr int kBodyY = 300;

// The upper joint of a part's picture; the lower one is at 0, 0.
int joint_x(int picture) { return 20 + picture; }
int joint_y(int picture) { return 40 + picture; }

// A body with a head, an upper left arm and a right arm with its hand.
struct Creature {
    explicit Creature(const Sizes& head_sizes,
                      const Sizes& left_arm_sizes = Sizes(10, {12, 12}),
                      const Sizes& right_arm_sizes = Sizes(10, {12, 12}),
                      const Sizes& hand_sizes = Sizes(10, {12, 12})) {
        const Sizes body_sizes(10, {40, 60});
        const std::array<const Sizes*, 5> all{&body_sizes, &head_sizes,
                                              &left_arm_sizes,
                                              &right_arm_sizes, &hand_sizes};
        for (const Sizes* sizes : all) {
            gallery.image_count += static_cast<std::uint32_t>(sizes->size());
        }
        gallery.images =
            std::make_unique<display::Image[]>(gallery.image_count);
        skeleton.body = std::make_unique<Body>();
        const std::array<BodyPart*, 5> parts{skeleton.body.get(), &head,
                                             &left_arm, &right_arm, &hand};
        std::uint32_t image = 0;
        for (std::size_t part = 0; part < parts.size(); ++part) {
            parts[part]->configure_render_state(
                &gallery, static_cast<std::uint8_t>(image), 0);
            for (const Size& size : *all[part]) {
                gallery.images[image++].configure(&gallery, size.width,
                                                  size.height, 0);
            }
        }
        for (LimbPart* limb : {&head, &left_arm, &right_arm, &hand}) {
            for (std::size_t view = 0; view < kAttachmentViewCount; ++view) {
                const int number = static_cast<int>(view);
                limb->attachment_table.anchor_a_x[view] =
                    static_cast<std::uint8_t>(joint_x(number));
                limb->attachment_table.anchor_a_y[view] =
                    static_cast<std::uint8_t>(joint_y(number));
            }
        }
        right_arm.next_in_chain = &hand;
        skeleton.limb_chain_heads[0] = &head;
        skeleton.limb_chain_heads[3] = &left_arm;
        skeleton.limb_chain_heads[4] = &right_arm;
        skeleton.down_foot_x = kBodyX;
        skeleton.down_foot_y = kBodyY;
    }
    ~Creature() { skeleton.limb_chain_heads.fill(nullptr); }

    void show(FacingDirection facing, int pose, bool eyes_open = true) {
        skeleton.facing_direction = facing;
        for (LimbPart* limb : {&head, &left_arm, &right_arm, &hand}) {
            limb->pose_frame_index = static_cast<std::uint8_t>(pose);
        }
        skeleton.eyes_open = eyes_open;
        skeleton.recompute_body_part_layout();
    }
    // A picture as a number in the part's own file.
    static int picture_of(const LimbPart& limb) {
        return limb.current_image_index() - limb.image_index_base();
    }
    // Whether the head stands where a view's joints put it.
    bool head_is_at(int view) const {
        return head.world_x() == kBodyX - joint_x(view) &&
               head.world_y() == kBodyY - joint_y(view);
    }

    display::Gallery gallery;
    Skeleton skeleton;
    LimbPart head;
    LimbPart left_arm;
    LimbPart right_arm;
    LimbPart hand;
};

void check_reversed_head() {
    const bool fixed = LC_FIX(117);
    Creature norn(kOldMaleHead);
    for (int pose = 0; pose < 4; ++pose) {
        for (const bool open : {true, false}) {
            const int shut = open ? 0 : 13;
            norn.show(FacingDirection::east, pose, open);
            check(norn.picture_of(norn.head) == pose + shut,
                  "the views to the right stay");
            norn.show(FacingDirection::west, pose, open);
            const int view = fixed ? 7 - pose : pose + 4;
            check(norn.picture_of(norn.head) == view + shut,
                  "to the left the head is turned as to the right");
            check(norn.head_is_at(view),
                  "the head is joined where its picture needs it");
        }
    }
    norn.show(FacingDirection::south, 0);
    check(norn.picture_of(norn.head) == 8, "the front view stays");
    norn.show(FacingDirection::west, 5);
    check(norn.picture_of(norn.head) == 9, "the back view stays");

    Sizes other = kOldMaleHead;
    other[25].width += 4;
    Creature another(other);
    another.show(FacingDirection::west, 0);
    check(another.picture_of(another.head) == 4, "another head's views stay");
}

void check_arm_from_behind() {
    const bool fixed = LC_FIX(117);
    const auto shown = [](Creature& creature) {
        return creature.left_arm.current_image_index();
    };
    Creature norn(kOldFemaleHead, kBabyLeftArm, kBabyRightArm);
    const int left = norn.left_arm.image_index_base();
    const int right = norn.right_arm.image_index_base();
    norn.show(FacingDirection::north, 0);
    check(shown(norn) == (fixed ? right + 8 : left + 9),
          "from behind the left arm is not the right one");
    check(norn.left_arm.world_x() == kBodyX - joint_x(9) &&
              norn.left_arm.world_y() == kBodyY - joint_y(9),
          "the arm keeps the joints of its own table");
    check(norn.picture_of(norn.right_arm) == 9, "the right arm stays");
    norn.show(FacingDirection::south, 0);
    check(shown(norn) == left + 8, "from the front the left arm stays");

    Creature other(kOldFemaleHead, kBabyLeftArm);
    other.show(FacingDirection::north, 0);
    check(shown(other) == other.left_arm.image_index_base() + 9,
          "an arm beside another right arm stays");
}

void check_exchanged_hand() {
    const bool fixed = LC_FIX(117);
    Creature grendel(kOldFemaleHead, kBabyLeftArm, kBabyRightArm,
                     kGrendelHand);
    for (const auto& [facing, view] :
         {std::pair{FacingDirection::south, 8},
          std::pair{FacingDirection::north, 9}}) {
        grendel.show(facing, 0);
        const int picture = fixed ? 17 - view : view;
        check(grendel.picture_of(grendel.hand) == picture,
              "the hand's front and back are exchanged");
        check(grendel.hand.world_x() ==
                      grendel.right_arm.world_x() - joint_x(picture) &&
                  grendel.hand.world_y() ==
                      grendel.right_arm.world_y() - joint_y(picture),
              "the hand is joined where its picture needs it");
    }
    grendel.show(FacingDirection::west, 1);
    check(grendel.picture_of(grendel.hand) == 5, "the hand's side views stay");
}

// The files of a folder by their names in capital letters.
using Files = std::map<std::string, std::filesystem::path>;

Files files_in(const std::filesystem::path& folder) {
    Files files;
    for (const auto& entry : std::filesystem::directory_iterator(folder)) {
        std::string name = entry.path().filename().string();
        for (char& c : name) {
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        }
        files[name] = entry.path();
    }
    return files;
}

struct Picture {
    Size size;
    std::string pixels;

    std::uint8_t at(int x, int y) const {
        return x < 0 || y < 0 || x >= size.width || y >= size.height
                   ? 0
                   : static_cast<std::uint8_t>(
                         pixels[static_cast<std::size_t>(y * size.width + x)]);
    }
};

std::vector<Picture> read_pictures(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    const std::string bytes(std::istreambuf_iterator<char>(in), {});
    const auto word = [&](std::size_t at) {
        return static_cast<std::uint8_t>(bytes.at(at)) |
               (static_cast<std::uint8_t>(bytes.at(at + 1)) << 8);
    };
    std::vector<Picture> pictures(static_cast<std::size_t>(word(0)));
    for (std::size_t picture = 0; picture < pictures.size(); ++picture) {
        const std::size_t record = 2 + picture * 8;
        const Size size{word(record + 4), word(record + 6)};
        const std::size_t first = static_cast<std::size_t>(word(record)) |
                                  static_cast<std::size_t>(word(record + 2))
                                      << 16;
        pictures[picture] = {
            size, bytes.substr(first, static_cast<std::size_t>(size.width) *
                                          static_cast<std::size_t>(
                                              size.height))};
    }
    return pictures;
}

// The drawing without the empty border of its picture.
Picture drawing_of(const Picture& picture) {
    int left = picture.size.width;
    int top = picture.size.height;
    int right = -1;
    int bottom = -1;
    for (int y = 0; y < picture.size.height; ++y) {
        for (int x = 0; x < picture.size.width; ++x) {
            if (picture.at(x, y) != 0) {
                left = std::min(left, x);
                top = std::min(top, y);
                right = std::max(right, x);
                bottom = std::max(bottom, y);
            }
        }
    }
    Picture drawing{{right - left + 1, bottom - top + 1}, {}};
    for (int y = top; y <= bottom; ++y) {
        for (int x = left; x <= right; ++x) {
            drawing.pixels += static_cast<char>(picture.at(x, y));
        }
    }
    return drawing;
}

// Whether `right` is the mirror image of `left`, in its outline or altogether.
bool is_mirrored(const Picture& left, const Picture& right,
                 bool outline_only) {
    if (left.size.width != right.size.width ||
        left.size.height != right.size.height) {
        return false;
    }
    for (int y = 0; y < left.size.height; ++y) {
        for (int x = 0; x < left.size.width; ++x) {
            const std::uint8_t one = left.at(x, y);
            const std::uint8_t other = right.at(right.size.width - 1 - x, y);
            if (outline_only ? (one != 0) != (other != 0) : one != other) {
                return false;
            }
        }
    }
    return true;
}

void check_misplaced_files(const Files& images) {
    const auto drawings = [&](const char* name) {
        std::vector<Picture> pictures = read_pictures(images.at(name));
        for (Picture& picture : pictures) {
            picture = drawing_of(picture);
        }
        return pictures;
    };
    const std::vector<Picture> head = drawings("A060.SPR");
    for (std::size_t view = 0; view < 4; ++view) {
        check(is_mirrored(head[view], head[7 - view], false),
              "A060's views to the left are in reverse order");
    }
    const std::vector<Picture> left_arm = drawings("I000.SPR");
    const std::vector<Picture> right_arm = drawings("K000.SPR");
    check(left_arm[9].pixels == right_arm[9].pixels,
          "I000's picture from behind is K000's");
    check(is_mirrored(right_arm[8], right_arm[9], true),
          "K000's picture from the front has the left arm's outline");
    const std::vector<Picture> left_hand = drawings("J100.SPR");
    const std::vector<Picture> right_hand = drawings("L100.SPR");
    check(right_hand[9].size.width == left_hand[8].size.width &&
              right_hand[9].size.height == left_hand[8].size.height &&
              right_hand[8].size.width != left_hand[8].size.width,
          "L100's picture from the front is the one from behind");
}

} // namespace

int main(int argc, char** argv) {
    check_reversed_head();
    check_arm_from_behind();
    check_exchanged_hand();
    if (argc > 1) {
        const Files images =
            files_in(std::filesystem::path(argv[1]) / "Images");
        check_misplaced_files(images);
    }
    std::printf("part pictures: PASS\n");
}
