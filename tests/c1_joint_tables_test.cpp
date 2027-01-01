// creatures/joint_tables: row 116's corrections to the joints of the shipped
// norns and grendels.
//
//   c1_joint_tables_test [<game folder> [<file to write the tables to>]]
//
// Without an argument it needs no game files.  With a game folder it builds
// the bodies of all the shipped norns and grendels at every life stage from
// the real files.  The same drawing is used by many of them, recoloured, cut
// differently or mirrored.  So its joints must be at the same places wherever
// it is used, and two drawings that are joined, such as a shin and a foot,
// must lie to each other in the same way wherever they meet.  Parts that were
// cut out of one drawing must lie pixel on pixel where both show it, and seen
// from the front and from behind both soles must be at the same height.  It
// also checks that a face wider than the creature's bounds is drawn anew whole
// (rows 118 and 121).
#include "common/compat.hpp"
#include "creatures/joint_tables.hpp"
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
#include <set>
#include <string>
#include <tuple>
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

using Joints = std::vector<std::array<int, 2>>;

Joints joints_of(const LimbAttachmentTable& table, std::size_t view) {
    return {{table.anchor_a_x[view], table.anchor_a_y[view]},
            {table.anchor_b_x[view], table.anchor_b_y[view]}};
}

Joints joints_of(const BodyAttachmentTable& table, std::size_t view) {
    Joints joints;
    for (std::size_t chain = 0; chain < kLimbChainCount; ++chain) {
        joints.push_back(
            {table.join_x[chain][view], table.join_y[chain][view]});
    }
    return joints;
}

// The shipped tables are not here.  A row knows its table by a hash that runs
// backwards too, so a made-up one passes for it when the last of its pictures
// has the right height.
template <typename Table>
JointPictureSizes pictures_for(std::uint32_t row, const Table& table) {
    constexpr std::uint32_t kPrime = 0x01000193;
    constexpr std::uint32_t kInverse = 0x359c449b;  // of the prime
    static_assert(kPrime * kInverse == 1);
    JointPictureSizes pictures{};
    std::uint32_t hash = 0x811c9dc5;
    for (std::size_t view = 0; view < kAttachmentViewCount; ++view) {
        for (const std::array<int, 2>& joint : joints_of(table, view)) {
            for (const int number : joint) {
                hash = (hash ^ static_cast<std::uint32_t>(number)) * kPrime;
            }
        }
    }
    for (std::size_t number = 0; number < 2 * pictures.size() - 1; ++number) {
        hash *= kPrime;  // the other sizes are 0
    }
    pictures.back().height = static_cast<int>(hash ^ (row * kInverse));
    return pictures;
}

void check_a_limb() {
    // H414.ATT, a right foot: all joints are 1 pixel short both ways, and the
    // ankle in the views 2 and 3 and the toes in the views 4, 7 and 8 are
    // elsewhere besides.
    constexpr std::uint32_t kRow = 0x64b49c29;
    LimbAttachmentTable shipped{};
    for (std::size_t view = 0; view < kAttachmentViewCount; ++view) {
        shipped.anchor_a_x[view] = static_cast<std::uint8_t>(10 + view);
        shipped.anchor_a_y[view] = 3;
        shipped.anchor_b_x[view] = static_cast<std::uint8_t>(30 - view);
        shipped.anchor_b_y[view] = 20;
    }
    const JointPictureSizes pictures = pictures_for(kRow, shipped);
    LimbAttachmentTable table = shipped;
    correct_shipped_joints(pictures, table);
    for (std::size_t view = 0; view < kAttachmentViewCount; ++view) {
        const int x = static_cast<int>(view);
        Joints expected{{11 + x, 4}, {31 - x, 21}};
        if (view == 2) {
            expected[0] = {14, 3};
        } else if (view == 3) {
            expected[0] = {16, 3};
        } else if (view == 4) {
            expected[1] = {27, 22};
        } else if (view == 7) {
            expected[1] = {23, 21};
        } else if (view == 8) {
            expected[1] = {24, 22};
        }
        check(joints_of(table, view) == expected, "a limb's joints move");
    }
    const LimbAttachmentTable corrected = table;
    correct_shipped_joints(pictures, table);
    check(table.anchor_b_x == corrected.anchor_b_x &&
              table.anchor_b_y == corrected.anchor_b_y,
          "a second pass changes nothing");

    LimbAttachmentTable edited = shipped;
    edited.anchor_a_y[5] = 4;
    correct_shipped_joints(pictures, edited);
    check(joints_of(edited, 0) == joints_of(shipped, 0),
          "a table that was edited stays");
    JointPictureSizes replaced = pictures;
    replaced[3].width = 1;
    table = shipped;
    correct_shipped_joints(replaced, table);
    check(joints_of(table, 0) == joints_of(shipped, 0),
          "the table of a replaced picture stays");
}

