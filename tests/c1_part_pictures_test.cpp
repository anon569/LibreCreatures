// creatures/part_pictures: which picture a part shows in a view (original-
// bugs.md row 117), where a head's picture is put (row 118) and the stray
// marks that are taken out of a picture (row 120).  And the area a creature
// draws again when its face is wider than its head (rows 118 and 121).
//
//   c1_part_pictures_test [<game folder>]
//
// Without an argument it needs no game files: the parts have only the sizes of
// the shipped ones.  With a game folder it looks for the place of every
// picture with the eyes shut in the shipped heads: laid over the one with the
// eyes open, it has the most pixels in common where row 118 puts it.  It also
// checks what rows 117 and 120 say of the shipped pictures.
#include "common/compat.hpp"
#include "creatures/part_pictures.hpp"
#include "creatures/skeleton.hpp"
#include "world/geometry.hpp"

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
// A005.spr and A405.spr, the baby Forest norns' heads.
const Sizes kBabyForestHead{
    {36, 34}, {36, 35}, {36, 33}, {40, 37}, {36, 34}, {36, 35}, {36, 33},
    {40, 37}, {40, 34}, {40, 34}, {40, 36}, {40, 33}, {40, 34}, {36, 34},
    {36, 35}, {36, 33}, {40, 37}, {36, 34}, {36, 35}, {36, 33}, {40, 37},
    {40, 34}, {40, 34}, {40, 36}, {40, 33}, {40, 34},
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

    void show(FacingDirection facing, int pose, bool eyes_open = true,
              int face = 0) {
        skeleton.facing_direction = facing;
        for (LimbPart* limb : {&head, &left_arm, &right_arm, &hand}) {
            limb->pose_frame_index = static_cast<std::uint8_t>(pose);
        }
        skeleton.eyes_open = eyes_open;
        skeleton.drive_threshold_state = static_cast<std::uint8_t>(face);
        skeleton.recompute_body_part_layout();
    }
    // A picture as a number in the part's own file.
    static int picture_of(const LimbPart& limb) {
        return limb.current_image_index() - limb.image_index_base();
    }
    // Whether the head stands this far from where a view's joints put it.
    bool head_is_at(int view, int shift_x, int shift_y) const {
        return head.world_x() == kBodyX - joint_x(view) - shift_x &&
               head.world_y() == kBodyY - joint_y(view) - shift_y;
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
            // Of the pictures 17 to 20 only 17 is one of row 118's.
            const bool moved = LC_FIX(118) && view + shut == 17;
            check(norn.head_is_at(view, moved ? 2 : 0, 0),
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

void check_shifted_heads() {
    const bool fixed = LC_FIX(118);
    // The views 0 to 7 with the eyes shut.
    constexpr std::array<std::array<int, 2>, 8> kShut{
        {{2, 2}, {5, 5}, {3, 2}, {10, 5}, {6, 1}, {9, 5}, {2, 2}, {1, 5}}};
    Creature norn(kOldFemaleHead);
    for (int view = 0; view < 8; ++view) {
        const FacingDirection facing =
            view < 4 ? FacingDirection::east : FacingDirection::west;
        const std::size_t index = static_cast<std::size_t>(view);
        norn.show(facing, view % 4);
        check(norn.picture_of(norn.head) == view && norn.head_is_at(view, 0, 0),
              "a head with open eyes stays");
        const world::WorldRect bounds = norn.skeleton.sprite_bounds;
        const int mouth_x = norn.skeleton.limb_chain_end_x[0];
        const int mouth_y = norn.skeleton.limb_chain_end_y[0];
        norn.show(facing, view % 4, false);
        check(norn.picture_of(norn.head) == view + 13 &&
                  norn.head_is_at(view, fixed ? kShut[index][0] : 0,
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
    check(norn.picture_of(norn.head) == 10 &&
              norn.head_is_at(8, fixed ? -1 : 0, fixed ? -1 : 0),
          "the happy face stands where the neutral one does");
    norn.show(FacingDirection::south, 0, true, 2);
    check(norn.picture_of(norn.head) == 11 &&
              norn.head_is_at(8, fixed ? -3 : 0, fixed ? -1 : 0),
          "the sad face stands where the neutral one does");

    // Across the world's edge.
    norn.skeleton.down_foot_x = joint_x(3) + 4;
    norn.show(FacingDirection::east, 3, false);
    check(norn.head.world_x() == (fixed ? world::kWorldWidth - 6 : 4),
          "the head's place wraps round the world");

    Sizes other = kOldFemaleHead;
    other[0].height += 1;
    Creature another(other);
    another.show(FacingDirection::east, 3, false);
    check(another.picture_of(another.head) == 16 &&
              another.head_is_at(3, 0, 0),
          "another head stays");

    // Two heads with the same sizes: the neck seen from behind is the male's
    // at 18 and the female's at 19.
    for (const int neck : {18, 19}) {
        Creature baby(kBabyForestHead);
        baby.head.attachment_table.anchor_a_x[9] =
            static_cast<std::uint8_t>(neck);
        const bool male = fixed && neck == 18;
        const bool female = fixed && neck == 19;
        baby.show(FacingDirection::west, 0, false);
        check(baby.head_is_at(4, female ? -1 : 0, 0), "the female's view 4");
        baby.show(FacingDirection::west, 1, false);
        check(baby.head_is_at(5, male ? -1 : 0, 0), "the male's view 5");
    }
}

class RedrawHost final : public SkeletonWorldHost,
                         public objects::ObjectSoundPlaybackHost {
public:
    void move_by(Skeleton& skeleton, int delta_x, int delta_y) override {
        skeleton.translate_by(delta_x, delta_y);
    }
    void queue_dirty_world_rect(const world::WorldRect& area) override {
        drawn.push_back(area);
    }
    world::ViewportBounds sound_viewport() const override { return {}; }
    bool sounds_muted() const override { return true; }
    sound::SoundManager& sound_manager() override { std::abort(); }
    bool debug_console_available() const override { return false; }
    void log_sound_event(LogEvent, sound::SoundId, int) override {}

    std::vector<world::WorldRect> drawn;
};

// The happy face is 100 pixels wide, all else of the head 40.
void check_wide_face() {
    const bool fixed = LC_FIX(118) || LC_FIX(121);
    Sizes sizes(26, {40, 40});
    sizes[10] = {100, 40};
    const int bounds_right = 40;  // from the creature's place on
    const int face_right = fixed ? 100 - joint_x(8) : bounds_right;
    Creature norn(sizes);
    norn.skeleton.set_movement_bounds({0, 0, 8000, 1200});
    norn.show(FacingDirection::south, 0);
    RedrawHost host;
    const auto right_edge = [&](int face, int x) {
        norn.skeleton.drive_threshold_state = static_cast<std::uint8_t>(face);
        host.drawn.clear();
        norn.skeleton.set_down_foot_position_and_invalidate_bounds(
            x, kBodyY, host, host);
        check(host.drawn.size() == 2, "where it was and where it is");
        return std::array<int, 2>{host.drawn[0].max_x, host.drawn[1].max_x};
    };
    using Edges = std::array<int, 2>;
    const int x = kBodyX;
    check(right_edge(0, x) == Edges{x + bounds_right, x + bounds_right},
          "the head is inside the bounds");
    check(right_edge(1, x) == Edges{x + bounds_right, x + face_right},
          "the wide face is drawn whole");
    check(norn.skeleton.sprite_bounds.max_x == x + bounds_right,
          "the bounds stay those of the view");
    check(right_edge(1, x + 500) == Edges{x + face_right,
                                          x + 500 + face_right},
          "and gone from where it was");
    check(right_edge(0, x + 500) == Edges{x + 500 + face_right,
                                          x + 500 + bounds_right},
          "nothing of it stays when the face changes");

    // A step draws both places in one piece.
    norn.show(FacingDirection::south, 0, true, 1);
    const int left = norn.skeleton.sprite_bounds.min_x;
    for (const int step : {-5, 5}) {
        host.drawn.clear();
        norn.skeleton.update_and_invalidate_bounds(step, 0, host);
        check(host.drawn.size() == 1 && host.drawn[0].min_x == left - 5 &&
                  host.drawn[0].max_x == x + 500 + face_right,
              "a step to the side");
    }
}

// A picture that is not the shipped one but has its hash, thanks to the last
// five pixels.  All of it is drawn.  One has pixels of the sheet, in turns
// white and magenta.
struct MarkedPicture {
    int width;
    int height;
    std::array<std::uint8_t, 5> last;
    std::vector<std::array<int, 4>> marks = {};
    std::vector<std::array<int, 2>> sheet = {};
};

std::vector<std::uint8_t> pixels_of(const MarkedPicture& marked) {
    std::vector<std::uint8_t> pixels(
        static_cast<std::size_t>(marked.width * marked.height), 7);
    std::copy(
        marked.last.begin(), marked.last.end(),
        pixels.end() - static_cast<std::ptrdiff_t>(marked.last.size()));
    for (std::size_t number = 0; number < marked.sheet.size(); ++number) {
        const auto& [x, y] = marked.sheet[number];
        pixels[static_cast<std::size_t>(y * marked.width + x)] =
            number % 2 == 0 ? 255 : 151;
    }
    return pixels;
}

void check_stray_marks() {
    // In place of E004.spr 8, of D011.spr 3, of L402.spr 7 and of A062.spr 12.
    const std::vector<MarkedPicture> all{
        {16, 6, {8, 116, 229, 22, 194}, {{0, 0, 1, 6}}},
        {36, 28, {8, 66, 225, 100, 70}, {{8, 23, 9, 1}, {20, 23, 3, 1}}},
        {20, 24, {124, 208, 1, 125, 215}, {{15, 20, 1, 1}, {14, 21, 2, 1}}},
        {44, 10, {121, 119, 149, 172, 255}, {{42, 8, 1, 1}},
         {{0, 0}, {22, 3}, {43, 8}, {6, 9}, {43, 9}}},
    };
    for (const MarkedPicture& marked : all) {
        std::vector<std::uint8_t> pixels = pixels_of(marked);
        std::vector<std::uint8_t> clean = pixels;
        for (const auto& [x, y] : marked.sheet) {
            clean[static_cast<std::size_t>(y * marked.width + x)] = 0;
        }
        for (const auto& [left, top, width, height] : marked.marks) {
            for (int y = top; y < top + height; ++y) {
                for (int x = left; x < left + width; ++x) {
                    clean[static_cast<std::size_t>(y * marked.width + x)] = 0;
                }
            }
        }
        std::vector<std::uint8_t> other = pixels;
        ++other[1];
        const std::vector<std::uint8_t> other_before = other;
        clear_stray_marks(other.data(), marked.width, marked.height);
        check(other == other_before, "a picture not listed is left alone");
        std::vector<std::uint8_t> turned = pixels;
        clear_stray_marks(turned.data(), marked.height, marked.width);
        check(turned == pixels, "the sizes count too");
        clear_stray_marks(pixels.data(), marked.width, marked.height);
        check(pixels == clean, "the marks are made transparent");
    }
    clear_stray_marks(nullptr, 16, 6);

    // Two that have the hash of I011.spr 8, but its mark would be beside the
    // one and below the other.
    for (const MarkedPicture& small :
         {MarkedPicture{2, 8, {76, 174, 3, 76, 195}},
          MarkedPicture{8, 2, {179, 233, 3, 140, 185}}}) {
        std::vector<std::uint8_t> pixels = pixels_of(small);
        pixels.resize(100, 7);
        const std::vector<std::uint8_t> before = pixels;
        clear_stray_marks(pixels.data(), small.width, small.height);
        check(pixels == before, "a mark has to be inside of the picture");
    }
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

// Whether a file has the pictures of a body part.
bool is_part_file(const std::string& name) {
    return name.size() == 8 && name[0] >= 'A' && name[0] <= 'L' &&
           std::isdigit(static_cast<unsigned char>(name[1])) &&
           name.substr(4) == ".SPR";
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

// The pixels that are the same when `shut` lies this far beside `open`.
int pixels_in_common(const Picture& open, const Picture& shut, int x, int y) {
    int count = 0;
    for (int row = 0; row < open.size.height; ++row) {
        for (int column = 0; column < open.size.width; ++column) {
            const std::uint8_t pixel = open.at(column, row);
            count += pixel != 0 && pixel == shut.at(column + x, row + y);
        }
    }
    return count;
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

void check_shut_eyes(const Files& images) {
    int pairs = 0;
    int elsewhere = 0;
    for (const auto& [name, path] : images) {
        if (name.size() != 8 || name[0] != 'A' || name.substr(4) != ".SPR" ||
            !std::isdigit(static_cast<unsigned char>(name[1]))) {
            continue;
        }
        const std::vector<Picture> pictures = read_pictures(path);
        check(pictures.size() >= 26, name + " has the pictures of a head");
        Sizes sizes;
        for (std::size_t picture = 0; picture < 26; ++picture) {
            sizes.push_back(pictures[picture].size);
        }
        Creature creature(sizes);
        creature.head.attachment_table.anchor_a_x[9] =
            name.substr(0, 4) == "A005" ? 18 : 19;
        for (std::uint8_t open = 0; open < 13; ++open) {
            const std::uint8_t shut = static_cast<std::uint8_t>(open + 13);
            const HeadPictureShift from =
                head_picture_shift(creature.head, open);
            const HeadPictureShift to = head_picture_shift(creature.head, shut);
            const int here =
                pixels_in_common(pictures[open], pictures[shut],
                                 to.x - from.x, to.y - from.y);
            bool best = true;
            for (int y = -12; y <= 12 && best; ++y) {
                for (int x = -12; x <= 12 && best; ++x) {
                    best = pixels_in_common(pictures[open], pictures[shut], x,
                                            y) <= here;
                }
            }
            ++pairs;
            elsewhere += !best;
            // Three of the eight that lie between two whole pixels have more
            // in common with the one on the other side.
            check(best || name == "A020.SPR" || name == "A060.SPR",
                  name + " picture " + std::to_string(shut) + " is in place");
        }
    }
    check(pairs > 0 && elsewhere <= 3, "shut eyes are where the open ones are");
    std::printf("shut eyes: %d pictures, %d fit better at the next pixel\n",
                pairs, elsewhere);
}

Picture cleared(Picture picture) {
    clear_stray_marks(reinterpret_cast<std::uint8_t*>(picture.pixels.data()),
                      picture.size.width, picture.size.height);
    return picture;
}

// The pixels beside the pictures of heads touch nothing of the drawing, and the
// same view has none there when the eyes are open or shut.
void check_marked_heads(const Files& images) {
    struct Twin {
        const char* name;
        std::size_t picture;
        std::size_t other;
    };
    for (const Twin& twin : {Twin{"A061.SPR", 14, 1}, Twin{"A061.SPR", 18, 5},
                             Twin{"A500.SPR", 2, 15}}) {
        const std::vector<Picture> head = read_pictures(images.at(twin.name));
        const Picture& before = head[twin.picture];
        const Picture after = cleared(before);
        for (int y = 0; y < before.size.height; ++y) {
            for (int x = 0; x < before.size.width; ++x) {
                if (after.at(x, y) == before.at(x, y)) {
                    continue;
                }
                int drawn = 0;
                for (int by = y - 1; by <= y + 1; ++by) {
                    for (int bx = x - 1; bx <= x + 1; ++bx) {
                        drawn += before.at(bx, by) != 0;
                    }
                }
                check(drawn == 1 && head[twin.other].at(x, y) == 0,
                      std::string(twin.name) + " loses a pixel that is alone");
            }
        }
    }
    const std::vector<Picture> grendel = read_pictures(images.at("A500.SPR"));
    const Picture open = drawing_of(cleared(grendel[2]));
    const Picture shut = drawing_of(grendel[15]);
    check(open.size.width == shut.size.width &&
              open.size.height == shut.size.height &&
              std::equal(open.pixels.begin(), open.pixels.end(),
                         shut.pixels.begin(),
                         [](char one, char other) {
                             return (one != 0) == (other != 0);
                         }),
          "A500 has the same outline with the eyes open and shut");
}

// Without their marks these pictures of limbs are the mirror images of the same
// view of the other limb of the pair to the other side.  One is from the front
// and has none, but the male's is the same.  The marks of the Purple Mountain
// Norns are pink, those of the Horse Norns green, and no other picture of the
// breed but the heads has that colour.
void check_marked_limbs(const Files& images,
                        const std::map<std::string, int>& marked) {
    for (const auto& [picture, pixels] : marked) {
        const std::string name = picture.substr(0, 4);
        const std::size_t number = static_cast<std::size_t>(picture[5] - '0');
        std::string other = name;
        std::size_t other_number = number ^ 4;
        if (number == 8) {
            other[1] = '0';
            other_number = 8;
        } else {
            other[0] = "FGHCDEKLIJ"[name[0] - 'C'];
        }
        const Picture one = drawing_of(
            cleared(read_pictures(images.at(name + ".SPR"))[number]));
        const Picture twin = drawing_of(
            cleared(read_pictures(images.at(other + ".SPR"))[other_number]));
        check(number == 8 ? one.size.width == twin.size.width &&
                                one.pixels == twin.pixels
                          : is_mirrored(one, twin, false),
              picture + " looks like " + other);
    }
    for (const auto& [name, path] : images) {
        if (!is_part_file(name) || name[0] == 'A' ||
            (name[3] != '2' && name[3] != '4')) {
            continue;
        }
        const char colour = static_cast<char>(name[3] == '2' ? 81 : 153);
        for (const Picture& picture : read_pictures(path)) {
            check(cleared(picture).pixels.find(colour) == std::string::npos,
                  name + " has none of the marks' colour left");
        }
    }
}

// Where the upper left corner of one picture lies on the other when the two
// have the most pixels in common.
std::pair<int, int> best_place(const Picture& one, const Picture& other) {
    std::pair<int, int> place;
    int most = -1;
    for (int y = -8; y <= 8; ++y) {
        for (int x = -8; x <= 8; ++x) {
            const int count = pixels_in_common(one, other, x, y);
            if (count > most) {
                most = count;
                place = {x, y};
            }
        }
    }
    return place;
}

// Whether a pixel of a drawing touches the outside at a corner only.
bool is_in_notch(const Picture& picture, int x, int y) {
    return picture.at(x - 1, y) != 0 && picture.at(x + 1, y) != 0 &&
           picture.at(x, y - 1) != 0 && picture.at(x, y + 1) != 0 &&
           (picture.at(x - 1, y - 1) == 0 || picture.at(x + 1, y - 1) == 0 ||
            picture.at(x - 1, y + 1) == 0 || picture.at(x + 1, y + 1) == 0);
}

// What row 120 takes out of the heads of the Horse Norns, which keep some of
// the sheet they were drawn on.
void check_sheet_files(const Files& images,
                       const std::map<std::string, int>& found) {
    const std::map<std::string, std::pair<int, int>> heads{
        {"A022", {26, 52}},
        {"A062", {26, 52}},
        {"A422", {10, 16}},
        {"A462", {10, 17}}};
    std::map<std::string, std::vector<Picture>> pictures;
    for (const auto& [name, expected] : heads) {
        pictures[name] = read_pictures(images.at(name + ".SPR"));
        int marked = 0;
        int pixels = 0;
        for (std::size_t number = 0; number < pictures[name].size();
             ++number) {
            const auto at = found.find(name + " " + std::to_string(number));
            marked += at != found.end();
            pixels += at != found.end() ? at->second : 0;
        }
        check(marked == expected.first && pixels == expected.second,
              name + " loses the pixels of the sheet");
    }

    // The heads of the grown and the senile norns are the same drawings.  In
    // the notches where the one shows the white sheet, the other shows the
    // magenta one.  A white pixel of the grown female stays where the senile
    // one has a shade of her hair.
    struct Pair {
        std::string grown;
        std::string senile;
        int cleared;
        int kept;
    };
    for (const Pair& pair :
         {Pair{"A022", "A062", 50, 0}, Pair{"A422", "A462", 8, 17}}) {
        int white_cleared = 0;
        int white_kept = 0;
        for (std::size_t number = 0; number < 26; ++number) {
            const Picture& grown = pictures[pair.grown][number];
            const Picture& senile = pictures[pair.senile][number];
            const Picture after = cleared(grown);
            const auto [left, top] = best_place(grown, senile);
            for (int y = 0; y < grown.size.height; ++y) {
                for (int x = 0; x < grown.size.width; ++x) {
                    if (grown.at(x, y) != 255) {
                        continue;
                    }
                    const std::uint8_t other = senile.at(x + left, y + top);
                    if (after.at(x, y) == 0) {
                        ++white_cleared;
                        check(other == 151 && is_in_notch(grown, x, y),
                              pair.senile + " shows the sheet there, too");
                    } else {
                        ++white_kept;
                        check(other != 151 && other != 0,
                              pair.senile + " has a pixel of the drawing");
                    }
                }
            }
        }
        check(white_cleared == pair.cleared && white_kept == pair.kept,
              pair.grown + " has so many white pixels");
    }

    // The single pixels, and the magenta ones that are not in a notch, are
    // missing from another picture of the same drawing: the neutral face, or
    // the male's head from behind, whose ears are the females', too.
    struct Twin {
        const char* name;
        std::size_t picture;
        const char* other_name;
        std::size_t other;
    };
    for (const Twin& twin :
         {Twin{"A022", 11, "A022", 8}, Twin{"A062", 11, "A062", 8},
          Twin{"A062", 12, "A062", 8}, Twin{"A422", 9, "A022", 9},
          Twin{"A462", 9, "A022", 9}, Twin{"A462", 23, "A462", 8}}) {
        const Picture& before = pictures[twin.name][twin.picture];
        const Picture after = cleared(before);
        const Picture other = cleared(pictures[twin.other_name][twin.other]);
        for (int y = 0; y < before.size.height; ++y) {
            for (int x = 0; x < before.size.width; ++x) {
                check(after.at(x, y) == before.at(x, y) || other.at(x, y) == 0,
                      std::string(twin.name) + " " +
                          std::to_string(twin.picture) + " loses what " +
                          twin.other_name + " " + std::to_string(twin.other) +
                          " does not have");
            }
        }
    }
}

// The marks touch no picture but the 102.  On the bodies and the limbs they are
// in one of the colours of the frame, pink or green.
void check_marked_files(const Files& images) {
    std::map<std::string, int> found;
    for (const auto& [name, path] : images) {
        if (!is_part_file(name)) {
            continue;
        }
        const std::vector<Picture> pictures = read_pictures(path);
        for (std::size_t number = 0; number < pictures.size(); ++number) {
            const std::string& before = pictures[number].pixels;
            const std::string after = cleared(pictures[number]).pixels;
            for (std::size_t at = 0; at < before.size(); ++at) {
                if (after[at] == before[at]) {
                    continue;
                }
                const int colour = static_cast<std::uint8_t>(before[at]);
                check(after[at] == 0 && (name[0] == 'A' || colour == 48 ||
                                         colour == 144 || colour == 151 ||
                                         colour == 81 || colour == 153),
                      name + " loses only the marks");
                ++found[name.substr(0, 4) + " " + std::to_string(number)];
            }
        }
    }
    std::map<std::string, int> marked{
        {"A061 14", 1}, {"A061 18", 1}, {"A500 2", 1},  {"C011 9", 1},
        {"D011 3", 12}, {"E004 8", 6},  {"F011 9", 3},  {"G011 7", 12},
        {"G011 9", 3},  {"I011 8", 2},  {"I400 0", 1},  {"J011 4", 19},
        {"L011 0", 19}};
    const std::map<std::string, int> marked_limbs{
        {"D402 0", 3}, {"D412 4", 3}, {"G402 2", 3}, {"I004 5", 1},
        {"J002 6", 1}, {"J402 6", 1}, {"J414 4", 2}, {"J414 6", 4},
        {"J464 4", 2}, {"J464 6", 4}, {"K004 1", 1}, {"L402 7", 3},
        {"L402 8", 1}, {"L414 0", 2}, {"L414 2", 4}, {"L464 0", 2},
        {"L464 2", 4}};
    check_marked_heads(images);
    check_marked_limbs(images, marked_limbs);
    check_sheet_files(images, found);
    marked.insert(marked_limbs.begin(), marked_limbs.end());
    check(found.size() == marked.size() + 72 &&
              std::includes(found.begin(), found.end(), marked.begin(),
                            marked.end()),
          "the marks of 102 pictures go");
}

} // namespace

int main(int argc, char** argv) {
    check_reversed_head();
    check_arm_from_behind();
    check_exchanged_hand();
    check_shifted_heads();
    check_wide_face();
    check_stray_marks();
    if (argc > 1) {
        const Files images =
            files_in(std::filesystem::path(argv[1]) / "Images");
        check_misplaced_files(images);
        check_shut_eyes(images);
        check_marked_files(images);
    }
    std::printf("part pictures: PASS\n");
}
