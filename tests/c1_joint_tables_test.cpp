// creatures/joint_tables: row 116's corrections to the shipped norns' joints.
//
//   c1_joint_tables_test [<game folder> [<file to write the tables to>]]
//
// Without an argument it needs no game files.  With a game folder it builds
// the body of every shipped norn at every life stage from the real files, and
// checks what the row changes and what it leaves alone.
#include "common/compat.hpp"
#include "creatures/joint_tables.hpp"
#include "creatures/skeleton.hpp"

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

BodyPartFilenameStem stem_of(const char* name) {
    BodyPartFilenameStem stem = 0;
    for (int index = 0; index < 4; ++index) {
        stem |= static_cast<BodyPartFilenameStem>(
                    static_cast<std::uint8_t>(name[index]))
                << (index * 8);
    }
    return stem;
}

using LimbView = std::array<int, 4>;

LimbView limb_view(const LimbAttachmentTable& table, std::size_t view) {
    return {table.anchor_a_x[view], table.anchor_a_y[view],
            table.anchor_b_x[view], table.anchor_b_y[view]};
}

void set_limb_view(LimbAttachmentTable& table, std::size_t view,
                   const LimbView& joints) {
    table.anchor_a_x[view] = static_cast<std::uint8_t>(joints[0]);
    table.anchor_a_y[view] = static_cast<std::uint8_t>(joints[1]);
    table.anchor_b_x[view] = static_cast<std::uint8_t>(joints[2]);
    table.anchor_b_y[view] = static_cast<std::uint8_t>(joints[3]);
}

void check_a_limb() {
    // H014.att, view 7: a right foot joined to the shin by its toes.
    const LimbView shipped{0, 1, 14, 4};
    const LimbView correct{14, 4, 0, 1};
    JointPictureSizes pictures{};
    pictures[7] = {24, 11};

    LimbAttachmentTable table{};
    set_limb_view(table, 6, {3, 4, 5, 6});
    set_limb_view(table, 7, shipped);
    correct_shipped_joints(stem_of("H014"), pictures, table);
    check(limb_view(table, 7) == correct, "the foot hangs from its ankle");
    check(limb_view(table, 6) == LimbView{3, 4, 5, 6},
          "a view with no correction stays");
    correct_shipped_joints(stem_of("H014"), pictures, table);
    check(limb_view(table, 7) == correct, "a second pass changes nothing");

    set_limb_view(table, 7, shipped);
    correct_shipped_joints(stem_of("H018"), pictures, table);
    check(limb_view(table, 7) == shipped, "another breed's file stays");

    const LimbView other{0, 1, 14, 5};
    set_limb_view(table, 7, other);
    correct_shipped_joints(stem_of("H014"), pictures, table);
    check(limb_view(table, 7) == other, "a table that was edited stays");

    set_limb_view(table, 7, shipped);
    for (const JointPictureSize size : {JointPictureSize{28, 11},
                                        JointPictureSize{24, 12},
                                        JointPictureSize{}}) {
        pictures[7] = size;
        correct_shipped_joints(stem_of("H014"), pictures, table);
        check(limb_view(table, 7) == shipped,
              "the table of a replaced picture stays");
    }
}