void check_a_body() {
    // B424.ATT: in view 2 all joints are 1 pixel short both ways, in view 9 the
    // neck is too, the shoulders are to the side only, but the hips are 5 pixels
    // too low.
    constexpr std::uint32_t kRow = 0x464301e0;
    BodyAttachmentTable shipped{};
    for (auto& chain : shipped.join_x) {
        chain.fill(20);
    }
    for (auto& chain : shipped.join_y) {
        chain.fill(30);
    }
    BodyAttachmentTable table = shipped;
    correct_shipped_joints(pictures_for(kRow, shipped), table);
    check(joints_of(table, 2) == Joints{{21, 31}, {21, 31}, {21, 31},
                                        {21, 31}, {21, 31}, {20, 30}},
          "a whole view moves, but for the tail");
    check(joints_of(table, 9) == Joints{{21, 31}, {23, 25}, {19, 25},
                                        {22, 30}, {21, 30}, {20, 30}},
          "a body's joints move");
}

void check_old_heads() {
    // Made-up numbers with the hashes of A030.ATT, A032.ATT and A430.ATT.
    constexpr std::array<std::array<std::uint8_t, 5>, 3> kLast{
        {{15, 45, 45, 47, 40}, {57, 25, 6, 216, 61}, {38, 4, 23, 135, 55}}};
    for (const std::array<std::uint8_t, 5>& last : kLast) {
        LimbAttachmentTable table;
        for (auto* numbers : {&table.anchor_a_x, &table.anchor_a_y,
                              &table.anchor_b_x, &table.anchor_b_y}) {
            numbers->fill(7);
        }
        check(!is_old_head_table(table), "another head's table");
        table.anchor_b_y[8] = last[0];
        table.anchor_a_x[9] = last[1];
        table.anchor_a_y[9] = last[2];
        table.anchor_b_x[9] = last[3];
        table.anchor_b_y[9] = last[4];
        check(is_old_head_table(table), "an old head's table is known");
    }
}

// The game's files in a folder, found whatever the case of their names.
class FolderHost final : public BodyResourceHost {
public:
    explicit FolderHost(const std::filesystem::path& game) {
        for (const char* folder : {"Images", "Body Data"}) {
            for (const auto& entry :
                 std::filesystem::directory_iterator(game / folder)) {
                files_[lower(std::string(folder) + "/" +
                             entry.path().filename().string())] =
                    entry.path();
            }
        }
    }
    std::string resource_directory(int directory_index) const override {
        return directory_index == 6 ? "Body Data/" : "Images/";
    }
    std::string body_data_directory() const override { return "Body Data/"; }
    bool regular_file_exists(std::string_view path) const override {
        return files_.count(lower(path)) != 0;
    }
    bool read_text_file(std::string_view path,
                        std::string& text) const override {
        const auto file = files_.find(lower(path));
        if (file == files_.end()) {
            return false;
        }
        std::ifstream in(file->second, std::ios::binary);
        text.assign(std::istreambuf_iterator<char>(in), {});
        return true;
    }

private:
    static std::string lower(std::string_view text) {
        std::string result(text);
        for (char& c : result) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        return result;
    }
    std::map<std::string, std::filesystem::path> files_;
};

int word(const std::string& bytes, std::size_t at) {
    return static_cast<std::uint8_t>(bytes[at]) |
           (static_cast<std::uint8_t>(bytes[at + 1]) << 8);
}

constexpr std::size_t kPartCount = 12;

struct Creature {
    std::uint32_t genus;  // 0 norn, 1 grendel
    GenomeSex sex;
    int stage;
    int breed;
};

// A built body: the sprite files of its parts, head to right hand, the joints
// of their ten views, and how far the faces reach beyond its bounds.
struct BuiltBody {
    std::array<std::string, kPartCount> sprite_paths;
    std::array<std::array<Joints, kAttachmentViewCount>, kPartCount> joints;
    std::vector<int> faces;
};

// A picture of a sprite file.  The marks of row 120 are no part of the drawing.
struct Picture {
    char pixel(int x, int y) const {
        return pixels[static_cast<std::size_t>(y * width + x)];
    }

    int width = 0;
    int height = 0;
    std::string pixels;
};

Picture picture_of(const std::string& sprite, std::size_t number) {
    const std::size_t record = 2 + number * 8;
    const std::size_t first =
        static_cast<std::size_t>(word(sprite, record)) |
        (static_cast<std::size_t>(word(sprite, record + 2)) << 16);
    Picture picture;
    picture.width = word(sprite, record + 4);
    picture.height = word(sprite, record + 6);
    picture.pixels =
        sprite.substr(first, static_cast<std::size_t>(picture.width) *
                                 static_cast<std::size_t>(picture.height));
    clear_cutting_marks(reinterpret_cast<std::uint8_t*>(picture.pixels.data()),
                        picture.width, picture.height);
    return picture;
}

// The outline of a picture without the empty border.  Mirror images have the
// same outline: of the two ways round it is the one that sorts first, or when
// they are the same, the one the part has when it looks to the right or, for a
// left limb, is seen from the front.
struct Outline {
    std::string rows;
    int left = 0;
    int top = 0;
    int width = 0;
    int height = 0;
    bool mirrored = false;
};

Outline outline_of(const Picture& picture, std::size_t number,
                   bool right_limb) {
    int right = -1;
    int bottom = -1;
    Outline outline;
    outline.left = picture.width;
    outline.top = picture.height;
    for (int y = 0; y < picture.height; ++y) {
        for (int x = 0; x < picture.width; ++x) {
            if (picture.pixel(x, y) != 0) {
                outline.left = std::min(outline.left, x);
                outline.top = std::min(outline.top, y);
                right = std::max(right, x);
                bottom = std::max(bottom, y);
            }
        }
    }
    outline.width = right - outline.left + 1;
    outline.height = bottom - outline.top + 1;
    std::string mirror;
    for (int y = outline.top; y <= bottom; ++y) {
        for (int x = outline.left; x <= right; ++x) {
            outline.rows += picture.pixel(x, y) != 0 ? '#' : '.';
            mirror +=
                picture.pixel(right + outline.left - x, y) != 0 ? '#' : '.';
        }
        outline.rows += '\n';
        mirror += '\n';
    }
    outline.mirrored = mirror < outline.rows;
    if (outline.mirrored) {
        outline.rows = mirror;
    } else if (mirror == outline.rows) {
        outline.mirrored = number >= 8 ? (number == 8) == right_limb
                                       : number >= 4;
    }
    return outline;
}

// How far the drawing of each face, and of the head in each view with the eyes
// shut, reaches beyond the creature's bounds, which come from the pictures of
// the ten views.  What is drawn anew must hold all of it (rows 118 and 121).
std::vector<int> faces_beyond_bounds(Skeleton& skeleton,
                                     const std::string& head_sprite) {
    std::vector<int> beyond;
    const auto look = [&](FacingDirection facing, int pose, bool eyes_open,
                          int face) {
        const auto pose_frame = static_cast<std::uint8_t>(pose);
        skeleton.facing_direction = facing;
        skeleton.body->pose_frame_index = pose_frame;
        for (LimbPart* chain : skeleton.limb_chain_heads) {
            for (LimbPart* limb = chain; limb != nullptr;
                 limb = limb->next_in_chain) {
                limb->pose_frame_index = pose_frame;
            }
        }
        skeleton.eyes_open = eyes_open;
        skeleton.drive_threshold_state = static_cast<std::uint8_t>(face);
        skeleton.recompute_body_part_layout();
        const LimbPart& head = *skeleton.limb_chain_heads[0];
        const auto number = static_cast<std::size_t>(
            head.current_image_index() - head.image_index_base());
        const Outline outline =
            outline_of(picture_of(head_sprite, number), number, false);
        const int left = head.world_x() + outline.left;
        const int top = head.world_y() + outline.top;
        const auto reach = [&](const world::WorldRect& bounds) {
            return std::max({0, bounds.min_x - left, bounds.min_y - top,
                             left + outline.width - bounds.max_x,
                             top + outline.height - bounds.max_y});
        };
        beyond.push_back(reach(skeleton.sprite_bounds));
        check(!(LC_FIX(118) || LC_FIX(121)) ||
                  reach(skeleton.drawn_bounds()) == 0,
              "all of a face is drawn anew");
    };
    for (int pose = 0; pose < 4; ++pose) {
        look(FacingDirection::east, pose, false, 0);
        look(FacingDirection::west, pose, false, 0);
    }
    look(FacingDirection::south, 0, false, 0);
    look(FacingDirection::north, 0, false, 0);
    for (int face = 1; face <= 3; ++face) {
        look(FacingDirection::south, 0, true, face);
        look(FacingDirection::south, 0, false, face);
    }
    return beyond;
}