void check_a_body() {
    // B024.att, view 9: one joint for both legs and one for both arms.
    const std::array<int, 12> shipped{13, 1, 23, 22, 23, 22,
                                      1,  22, 1, 22, 0,  9};
    BodyAttachmentTable table{};
    for (std::size_t chain = 0; chain < kLimbChainCount; ++chain) {
        table.join_x[chain][9] =
            static_cast<std::uint8_t>(shipped[chain * 2]);
        table.join_y[chain][9] =
            static_cast<std::uint8_t>(shipped[chain * 2 + 1]);
    }
    JointPictureSizes pictures{};
    pictures[9] = {28, 48};
    const BodyAttachmentTable before = table;
    correct_shipped_joints(stem_of("B024"), pictures, table);
    check(table.join_x == before.join_x && table.join_y == before.join_y,
          "a tail joint that is not the shipped one keeps the view");
    table.join_y[5][9] = 0;
    correct_shipped_joints(stem_of("B024"), pictures, table);
    check(table.join_x[1][9] != table.join_x[2][9] &&
              table.join_x[3][9] != table.join_x[4][9],
          "legs and arms get joints of their own");
    check(table.join_x[0][9] == 13 && table.join_y[0][9] == 1,
          "the neck stays");
    check(table.join_x[5][9] == 0 && table.join_y[5][9] == 0,
          "the tail joint stays");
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

// A built body: its parts' tables in part order, head to right forearm.
struct Tables {
    BodyAttachmentTable body;
    std::array<LimbAttachmentTable, 12> limbs;
};

class LifetimeHost final : public SkeletonLifetimeHost {
public:
    void destroy_limb(LimbPart& limb) override { delete &limb; }
    void stop_continuous_sound(int) override {}
    void remove_from_renderable_set(Skeleton&) override {}
    void unregister_from_object_registry(Skeleton&) override {}
    void release_gallery(display::Gallery&) override {}
};

Tables build(FolderHost& files, GenomeSex sex, int stage, int slot) {
    LifetimeHost lifetime;
    Skeleton skeleton(&lifetime);
    skeleton.creature_genus_selector = 0;
    skeleton.body_part_variant_by_index.fill(static_cast<std::uint8_t>(slot));

    display::Gallery gallery;
    gallery.image_count = 26 + 11 * 10;
    gallery.images = std::make_unique<display::Image[]>(gallery.image_count);
    SkeletonBodyBuildServices services{files};
    services.gallery = &gallery;
    services.sex = sex;
    services.life_stage = static_cast<GenomeLifeStage>(stage);
    std::uint32_t next = 0;
    for (std::uint32_t part = 0; part < 12; ++part) {
        const BodyPartResourcePath sprite =
            resolve_existing_body_part_filename_with_fallback(
                static_cast<BodyPartIndex>(part), 0, sex, services.life_stage,
                static_cast<std::uint32_t>(slot), "SPR", 13, files);
        std::string bytes;
        check(files.read_text_file(sprite.path, bytes), "a sprite file reads");
        services.image_index_base[part] = static_cast<std::uint8_t>(next);
        for (std::size_t frame = 0; frame < kBodyPartSpriteFrameCounts[part];
             ++frame) {
            const std::size_t record = 2 + frame * 8;
            gallery.images[next++].configure(&gallery, word(bytes, record + 4),
                                             word(bytes, record + 6), 0);
        }
    }
    check(skeleton.construct_body_parts(services), "the body is built");

    Tables tables;
    tables.body = skeleton.body->attachment_table;
    const std::array<std::array<int, 3>, 5> chains{
        {{0, -1, -1}, {2, 3, 4}, {5, 6, 7}, {8, 9, -1}, {10, 11, -1}}};
    for (std::size_t chain = 0; chain < chains.size(); ++chain) {
        const LimbPart* limb = skeleton.limb_chain_heads[chain];
        for (const int part : chains[chain]) {
            if (part >= 0) {
                tables.limbs[static_cast<std::size_t>(part)] =
                    limb->attachment_table;
                limb = limb->next_in_chain;
            }
        }
    }
    return tables;
}

void check_game_folder(const char* folder, const char* output) {
    FolderHost files{folder};
    std::ofstream out;
    if (output != nullptr) {
        out.open(output);
    }
    int changed_views = 0;
    for (const GenomeSex sex : {GenomeSex::male, GenomeSex::female}) {
        for (int slot = 0; slot < 8; ++slot) {
            for (int stage = 0; stage < 7; ++stage) {
                const Tables built = build(files, sex, stage, slot);
                for (std::uint32_t part = 0; part < 12; ++part) {
                    if (part == 1) {
                        continue;
                    }
                    BodyPartFilenameStem stem = 0;
                    const LimbAttachmentTable shipped =
                        load_body_part_attachment_data(
                            static_cast<BodyPartIndex>(part), 0, sex,
                            static_cast<GenomeLifeStage>(stage),
                            static_cast<std::uint32_t>(slot), files, &stem);
                    for (std::size_t view = 0; view < 10; ++view) {
                        changed_views += limb_view(shipped, view) !=
                                         limb_view(built.limbs[part], view);
                    }
                }
                if (LC_FIX(116) && stage >= 3 && stage < 6) {
                    // Life stages 3 to 5 show stage 2's pictures, but the
                    // female of slot 0 has a head table of her own for them.
                    const LimbAttachmentTable younger =
                        build(files, sex, 2, slot).limbs[0];
                    const LimbAttachmentTable& head = built.limbs[0];
                    for (std::size_t view = 0; view < 10; ++view) {
                        check(std::abs(younger.anchor_a_x[view] -
                                       head.anchor_a_x[view]) <= 3 &&
                                  std::abs(younger.anchor_a_y[view] -
                                           head.anchor_a_y[view]) <= 3,
                              "a head picture has the same neck at any age");
                    }
                }
                if (out.is_open()) {
                    out << static_cast<int>(sex) << ' ' << stage << ' '
                        << slot;
                    for (std::uint32_t part = 0; part < 12; ++part) {
                        for (std::size_t view = 0; view < 10; ++view) {
                            if (part == 1) {
                                for (std::size_t chain = 0; chain < 5;
                                     ++chain) {
                                    out << ' '
                                        << int{built.body.join_x[chain][view]}
                                        << ' '
                                        << int{built.body.join_y[chain][view]};
                                }
                                continue;
                            }
                            for (const int joint :
                                 limb_view(built.limbs[part], view)) {
                                out << ' ' << joint;
                            }
                        }
                    }
                    out << '\n';
                }
            }
        }
    }
    check((changed_views != 0) == static_cast<bool>(LC_FIX(116)),
          "the row, and only the row, changes the joints");
    std::printf("game folder: %d views changed, PASS\n", changed_views);
}

} // namespace

int main(int argc, char** argv) {
    check_a_limb();
    check_a_body();
    std::printf("shipped joints: PASS\n");
    if (argc > 1) {
        check_game_folder(argv[1], argc > 2 ? argv[2] : nullptr);
    }
}