class LifetimeHost final : public SkeletonLifetimeHost {
public:
    void destroy_limb(LimbPart& limb) override { delete &limb; }
    void stop_continuous_sound(int) override {}
    void remove_from_renderable_set(Skeleton&) override {}
    void unregister_from_object_registry(Skeleton&) override {}
    void release_gallery(display::Gallery&) override {}
};

BuiltBody build(FolderHost& files, const Creature& creature) {
    LifetimeHost lifetime;
    Skeleton skeleton(&lifetime);
    skeleton.creature_genus_selector = creature.genus;
    skeleton.body_part_variant_by_index.fill(
        static_cast<std::uint8_t>(creature.breed));

    display::Gallery gallery;
    gallery.image_count = 26 + 11 * 10;
    gallery.images = std::make_unique<display::Image[]>(gallery.image_count);
    SkeletonBodyBuildServices services{files};
    services.gallery = &gallery;
    services.sex = creature.sex;
    services.life_stage = static_cast<GenomeLifeStage>(creature.stage);
    BuiltBody built;
    std::string head_sprite;
    std::uint32_t next = 0;
    for (std::uint32_t part = 0; part < kPartCount; ++part) {
        built.sprite_paths[part] =
            resolve_existing_body_part_filename_with_fallback(
                static_cast<BodyPartIndex>(part), creature.genus, creature.sex,
                services.life_stage, static_cast<std::uint32_t>(creature.breed),
                "SPR", 13, files)
                .path;
        std::string bytes;
        check(files.read_text_file(built.sprite_paths[part], bytes),
              "a sprite file reads");
        if (part == 0) {
            head_sprite = bytes;
        }
        services.image_index_base[part] = static_cast<std::uint8_t>(next);
        for (std::size_t frame = 0; frame < kBodyPartSpriteFrameCounts[part];
             ++frame) {
            const std::size_t record = 2 + frame * 8;
            gallery.images[next++].configure(&gallery, word(bytes, record + 4),
                                             word(bytes, record + 6), 0);
        }
    }
    check(skeleton.construct_body_parts(services), "the body is built");

    for (std::size_t view = 0; view < kAttachmentViewCount; ++view) {
        built.joints[1][view] =
            joints_of(skeleton.body->attachment_table, view);
        built.joints[1][view].pop_back();  // the tail's
    }
    constexpr std::array<std::array<std::size_t, 3>, 5> kChains{
        {{0, 0, 0}, {2, 3, 4}, {5, 6, 7}, {8, 9, 0}, {10, 11, 0}}};
    for (std::size_t chain = 0; chain < kChains.size(); ++chain) {
        std::size_t place = 0;
        for (const LimbPart* limb = skeleton.limb_chain_heads[chain];
             limb != nullptr; limb = limb->next_in_chain) {
            for (std::size_t view = 0; view < kAttachmentViewCount; ++view) {
                built.joints[kChains[chain][place]][view] =
                    joints_of(limb->attachment_table, view);
            }
            ++place;
        }
    }
    skeleton.down_foot_x = 4000;
    skeleton.down_foot_y = 1000;
    built.faces = faces_beyond_bounds(skeleton, head_sprite);
    return built;
}

// The joints measured from the corner of the drawing's outline.
Joints on_outline(Joints joints, const Outline& outline) {
    for (std::array<int, 2>& joint : joints) {
        joint[0] -= outline.left;
        joint[1] -= outline.top;
        if (outline.mirrored) {
            joint[0] = outline.width - 1 - joint[0];
        }
    }
    if (outline.mirrored && joints.size() == 5) {  // a body: left is right
        std::swap(joints[1], joints[2]);
        std::swap(joints[3], joints[4]);
    }
    return joints;
}

int distance(const Joints& left, const Joints& right) {
    int largest = 0;
    for (std::size_t joint = 0; joint < left.size(); ++joint) {
        for (std::size_t axis = 0; axis < 2; ++axis) {
            largest = std::max(
                largest, std::abs(left[joint][axis] - right[joint][axis]));
        }
    }
    return largest;
}

struct Comparison {
    void add(int apart) {
        ++compared;
        different += apart != 0;
        largest = std::max(largest, apart);
    }

    int compared = 0;
    int different = 0;
    int largest = 0;
};

// Compares all pictures of the creatures that show the same drawing.
class SameDrawings {
public:
    explicit SameDrawings(const FolderHost& files) : files_(files) {}

    void add(const BuiltBody& built, const Creature& creature) {
        std::array<const Views*, kPartCount> views;
        for (std::size_t part = 0; part < kPartCount; ++part) {
            views[part] =
                &views_of(built.sprite_paths[part], is_right_limb(part));
        }
        for (std::size_t part = 0; part < kPartCount; ++part) {
            if (seen_parts_.insert({built.sprite_paths[part],
                                    built.joints[part]}).second) {
                add_joints(built, creature, part, views[part]->outlines);
            }
        }
        // The upper part, the lower one and the upper one's joint.
        constexpr std::array<std::array<std::size_t, 3>, 10> kJoined{
            {{2, 3, 1}, {3, 4, 1}, {5, 6, 1}, {6, 7, 1}, {8, 9, 1},
             {10, 11, 1}, {1, 2, 1}, {1, 5, 2}, {1, 8, 3}, {1, 10, 4}}};
        for (const auto& [upper, lower, joint] : kJoined) {
            if (!seen_pairs_.insert({built.sprite_paths[upper],
                                     built.sprite_paths[lower]}).second) {
                continue;
            }
            if (upper != 1) {
                add_joined(built, creature, upper, lower,
                           views[upper]->outlines, views[lower]->outlines);
            }
            add_cut(built, upper, lower, joint, views[upper]->pictures,
                    views[lower]->pictures);
        }
        add_soles(built, views);
    }

    // The joints of one drawing.
    Comparison joints;
    // How two drawings that are joined lie to each other.
    Comparison joined;
    // How two parts that were cut out of one drawing lie to each other.
    Comparison cut;
    // The height of the two soles, seen from the front and from behind.
    Comparison soles;

private:
    using Outlines = std::array<Outline, kAttachmentViewCount>;
    using Pictures = std::array<Picture, kAttachmentViewCount>;

    struct Views {
        Pictures pictures;
        Outlines outlines;
    };

    // The kinds of part; the left and the right limb are one.
    static constexpr std::array<int, kPartCount> kKinds{0, 1, 2, 3, 4, 2,
                                                        3, 4, 5, 6, 5, 6};

    static bool is_right_limb(std::size_t part) {
        return (part >= 5 && part < 8) || part >= 10;
    }

    // The Forest breed has its ankles elsewhere on the drawings it shares, on
    // the shin and on the foot alike.
    static bool is_apart(const Creature& creature) {
        return creature.breed == 5;
    }

    // Row 117 shows another picture than the file's.
    static bool is_other_picture(const Creature& creature, std::size_t part,
                                 std::size_t view) {
        return part == 8 && view == 9 && creature.genus == 0 &&
               creature.sex == GenomeSex::male && creature.stage == 0 &&
               creature.breed == 0;
    }

    const Views& views_of(const std::string& path, bool right_limb) {
        const auto [entry, is_new] = views_.try_emplace(path);
        if (is_new) {
            std::string sprite;
            files_.read_text_file(path, sprite);
            for (std::size_t view = 0; view < kAttachmentViewCount; ++view) {
                Picture& picture = entry->second.pictures[view];
                picture = picture_of(sprite, view);
                entry->second.outlines[view] =
                    outline_of(picture, view, right_limb);
            }
        }
        return entry->second;
    }

    void add_joints(const BuiltBody& built, const Creature& creature,
                    std::size_t part, const Outlines& outlines) {
        for (std::size_t view = 0; view < kAttachmentViewCount; ++view) {
            if (is_other_picture(creature, part, view)) {
                continue;
            }
            const Joints here =
                on_outline(built.joints[part][view], outlines[view]);
            const auto [first, is_new] = places_.insert(
                {{kKinds[part], is_apart(creature), outlines[view].rows},
                 here});
            if (!is_new) {
                joints.add(distance(first->second, here));
            }
        }
    }

    void add_joined(const BuiltBody& built, const Creature& creature,
                    std::size_t upper, std::size_t lower,
                    const Outlines& uppers, const Outlines& lowers) {
        for (std::size_t view = 0; view < kAttachmentViewCount; ++view) {
            if (is_other_picture(creature, upper, view)) {
                continue;
            }
            // Both look to the same side, or both are seen from the front or
            // from behind.  The far limb is joined a pixel or two beside the
            // near one.
            const std::size_t first_view = view < 8 ? view / 4 * 4 : view;
            const std::size_t view_count = view < 8 ? 4 : 1;
            const int side =
                view < 8 ? (view < 4) == is_right_limb(upper) : 2;
            for (std::size_t other = first_view;
                 other < first_view + view_count; ++other) {
                const Outline& above = uppers[view];
                const Outline& below = lowers[other];
                const std::array<int, 2>& end = built.joints[upper][view][1];
                const std::array<int, 2>& start = built.joints[lower][other][0];
                std::array<int, 2> here{
                    end[0] - above.left - (start[0] - below.left),
                    end[1] - above.top - (start[1] - below.top)};
                if (above.mirrored) {
                    here[0] = above.width - below.width - here[0];
                }
                const auto [first, is_new] = joined_places_.insert(
                    {{kKinds[upper], side, is_apart(creature),
                      above.mirrored == below.mirrored, above.rows, below.rows},
                     here});
                if (!is_new) {
                    joined.add(distance({first->second}, {here}));
                }
            }
        }
    }

    // Some parts were cut out of one drawing, and both have its pixels round
    // the cut.  They belong where they agree in nine pixels of ten, if they
    // agree in less than seven everywhere else.
    void add_cut(const BuiltBody& built, std::size_t upper, std::size_t lower,
                 std::size_t joint, const Pictures& uppers,
                 const Pictures& lowers) {
        constexpr int kReach = 24;
        for (std::size_t view = 0; view < kAttachmentViewCount; ++view) {
            const std::array<int, 2>& end = built.joints[upper][view][joint];
            const std::array<int, 2>& start = built.joints[lower][view][0];
            double best = 0;
            double second = 0;
            int apart = 0;
            for (int down = -kReach; down <= kReach; ++down) {
                for (int right = -kReach; right <= kReach; ++right) {
                    const double agreement = agreement_of(
                        uppers[view], lowers[view], end[0] - start[0] + right,
                        end[1] - start[1] + down);
                    if (agreement > best) {
                        second = best;
                        best = agreement;
                        apart = std::max(std::abs(right), std::abs(down));
                    } else {
                        second = std::max(second, agreement);
                    }
                }
            }
            if (best >= 0.9 && second < 0.7) {
                cut.add(apart);
            }
        }
    }

    // How many of the pixels that both pictures draw have the same colour when
    // the lower part's corner lies at x, y of the upper part's picture.
    static double agreement_of(const Picture& upper, const Picture& lower,
                               int x, int y) {
        int both = 0;
        int same = 0;
        for (int row = std::max(y, 0);
             row < std::min(upper.height, y + lower.height); ++row) {
            for (int column = std::max(x, 0);
                 column < std::min(upper.width, x + lower.width); ++column) {
                const char above = upper.pixel(column, row);
                const char below = lower.pixel(column - x, row - y);
                if (above != 0 && below != 0) {
                    ++both;
                    same += above == below;
                }
            }
        }
        return both < 30 ? 0 : static_cast<double>(same) / both;
    }

    void add_soles(const BuiltBody& built,
                   const std::array<const Views*, kPartCount>& views) {
        if (!seen_legs_.insert({built.sprite_paths[1], built.sprite_paths[2],
                                built.sprite_paths[5]}).second) {
            return;
        }
        for (std::size_t view = 8; view < kAttachmentViewCount; ++view) {
            std::array<int, 2> soles_at{};
            for (std::size_t leg = 0; leg < 2; ++leg) {
                const std::size_t thigh = leg == 0 ? 2 : 5;
                int y = built.joints[1][view][1 + leg][1];
                for (std::size_t part = thigh; part < thigh + 3; ++part) {
                    const Joints& joints_here = built.joints[part][view];
                    y -= joints_here[0][1];
                    if (part < thigh + 2) {
                        y += joints_here[1][1];
                    }
                }
                const Outline& foot = views[thigh + 2]->outlines[view];
                soles_at[leg] = y + foot.top + foot.height;
            }
            soles.add(std::abs(soles_at[0] - soles_at[1]));
        }
    }

    const FolderHost& files_;
    std::map<std::string, Views> views_;
    std::set<std::tuple<std::string,
                        std::array<Joints, kAttachmentViewCount>>> seen_parts_;
    std::set<std::array<std::string, 2>> seen_pairs_;
    std::set<std::array<std::string, 3>> seen_legs_;
    std::map<std::tuple<int, bool, std::string>, Joints> places_;
    std::map<std::tuple<int, int, bool, bool, std::string, std::string>,
             std::array<int, 2>> joined_places_;
};

void check_game_folder(const char* folder, const char* output) {
    FolderHost files{folder};
    std::ofstream out;
    if (output != nullptr) {
        out.open(output);
    }
    SameDrawings drawings(files);
    std::set<std::string> heads;
    Comparison faces;
    for (int kind = 0; kind < 9; ++kind) {
        for (const GenomeSex sex : {GenomeSex::male, GenomeSex::female}) {
            for (int stage = 0; stage < 7; ++stage) {
                const bool grendel = kind == 8;
                const Creature creature{grendel ? 1U : 0U, sex, stage,
                                        grendel ? 0 : kind};
                const BuiltBody built = build(files, creature);
                drawings.add(built, creature);
                if (heads.insert(built.sprite_paths[0]).second) {
                    for (const int beyond : built.faces) {
                        faces.add(beyond);
                    }
                }
                if (LC_FIX(116) && stage >= 3 && stage < 6) {
                    Creature younger = creature;
                    younger.stage = 2;
                    check(build(files, younger).joints == built.joints,
                          "the same pictures have the same joints at any age");
                }
                if (out.is_open()) {
                    out << creature.genus << ' ' << static_cast<int>(sex)
                        << ' ' << stage << ' ' << creature.breed;
                    for (const auto& views : built.joints) {
                        for (const Joints& joints : views) {
                            for (const std::array<int, 2>& joint : joints) {
                                out << ' ' << joint[0] << ' ' << joint[1];
                            }
                        }
                    }
                    out << '\n';
                }
            }
        }
    }
    const auto report = [](const char* what, const Comparison& comparison) {
        std::printf("%s: %d compared, %d different, by up to %d pixels\n",
                    what, comparison.compared, comparison.different,
                    comparison.largest);
    };
    report("joints of the same drawing", drawings.joints);
    report("the same two drawings joined", drawings.joined);
    report("two parts cut out of one drawing", drawings.cut);
    report("the two soles", drawings.soles);
    report("faces against the bounds", faces);
    if (LC_FIX(116)) {
        // What is left is counted beside on both of the joined parts, so that
        // nothing moves, or the part that is joined there is another drawing.
        check(drawings.joints.different < 20 && drawings.joints.largest <= 2,
              "the same drawing is joined at the same place");
        check(drawings.joined.largest == 0,
              "the same two drawings lie to each other in the same way");
        check(drawings.cut.largest == 0,
              "two parts cut out of one drawing lie pixel on pixel");
        check(drawings.soles.largest == 0, "both soles are level");
    } else {
        check(drawings.joints.largest > 30 && drawings.joined.largest > 15,
              "the shipped tables join the same drawings differently");
        check(drawings.cut.largest > 15 && drawings.soles.largest > 3,
              "the shipped tables join a leg elsewhere than it was cut off");
        check(faces.largest > 8, "some faces are wider than the bounds");
    }
}

} // namespace

int main(int argc, char** argv) {
    check_a_limb();
    check_a_body();
    check_old_heads();
    if (argc > 1) {
        check_game_folder(argv[1], argc > 2 ? argv[2] : nullptr);
    }
    std::printf("joint tables: PASS\n");
}
