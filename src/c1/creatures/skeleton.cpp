#include "skeleton.hpp"
#include "joint_tables.hpp"
#include "part_pictures.hpp"
#include "../common/compat.hpp"
#include "../common/fix_catalog.hpp"
#include "../display/sprite_cache.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <string>
#include <utility>

namespace creatures1::creatures {
namespace {

int wrap_world_x_once(int x) {
    // C1's world movement contract adjusts a coordinate by one world width;
    // callers provide deltas within that established range.
    if (x < 0) {
        return x + world::kWorldWidth;
    }
    if (x >= world::kWorldWidth) {
        return x - world::kWorldWidth;
    }
    return x;
}

bool pose_target_character_matches(char current, char target) {
    // Pose strings contain digits or the non-digit wildcard encoding (usually
    // 'X').  The executable accepts every non-digit target character here.
    return target < '0' || target > '9' || current == target;
}

std::uint8_t attachment_frame_for(std::uint8_t pose_frame,
                                  FacingDirection facing) {
    std::uint8_t frame = 9;
    if (facing == FacingDirection::south) {
        frame = 8;
    } else if (facing == FacingDirection::east) {
        frame = pose_frame;
    } else if (facing == FacingDirection::west) {
        frame = static_cast<std::uint8_t>(pose_frame + 4);
    }

    // Poses 4 and 5 are the special attachment views used by C1.  Other
    // poses above the four directional frames fall back to the ordinary
    // south-facing frame.
    if (pose_frame > 3) {
        frame = pose_frame == 5 ? 9 : 8;
    }
    return frame;
}

const display::Image* current_image(const BodyPart& part) {
    if (part.gallery() != nullptr &&
        part.current_image_index() < part.gallery()->image_count) {
        return &part.gallery()->images[part.current_image_index()];
    }
    return nullptr;
}

int floor_divide(int value, int divisor) {
    const int quotient = value / divisor;
    const int remainder = value % divisor;
    return remainder < 0 ? quotient - 1 : quotient;
}

int image_width(const BodyPart& part) {
    const display::Image* image = current_image(part);
    return image != nullptr ? image->width() : 0;
}

int image_height(const BodyPart& part) {
    const display::Image* image = current_image(part);
    return image != nullptr ? image->height() : 0;
}

std::size_t chain_index(BodyLimbChain chain) {
    return static_cast<std::size_t>(chain);
}

void load_fixed_text(std::string_view text, char* destination,
                     std::size_t capacity) {
    std::fill(destination, destination + capacity, '\0');
    const std::size_t copy_count =
        std::min(text.size(), capacity == 0 ? 0 : capacity - 1);
    std::copy_n(text.data(), copy_count, destination);
}

// A pose string as Skeleton::Serialize @0043ade0 loads it: strcpy_s into
// the 16-byte field, so up to 15 characters and the terminator.
// LibreCreatures deviation (guard, original-bugs.md row 86): a longer string
// makes the original's strcpy_s fail, which ends the game; LibreCreatures
// keeps its first 15 characters.
void load_pose_text(std::string_view text, PoseString& pose) {
    pose.characters.fill('\0');
    std::copy_n(text.data(), std::min(text.size(), pose.characters.size()),
                pose.characters.data());
    pose.nul_terminator = '\0';
}

std::string_view fixed_text(const char* text, std::size_t capacity) {
    std::size_t length = 0;
    while (length < capacity && text[length] != '\0') {
        ++length;
    }
    return std::string_view(text, length);
}

std::uint8_t average_palette_control(std::uint8_t previous,
                                     std::uint8_t incoming) {
    // 0043cc38 uses the exact double-half constant at 0045d460.  Both
    // operands are non-negative bytes, so the native floating conversion is
    // the integer floor of this sum divided by two.
    return static_cast<std::uint8_t>(
        (static_cast<unsigned int>(previous) + incoming) / 2U);
}

struct SpriteSourceResolution {
    BodyPartResourcePath resource;
    std::string directory;
};

SpriteSourceResolution resolve_sprite_source(
    BodyPartIndex part,
    std::uint32_t genus,
    GenomeSex sex,
    GenomeLifeStage life_stage,
    std::uint32_t variant,
    std::uint32_t genome_source_filename,
    const BodyResourceHost& resources) {
    // Native LoadGenome probes body-image directory 13 first.  A source that
    // resolves to the creature's own output filename is deliberately moved to
    // the fallback directory 4 so the temporary output cannot be read as an
    // input while it is being rebuilt.
    BodyPartResourcePath resolved =
        resolve_existing_body_part_filename_with_fallback(
            part, genus, sex, life_stage, variant, "SPR", 13, resources);
    int directory_index = 13;
    if (resolved.stem == 0 || resolved.stem == genome_source_filename) {
        resolved = resolve_existing_body_part_filename_with_fallback(
            part, genus, sex, life_stage, variant, "SPR", 4, resources);
        directory_index = 4;
    }
    if (resolved.stem == 0) {
        return {};
    }
    return {std::move(resolved),
            resources.resource_directory(directory_index)};
}

JointPictureSizes joint_picture_sizes(const display::Gallery& gallery,
                                      std::uint32_t first_image) {
    JointPictureSizes sizes{};
    for (std::size_t view = 0; view < sizes.size(); ++view) {
        const std::size_t image = first_image + view;
        if (gallery.images != nullptr && image < gallery.image_count) {
            sizes[view] = {gallery.images[image].width(),
                           gallery.images[image].height()};
        }
    }
    return sizes;
}

// By part number, the same limb on the other side of the body.  The head, the
// body and the tail have none and stand for themselves.
constexpr std::array<std::uint8_t, 14> kOtherLimbs{
    0, 1, 5, 6, 7, 2, 3, 4, 10, 11, 8, 9, 12, 13};

struct GalleryRelease {
    SkeletonLifetimeHost& host;
    void operator()(display::Gallery* gallery) const {
        host.release_gallery(*gallery);
    }
};

// One picture of a body part's file, as it is there.
struct PartPicture {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> pixels;
};

PartPicture read_part_picture(display::SpriteFileId file, std::uint32_t count,
                              std::uint32_t number,
                              const display::SpriteFileSearchPaths& paths,
                              const SkeletonSpriteBuildServices& services) {
    const std::unique_ptr<display::Gallery, GalleryRelease> gallery(
        display::acquire_gallery(file, 0, count, false,
                                 paths.secondary_image_directory,
                                 paths.primary_image_directory,
                                 services.gallery_host,
                                 services.gallery_registry),
        GalleryRelease{services.gallery_lifetime_host});
    if (gallery == nullptr || number >= gallery->image_count) {
        return {};
    }
    display::Image& image = gallery->images[number];
    const std::uint8_t* const pixels =
        image.get_pixel_data(services.pixel_cache, services.sprite_files,
                             paths, services.binary_files);
    if (pixels == nullptr) {
        return {};
    }
    return {image.width(), image.height(),
            {pixels, pixels + static_cast<std::size_t>(image.width()) *
                                  static_cast<std::size_t>(image.height())}};
}

// A picture out of a file that the creature itself does not need, the world's
// or else the game's.  Empty if there is none.
PartPicture read_other_picture(display::SpriteFileId file, std::uint32_t count,
                               std::uint32_t number,
                               const SkeletonSpriteBuildServices& services) {
    try {
        return read_part_picture(file, count, number,
                                 {services.secondary_image_directory,
                                  services.primary_image_directory},
                                 services);
    } catch (const std::exception&) {
        return {};
    }
}

// The column on the left of a picture of this height, out of the others that
// have a piece of it.  Empty if one of them is missing or changed.  Their files
// have `count` pictures.
display::ImageEdge read_edge_pieces(
    const std::vector<const EdgePiece*>& pieces, int height,
    std::uint32_t count, const SkeletonSpriteBuildServices& services) {
    display::ImageEdge edge;
    for (const EdgePiece* const piece : pieces) {
        const PartPicture source =
            read_other_picture(piece->file, count, piece->number, services);
        if (!add_edge_piece(edge, *piece, height, source.pixels.data(),
                            source.width, source.height)) {
            return {};
        }
    }
    return edge;
}

// What each picture of a body part's file gets out of other pictures by these
// rows of original-bugs.md, in the colours of the files.  Such files have
// `count` pictures.
std::vector<std::vector<PatchPixel>> read_picture_patches(
    const std::vector<int>& rows, display::Gallery& pictures,
    std::uint32_t count, const display::SpriteFileSearchPaths& paths,
    const SkeletonSpriteBuildServices& services) {
    std::vector<std::vector<PatchPixel>> patches(pictures.image_count);
    for (std::uint32_t number = 0; number < pictures.image_count; ++number) {
        display::Image& image = pictures.images[number];
        // The cache may let go of the picture when another one is read.
        const auto pixels = [&] {
            return image.get_pixel_data(services.pixel_cache,
                                        services.sprite_files, paths,
                                        services.binary_files);
        };
        for (const PatchedPicture* const patched :
             find_patched_pictures(rows, pictures.sprite_file_id, pixels(),
                                   image.width(), image.height())) {
            const PartPicture source = read_other_picture(
                patched->file, count, patched->number, services);
            const std::vector<PatchPixel> patch = picture_patch(
                *patched, pixels(), image.width(), image.height(),
                source.pixels.data(), source.width, source.height);
            patches[number].insert(patches[number].end(), patch.begin(),
                                   patch.end());
        }
    }
    return patches;
}

// These two tables are the executable's 0045ac50/0045ac30 data referenced by
// Skeleton::ApplyPoseString.  They describe the six limb chains in pose-string
// order; they are not compiler-generated decompiler temporaries.
constexpr std::array<int, kLimbChainCount> kPoseChainLengths{
    1, 3, 3, 2, 2, 2};
constexpr std::array<int, kLimbChainCount> kPoseChainOffsets{
    1, 3, 6, 9, 11, 13};

} // namespace

void Skeleton::serialize(SkeletonArchive& archive,
                         objects::ObjectSoundPlaybackHost* sound_host) {
    Object::serialize(archive);

    if (archive.is_loading()) {
        genome_source_filename = archive.read_uint32();
        mother_moniker = archive.read_uint32();
        father_moniker = archive.read_uint32();
        body.reset(static_cast<Body*>(archive.read_object_reference("Body")));
        for (LimbPart*& chain_head : limb_chain_heads) {
            chain_head = static_cast<LimbPart*>(
                archive.read_object_reference("Limb"));
        }
        facing_direction = static_cast<FacingDirection>(archive.read_byte());
        down_foot = static_cast<DownFoot>(archive.read_byte());
        down_foot_x = archive.read_int32();
        down_foot_y = archive.read_int32();
        normal_render_plane = archive.read_int32();
        load_pose_text(archive.read_string(), current_pose);
        drive_threshold_state = archive.read_byte();
        eyes_open = archive.read_byte() != 0;
        sleep_indicator_active = archive.read_byte() != 0;
        for (PoseString& pose : pose_string_table) {
            load_pose_text(archive.read_string(), pose);
        }
        // strcpy_s into the 18-byte gait field: up to 17 characters
        // (a longer one is guarded as row 86 is).
        for (auto& gait : gait_animation_table) {
            load_fixed_text(archive.read_string(), gait.data(), gait.size());
        }

        // The executable restores the target pose from the current pose;
        // target_pose is not a second archive string.
        target_pose = current_pose;
        if (sound_host != nullptr) {
            update_anchor_and_bounds(*sound_host);
        } else {
            recompute_body_part_layout();
        }
        return;
    }

    archive.write_uint32(genome_source_filename);
    archive.write_uint32(mother_moniker);
    archive.write_uint32(father_moniker);
    archive.write_object_reference(body.get(), "Body");
    for (LimbPart* chain_head : limb_chain_heads) {
        archive.write_object_reference(chain_head, "Limb");
    }
    archive.write_byte(static_cast<std::uint8_t>(facing_direction));
    archive.write_byte(static_cast<std::uint8_t>(down_foot));
    archive.write_int32(down_foot_x);
    archive.write_int32(down_foot_y);
    archive.write_int32(normal_render_plane);
    archive.write_string(fixed_text(current_pose.characters.data(),
                                     current_pose.characters.size()));
    // LibreCreatures deviation (row 88): state 3, the angry face, is saved
    // as 2 (sad), the nearest state Skeleton::Serialize @0043ade0 knows.
    // The original reloads the saved state and recomputes it only in world
    // phase 7, once every 16 ticks, so until then a 3 would draw head frame
    // 13 or, with the eyes closed, 26, past the head's frames.  This world
    // reloads as sad and is angry again at the next phase 7.  (As LibreC2e,
    // Jeff Dehut's openc2e port of these fixes, saves it.)
    archive.write_byte(LC_FIX(88) && drive_threshold_state == 3
                           ? std::uint8_t{2}
                           : drive_threshold_state);
    archive.write_byte(eyes_open ? 1 : 0);
    archive.write_byte(sleep_indicator_active ? 1 : 0);
    for (const PoseString& pose : pose_string_table) {
        archive.write_string(fixed_text(pose.characters.data(),
                                        pose.characters.size()));
    }
    for (const auto& gait : gait_animation_table) {
        archive.write_string(fixed_text(gait.data(), gait.size()));
    }
}

CreaturePaletteControls read_creature_palette_controls(Genome& genome) {
    constexpr std::uint8_t kCreatureFamily =
        static_cast<std::uint8_t>(GenomeGeneFamily::creature);
    constexpr std::uint8_t kPigmentSubtype = 6;
    constexpr std::uint8_t kSubtypeModulus = 7;

    CreaturePaletteControls controls{};
    std::array<std::uint32_t, 3> sums{};
    std::array<std::uint32_t, 3> counts{};

    genome.set_cursor(0);
    while (genome.find_next_matching_gene(
        kCreatureFamily, kPigmentSubtype, kSubtypeModulus,
        GenomeStageFilter::ignore)) {
        CreaturePigmentGenePayload pigment{};
        if (!genome.read_payload_record(pigment)) {
            break;
        }

        const std::size_t extension_start = genome.cursor();
        const std::vector<std::uint8_t>& payload = genome.payload();
        const std::uint8_t channel = static_cast<std::uint8_t>(
            pigment.pigment_channel % 3U);
        sums[channel] += pigment.amount;
        ++counts[channel];

        // Native LoadGenome checks the four bytes immediately after the
        // pigment payload for "gext".  A valid extension adds rotation and
        // swap bytes, then advances the scan cursor past all six bytes.
        if (extension_start + 6 <= payload.size()) {
            const std::uint32_t extension_tag =
                static_cast<std::uint32_t>(payload[extension_start]) |
                (static_cast<std::uint32_t>(payload[extension_start + 1])
                 << 8) |
                (static_cast<std::uint32_t>(payload[extension_start + 2])
                 << 16) |
                (static_cast<std::uint32_t>(payload[extension_start + 3])
                 << 24);
            if (extension_tag == kPigmentExtensionTag) {
                controls.hue_rotation = average_palette_control(
                    controls.hue_rotation, payload[extension_start + 4]);
                controls.colour_swap = average_palette_control(
                    controls.colour_swap, payload[extension_start + 5]);
                genome.set_cursor(extension_start + 6);
            }
        }
    }

    for (std::size_t channel = 0; channel < sums.size(); ++channel) {
        controls.pigment_channels[channel] = counts[channel] == 0
                                                 ? 0x80
                                                 : static_cast<std::uint8_t>(
                                                       sums[channel] /
                                                       counts[channel]);
    }
    return controls;
}

Skeleton::Skeleton(SkeletonLifetimeHost* lifetime_host)
    : objects::Object(), lifetime_host_(lifetime_host) {
    initialize_pose_and_motion_state();
}

Skeleton::~Skeleton() {
    if (lifetime_host_ != nullptr) {
        clear_body_parts_and_gallery(*lifetime_host_);
        lifetime_host_->remove_from_renderable_set(*this);
        // The handle is Object's, which `sndl` sets.  A separate Skeleton
        // field shadowed it and stayed -1, so a looping sound on a creature
        // played on after the creature was gone.
        if (continuous_sound_handle() >= 0) {
            lifetime_host_->stop_continuous_sound(continuous_sound_handle());
            clear_continuous_sound_state();
        }
        lifetime_host_->unregister_from_object_registry(*this);
    }
}

void Skeleton::initialize_pose_and_motion_state() {
    body.reset();
    limb_chain_heads.fill(nullptr);
    limb_chain_end_x.fill(0);
    limb_chain_end_y.fill(0);
    sprite_bounds = {};
    previous_sprite_bounds = {};
    current_pose = {};
    target_pose = {};
    pose_string_table = {};
    gait_animation_table = {};
    animation_sequence = {};
    animation_cursor = 0;
    genome_source_filename = 0;
    father_moniker = 0;
    mother_moniker = 0;
    creature_genus_selector = 0;
    body_part_variant_by_index.fill(0);
    body_part_image_index_base.fill(0);
    tail_variant_count = 0;
    facing_direction = FacingDirection::east;
    down_foot = DownFoot::right;
    down_foot_x = 0;
    down_foot_y = 0;
    normal_render_plane = 100;
    boundary_correction_pending = false;
    motion_link = nullptr;
    motion_target_x = 0;
    motion_target_y = 0;
    set_bounds_reference_object(nullptr);
    caos_object_pointer = nullptr;
    // InitializePoseAndMotionState @0043ac70 stores the word 0x0100 at
    // +0x11d: the drive expression starts at 0, the eyes open.
    drive_threshold_state = 0;
    eyes_open = true;
    set_gallery(nullptr);

    // Native InitializePoseAndMotionState @0043ad5c: `OR byte ptr [ESI+9],
    // 0x44` -- Wallbound plus Activatable -- immediately before resetting the
    // animation-sequence cursor.  Creature::initialize_runtime_state then ORs
    // Mouseable, producing the 0x46 that retail-written saves carry on every
    // creature record.  Without Wallbound, UpdateMovementBounds hands back the
    // whole world instead of the room, the floor sits far below the feet, and
    // the foot-swap comparison in update_anchor_and_bounds can never fire.
    merge_bounds_flags(static_cast<objects::Object::BoundsFlags>(
        objects::Object::kUseCurrentMapRoom | objects::Object::kActivatable));

    constexpr std::string_view neutral_pose = "242212212011200";
    auto set_pose = [](PoseString& pose, std::string_view text) {
        for (std::size_t index = 0; index < kPoseStringLength; ++index) {
            pose.characters[index] = text[index];
        }
        pose.nul_terminator = '\0';
    };
    set_pose(current_pose, neutral_pose);
    set_pose(target_pose, neutral_pose);
    for (PoseString& pose : pose_string_table) {
        set_pose(pose, neutral_pose);
    }
    gait_animation_table[0][0] = '1';
    gait_animation_table[0][1] = '3';
    gait_animation_table[0][2] = '1';
    gait_animation_table[0][3] = '4';
    gait_animation_table[0][4] = '1';
    gait_animation_table[0][5] = '5';
    gait_animation_table[0][6] = '1';
    gait_animation_table[0][7] = '6';
    gait_animation_table[0][8] = 'R';
}

namespace {

// The last genus gene that reads whole, or zeros when there is none.
CreatureGenusGenePayload read_last_genus_gene(Genome& genome) {
    constexpr std::uint8_t kCreatureFamily =
        static_cast<std::uint8_t>(GenomeGeneFamily::creature);
    constexpr std::uint8_t kGenusSubtype = 1;
    constexpr std::uint8_t kSubtypeModulus = 7;

    CreatureGenusGenePayload last{};
    genome.set_cursor(0);
    while (genome.find_next_matching_gene(
        kCreatureFamily, kGenusSubtype, kSubtypeModulus,
        GenomeStageFilter::ignore)) {
        CreatureGenusGenePayload payload{};
        if (!genome.read_payload_record(payload)) {
            break;
        }
        last = payload;
    }
    return last;
}

// The native selector is reduced with & 3 (equivalent to modulo 4 for this
// unsigned byte) before it becomes the creature genus.
std::uint8_t genus_selector_of(const CreatureGenusGenePayload& gene) {
    return static_cast<std::uint8_t>(gene.genus_selector & 3U);
}

display::CreatureColourTransform creature_colour_transform(
    const CreaturePaletteControls& controls) {
    return display::make_creature_colour_transform(
        controls.pigment_channels[0], controls.pigment_channels[1],
        controls.pigment_channels[2], controls.hue_rotation,
        controls.colour_swap);
}

} // namespace

void Skeleton::load_genus_identity(Genome& genome) {
    genome_source_filename = genome.source_filename();
    const CreatureGenusGenePayload gene = read_last_genus_gene(genome);
    creature_genus_selector = genus_selector_of(gene);
    mother_moniker = gene.mother_moniker;
    father_moniker = gene.father_moniker;

    // Native LoadGenome @ 0043c800: classifier_base =
    // ((genus + 1) << 16) | ((sex | 0x40000) << 8) -- family 4, genus 1..4,
    // species = the raw sex, 1 male / 2 female.  Object stores those four
    // bytes independently, so this is the equivalent of that expression.
    set_classifier_components(
        0, static_cast<std::uint8_t>(genome.sex()),
        static_cast<std::uint8_t>(creature_genus_selector + 1U), 4);
}

void Skeleton::load_appearance_genes(Genome& genome) {
    const BodyAppearanceSelection selection =
        read_body_appearance_genes(genome);
    body_part_variant_by_index = selection.variant_by_part;
    tail_variant_count = selection.tail_variant_count;
}

bool Skeleton::construct_body_parts(
    const SkeletonBodyBuildServices& services) {
    if (services.gallery == nullptr || body != nullptr) {
        return false;
    }
    for (LimbPart* chain_head : limb_chain_heads) {
        if (chain_head != nullptr) {
            return false;
        }
    }

    if (services.gallery->image_count == 0) {
        return false;
    }

    auto new_limb = [&](BodyPartIndex part, std::uint32_t variant,
                        LimbPart* next) {
        std::unique_ptr<LimbPart> limb =
            create_limb(services.entity_registry);
        if (limb == nullptr) {
            return std::unique_ptr<LimbPart>{};
        }
        limb->attachment_table = load_body_part_attachment_data(
            part, creature_genus_selector, services.sex, services.life_stage,
            variant, services.body_resources);
        // LibreCreatures deviation (row 116): the joints of the shipped
        // creatures, where they do not fit the pictures (joint_tables).
        // Skeleton::LoadGenome @0043c800 looks up a part's picture and its
        // joints separately, each falling back to a younger life stage.  The
        // joints of three old heads are named for stage 3, so from then on
        // the grown norns' heads were hung by the old ones' necks.
        if (LC_FIX(116)) {
            if (part == BodyPartIndex::head &&
                is_old_head_table(limb->attachment_table)) {
                const std::uint32_t picture_stem =
                    resolve_sprite_source(
                        part, creature_genus_selector, services.sex,
                        services.life_stage, variant, genome_source_filename,
                        services.body_resources)
                        .resource.stem;
                const std::uint32_t picture_stage =
                    ((picture_stem >> 16) & 0xffU) - '0';
                if (picture_stage < 3) {
                    limb->attachment_table = load_body_part_attachment_data(
                        part, creature_genus_selector, services.sex,
                        static_cast<GenomeLifeStage>(picture_stage), variant,
                        services.body_resources);
                }
            }
            correct_shipped_joints(
                joint_picture_sizes(
                    *services.gallery,
                    services.image_index_base[body_part_number(part)]),
                limb->attachment_table);
        }
        limb->next_in_chain = next;
        limb->configure_render_state(
            services.gallery,
            services.image_index_base[body_part_number(part)],
            services.normal_render_plane);
        return limb;
    };

    std::unique_ptr<Body> new_body =
        create_body(services.entity_registry);
    if (new_body == nullptr ||
        !new_body->load_attachment_table(
            creature_genus_selector,
            services.sex, services.life_stage,
            body_part_variant_by_index[body_part_number(BodyPartIndex::body)],
            services.body_resources)) {
        return false;
    }
    if (LC_FIX(116)) {  // as the limbs' above
        correct_shipped_joints(
            joint_picture_sizes(
                *services.gallery,
                services.image_index_base[body_part_number(
                    BodyPartIndex::body)]),
            new_body->attachment_table);
    }
    new_body->configure_render_state(
        services.gallery,
        services.image_index_base[body_part_number(BodyPartIndex::body)],
        services.normal_render_plane);

    // Allocation order is deliberately distal-first because the native code
    // then prepends each proximal node to the stored chain head.
    std::array<std::unique_ptr<LimbPart>, 14> new_limbs{};
    new_limbs[body_part_number(BodyPartIndex::head)] =
        new_limb(BodyPartIndex::head,
                 body_part_variant_by_index[body_part_number(
                     BodyPartIndex::head)], nullptr);

    new_limbs[body_part_number(BodyPartIndex::right_foot)] =
        new_limb(BodyPartIndex::right_foot,
                 body_part_variant_by_index[body_part_number(
                     BodyPartIndex::right_foot)], nullptr);
    new_limbs[body_part_number(BodyPartIndex::right_shin)] =
        new_limb(BodyPartIndex::right_shin,
                 body_part_variant_by_index[body_part_number(
                     BodyPartIndex::right_shin)],
                 new_limbs[body_part_number(BodyPartIndex::right_foot)].get());
    new_limbs[body_part_number(BodyPartIndex::right_thigh)] =
        new_limb(BodyPartIndex::right_thigh,
                 body_part_variant_by_index[body_part_number(
                     BodyPartIndex::right_thigh)],
                 new_limbs[body_part_number(BodyPartIndex::right_shin)].get());

    new_limbs[body_part_number(BodyPartIndex::left_foot)] =
        new_limb(BodyPartIndex::left_foot,
                 body_part_variant_by_index[body_part_number(
                     BodyPartIndex::left_foot)], nullptr);
    new_limbs[body_part_number(BodyPartIndex::left_shin)] =
        new_limb(BodyPartIndex::left_shin,
                 body_part_variant_by_index[body_part_number(
                     BodyPartIndex::left_shin)],
                 new_limbs[body_part_number(BodyPartIndex::left_foot)].get());
    new_limbs[body_part_number(BodyPartIndex::left_thigh)] =
        new_limb(BodyPartIndex::left_thigh,
                 body_part_variant_by_index[body_part_number(
                     BodyPartIndex::left_thigh)],
                 new_limbs[body_part_number(BodyPartIndex::left_shin)].get());

    new_limbs[body_part_number(BodyPartIndex::left_radius)] =
        new_limb(BodyPartIndex::left_radius,
                 body_part_variant_by_index[body_part_number(
                     BodyPartIndex::left_radius)], nullptr);
    new_limbs[body_part_number(BodyPartIndex::left_humerus)] =
        new_limb(BodyPartIndex::left_humerus,
                 body_part_variant_by_index[body_part_number(
                     BodyPartIndex::left_humerus)],
                 new_limbs[body_part_number(BodyPartIndex::left_radius)].get());

    new_limbs[body_part_number(BodyPartIndex::right_radius)] =
        new_limb(BodyPartIndex::right_radius,
                 body_part_variant_by_index[body_part_number(
                     BodyPartIndex::right_radius)], nullptr);
    new_limbs[body_part_number(BodyPartIndex::right_humerus)] =
        new_limb(BodyPartIndex::right_humerus,
                 body_part_variant_by_index[body_part_number(
                     BodyPartIndex::right_humerus)],
                 new_limbs[body_part_number(BodyPartIndex::right_radius)].get());

    if (tail_variant_count != 0) {
        new_limbs[body_part_number(BodyPartIndex::tail_root)] =
            new_limb(BodyPartIndex::tail_root, 0, nullptr);
        new_limbs[body_part_number(BodyPartIndex::tail_tip)] =
            new_limb(BodyPartIndex::tail_tip, 0,
                     new_limbs[body_part_number(BodyPartIndex::tail_root)].get());
    }

    constexpr std::array<BodyPartIndex, 12> required_parts{
        BodyPartIndex::head,
        BodyPartIndex::body,
        BodyPartIndex::left_thigh,
        BodyPartIndex::left_shin,
        BodyPartIndex::left_foot,
        BodyPartIndex::right_thigh,
        BodyPartIndex::right_shin,
        BodyPartIndex::right_foot,
        BodyPartIndex::left_humerus,
        BodyPartIndex::left_radius,
        BodyPartIndex::right_humerus,
        BodyPartIndex::right_radius};
    for (BodyPartIndex part : required_parts) {
        if (part != BodyPartIndex::body &&
            new_limbs[body_part_number(part)] == nullptr) {
            return false;
        }
    }
    if (tail_variant_count != 0 &&
        (new_limbs[body_part_number(BodyPartIndex::tail_root)] == nullptr ||
         new_limbs[body_part_number(BodyPartIndex::tail_tip)] == nullptr)) {
        return false;
    }

    body_part_image_index_base = services.image_index_base;
    normal_render_plane = services.normal_render_plane;
    set_gallery(services.gallery);
    body = std::move(new_body);
    // The chain links are non-owning by design. Transfer every node before
    // the temporary owners leave scope; SkeletonLifetimeHost later walks the
    // links and destroys each node exactly once.
    std::array<LimbPart*, 14> built_limbs{};
    for (std::unique_ptr<LimbPart>& limb : new_limbs) {
        built_limbs[static_cast<std::size_t>(&limb - new_limbs.data())] =
            limb.get();
        (void)limb.release();
    }
    limb_chain_heads[0] = built_limbs[body_part_number(BodyPartIndex::head)];
    limb_chain_heads[1] =
        built_limbs[body_part_number(BodyPartIndex::left_thigh)];
    limb_chain_heads[2] =
        built_limbs[body_part_number(BodyPartIndex::right_thigh)];
    limb_chain_heads[3] =
        built_limbs[body_part_number(BodyPartIndex::left_humerus)];
    limb_chain_heads[4] =
        built_limbs[body_part_number(BodyPartIndex::right_humerus)];
    limb_chain_heads[5] = tail_variant_count == 0
                              ? nullptr
                              : built_limbs[body_part_number(BodyPartIndex::tail_tip)];
    return true;
}

std::vector<display::ImageEdge> Skeleton::read_missing_edges(
    BodyPartIndex part, display::Gallery& pictures,
    const display::SpriteFileSearchPaths& paths, const Genome& genome,
    const SkeletonSpriteBuildServices& services) const {
    const std::uint32_t number = body_part_number(part);
    const std::uint32_t other_limb = kOtherLimbs[number];
    // A gallery that is already in use for the file can have another count.
    std::vector<display::ImageEdge> edges(std::min<std::size_t>(
        pictures.image_count, kBodyPartSpriteFrameCounts[number]));
    for (std::size_t index = 0; index < edges.size(); ++index) {
        display::Image& image = pictures.images[index];
        const std::uint8_t* const pixels =
            image.get_pixel_data(services.pixel_cache, services.sprite_files,
                                 paths, services.binary_files);
        const CutPicture* const cut =
            find_cut_picture(pixels, image.width(), image.height());
        if (cut == nullptr) {
            edges[index] = read_edge_pieces(
                find_edge_pieces(pixels, image.width(), image.height()),
                image.height(), kBodyPartSpriteFrameCounts[number], services);
            continue;
        }
        display::SpriteFileId whole_file = pictures.sprite_file_id;
        display::SpriteFileSearchPaths whole_paths = paths;
        if (other_limb != number) {
            // If the other limb has no file, or one that cannot be read, the
            // body is not built, now or when its turn comes.
            const SpriteSourceResolution source = resolve_sprite_source(
                static_cast<BodyPartIndex>(other_limb), creature_genus_selector,
                genome.sex(), genome.life_stage(),
                body_part_variant_by_index[other_limb], genome_source_filename,
                services.body_resources);
            if (source.resource.stem == 0) {
                break;
            }
            whole_file = source.resource.stem;
            whole_paths = {source.directory, source.directory};
        }
        const PartPicture whole = read_part_picture(
            whole_file, kBodyPartSpriteFrameCounts[other_limb], cut->number,
            whole_paths, services);
        edges[index] = missing_edge(*cut, image.width(), image.height(),
                                    whole.pixels.data(), whole.width,
                                    whole.height);
    }
    return edges;
}

bool Skeleton::build_creature_sprite_gallery(
    Genome& genome, const SkeletonSpriteBuildServices& services) {
    if (this->gallery() != nullptr || genome_source_filename == 0) {
        return false;
    }

    const std::size_t part_count = tail_variant_count == 0 ? 12 : 14;
    std::array<std::uint8_t, 14> image_index_base{};
    std::uint32_t expected_frame_count = 0;
    for (std::size_t part = 0; part < part_count; ++part) {
        image_index_base[part] =
            static_cast<std::uint8_t>(expected_frame_count);
        expected_frame_count += kBodyPartSpriteFrameCounts[part];
    }

    const CreaturePaletteControls controls =
        read_creature_palette_controls(genome);
    display::PaletteRemapTable palette_remap{};
    display::build_creature_palette_remap(
        palette_remap, services.palette, controls.pigment_channels[0],
        controls.pigment_channels[1], controls.pigment_channels[2],
        controls.hue_rotation, controls.colour_swap,
        services.palette_build_count);

    // A selected Windows world normally owns its Images directory. A new
    // document can reach LoadGenome before that secondary directory has been
    // created, though; do not leave a live creature with no gallery merely
    // because the preferred output tree was unavailable.
    std::string output_directory(services.secondary_image_directory);
    std::unique_ptr<display::SpriteIndexOutputFile> output;
    if (!output_directory.empty()) {
        output = services.output_files.open_for_create(
            display::sprite_index_path(output_directory, genome_source_filename));
    }
    if (output == nullptr &&
        services.primary_image_directory != services.secondary_image_directory &&
        !services.primary_image_directory.empty()) {
        output_directory.assign(services.primary_image_directory);
        output = services.output_files.open_for_create(
            display::sprite_index_path(output_directory, genome_source_filename));
    }
    if (output == nullptr) {
        return false;
    }

    display::SpriteIndexWriter writer(*output, expected_frame_count);
    if (!writer.begin()) {
        return false;
    }
    display::DerivedGallery derived;
    std::vector<display::ImageEdge> edges(expected_frame_count);

    // LibreCreatures deviations: some pictures get pixels out of other ones
    // (part_pictures), an upper arm for the sheet at its outline (row 120),
    // heads for the holes in their eyes (row 123), a thigh for its outline (row
    // 124), a forearm for a patch in another colour (row 125) and heads for
    // what their lids show of the open eyes (row 126), for a younger norn's
    // face (row 127) and for the colour of the eyes (row 128).
    const std::pair<int, bool> patch_switches[] = {
        {120, LC_FIX(120)}, {123, LC_FIX(123)}, {124, LC_FIX(124)},
        {125, LC_FIX(125)}, {126, LC_FIX(126)}, {127, LC_FIX(127)},
        {128, LC_FIX(128)}};
    std::vector<int> patch_rows;
    for (const auto& [row, fixed] : patch_switches) {
        if (fixed) {
            patch_rows.push_back(row);
        }
    }

    for (std::size_t part_number = 0; part_number < part_count;
         ++part_number) {
        const BodyPartIndex part = static_cast<BodyPartIndex>(part_number);
        const SpriteSourceResolution source = resolve_sprite_source(
            part, creature_genus_selector, genome.sex(), genome.life_stage(),
            body_part_variant_by_index[part_number], genome_source_filename,
            services.body_resources);
        // LibreCreatures deviation: when no file of the part exists for any
        // variant, stage or sex (genus 2 or 3 from a mutated genus gene; a
        // tail part from a mutated appearance gene, as the CE data has no
        // tail art), native LoadGenome @0043c800 goes on with file id 0,
        // takes the image folder itself as the sprite file, and its CFile
        // throws.  Here the load stops and fails (row 84).
        if (source.resource.stem == 0) {
            return false;
        }
        derived.parts.push_back({source.resource.stem, source.directory,
                                 image_index_base[part_number],
                                 kBodyPartSpriteFrameCounts[part_number]});

        // Use the resolved directory for both sides of this search.  This
        // preserves the native directory decision even when the same stem is
        // present in both image roots, while SpriteFileCache still owns the
        // bounded open-file cache.
        const display::SpriteFileSearchPaths source_paths{
            source.directory, source.directory};
        display::Gallery* source_gallery = nullptr;
        bool append_succeeded = false;
        try {
            source_gallery = display::acquire_gallery(
                source.resource.stem, 0,
                kBodyPartSpriteFrameCounts[part_number], false,
                source_paths.secondary_image_directory,
                source_paths.primary_image_directory, services.gallery_host,
                services.gallery_registry);
            // LibreCreatures deviation (row 122): what the cut pictures lack
            // is read here, as the writer below recolours the pictures in
            // place.
            if (LC_FIX(122) && source_gallery != nullptr) {
                std::vector<display::ImageEdge> missing = read_missing_edges(
                    part, *source_gallery, source_paths, genome, services);
                std::move(missing.begin(), missing.end(),
                          edges.begin() + image_index_base[part_number]);
            }
            // LibreCreatures deviation (row 88): the head's angry frames, 12
            // and 25, are shown only with row 88.  One stock head file
            // (A020.spr) paints their background in opaque black, so it is
            // cleared here, in the creature's own sprite file; the stock
            // file is not changed.
            static const std::vector<std::uint32_t> kAngryHeadFrames{12, 25};
            const bool repair_angry_frames =
                LC_FIX(88) && part == BodyPartIndex::head;
            std::vector<std::vector<PatchPixel>> patches;
            if (source_gallery != nullptr && !patch_rows.empty()) {
                patches = read_picture_patches(
                    patch_rows, *source_gallery,
                    kBodyPartSpriteFrameCounts[part_number], source_paths,
                    services);
            }
            // LibreCreatures deviation (row 120): some shipped pictures have
            // stray pixels beside the drawing (part_pictures).  The creature's
            // own sprite file is written without them, and with the pixels
            // that it gets.
            const auto repair_picture = [&patches](std::uint32_t number,
                                                   std::uint8_t* pixels,
                                                   int width, int height) {
                if (LC_FIX(120)) {
                    clear_stray_marks(pixels, width, height);
                }
                if (pixels != nullptr && number < patches.size()) {
                    for (const PatchPixel& pixel : patches[number]) {
                        pixels[pixel.at] = pixel.colour;
                    }
                }
            };
            append_succeeded =
                source_gallery != nullptr && writer.append_gallery_frames(
                    *source_gallery, palette_remap, services.pixel_cache,
                    services.sprite_files, source_paths,
                    services.binary_files,
                    repair_angry_frames ? &kAngryHeadFrames : nullptr,
                    repair_picture);
        } catch (const std::exception&) {
            if (source_gallery != nullptr) {
                services.gallery_lifetime_host.release_gallery(*source_gallery);
            }
            return false;
        }

        if (source_gallery != nullptr) {
            services.gallery_lifetime_host.release_gallery(*source_gallery);
        }
        if (!append_succeeded) {
            return false;
        }
    }

    if (!writer.finish()) {
        return false;
    }

    // The body sprite file was just rewritten; a kept gallery of the old
    // file would show the creature as it was.
    services.gallery_registry.forget_retired_galleries(genome_source_filename);
    display::Gallery* final_gallery = nullptr;
    try {
        const std::string_view alternate_output_directory =
            output_directory == services.primary_image_directory
                ? services.secondary_image_directory
                : services.primary_image_directory;
        final_gallery = display::acquire_gallery(
            genome_source_filename, 0, expected_frame_count, false,
            output_directory, alternate_output_directory, services.gallery_host,
            services.gallery_registry);
    } catch (const std::exception&) {
        return false;
    }
    if (final_gallery == nullptr) {
        return false;
    }

    body_part_image_index_base = image_index_base;
    set_gallery(final_gallery);
    // LibreCreatures deviation (row 122): the edges are drawn beside the
    // pictures, in the creature's colours.  The creature's file and the
    // pictures' sizes, which its world keeps, stay native's.
    for (std::uint32_t index = 0;
         index < std::min(final_gallery->image_count, expected_frame_count);
         ++index) {
        for (std::uint8_t& pixel : edges[index].pixels) {
            pixel = palette_remap.remapped_palette_index[pixel];
        }
        final_gallery->images[index].set_edge(std::move(edges[index]));
    }
    if (services.image_tiers != nullptr) {
        derived.colour = creature_colour_transform(controls);
        services.image_tiers->set_derived_gallery(genome_source_filename,
                                                  std::move(derived));
    }
    return true;
}

bool Skeleton::load_genome(
    Genome& genome, const SkeletonSpriteBuildServices& services,
    SkeletonRenderPlaneHost& render_plane_host,
    objects::ObjectSoundPlaybackHost& sound_host) {
    // Native LoadGenome starts by invalidating the shared SPR file cache and
    // deleting the prior body/gallery graph.  The lifetime host is the
    // application-owned implementation of those release operations.
    lifetime_host_ = &services.gallery_lifetime_host;
    services.sprite_files.clear();
    clear_body_parts_and_gallery(services.gallery_lifetime_host);

    load_genus_identity(genome);
    load_appearance_genes(genome);
    if (!build_creature_sprite_gallery(genome, services)) {
        return false;
    }

    select_normal_render_plane(render_plane_host);

    const SkeletonBodyBuildServices body_services{
        services.body_resources,
        services.entity_registry,
        this->gallery(),
        genome.sex(),
        genome.life_stage(),
        body_part_image_index_base,
        normal_render_plane};
    if (construct_body_parts(body_services)) {
        apply_pose_string(
            std::string_view(current_pose.characters.data(),
                            kPoseStringLength),
            sound_host);
        return true;
    }

    // build_creature_sprite_gallery commits only the final gallery before
    // body construction. Release that reference on the failed transaction;
    // no partially committed limb graph exists here.
    if (this->gallery() != nullptr) {
        services.gallery_lifetime_host.release_gallery(*this->gallery());
        set_gallery(nullptr);
    }
    body_part_image_index_base.fill(0);
    return false;
}

void Skeleton::select_normal_render_plane(SkeletonRenderPlaneHost& host) {
    constexpr std::uint32_t kPlaneRange = 0x7d1U;
    constexpr int kPlaneMinimum = 1000;
    constexpr int kConflictWidth = 8;
    // LibreCreatures deviation (row 89, a guard): Skeleton::LoadGenome
    // @0043c800 draws again, with no limit, while another creature's plane
    // is 0-8 above the draw.  The range has 2001 planes, so once about 223
    // creatures fill it every draw conflicts and the game hangs at the next
    // birth or life stage.  After kMaxDraws the last draw is kept, sharing
    // planes.  Below that, every draw and the plane chosen are native's.
    // From LibreC2e (Jeff Dehut), whose Creature::choose_plane has the limit.
    constexpr int kMaxDraws = 1000;

    for (int draw = 1;; ++draw) {
        const int candidate = static_cast<int>(
            host.next_random_value() % kPlaneRange) + kPlaneMinimum;
        bool conflicts = false;
        for (std::size_t index = 0; index < host.creature_count(); ++index) {
            objects::Object* object = host.creature_at(index);
            if (object == nullptr || object == this) {
                continue;
            }
            const int object_plane = object->render_plane();
            if (object_plane >= candidate &&
                object_plane <= candidate + kConflictWidth) {
                conflicts = true;
                break;
            }
        }
        if (!conflicts || draw >= kMaxDraws) {
            normal_render_plane = candidate;
            return;
        }
    }
}

void Skeleton::update_limb_frames_for_pose() {
    if (body == nullptr) {
        return;
    }
    // Skeleton::UpdateLimbFramesForPose @0043b8f0 indexes a 24-byte signed
    // table at 0045ac70 as [facing * 6 + chain].  The chains are, in order,
    // head, left leg, right leg, left arm, right arm, tail; the head always
    // sits three planes in front of the body, and facing east or west pushes
    // that side's far limbs one plane behind it.  This used to be a
    // zero-initialised Skeleton member that nothing ever wrote, so every
    // chain drew at the body's own plane: the head never came forward and no
    // limb ever went behind.
    static constexpr std::int8_t
        kPoseChainRenderPlaneOffsets[4][kLimbChainCount] = {
            { 3,  1,  1,  1,  1,  1},  // north
            { 3,  1,  1,  1,  1, -1},  // south
            { 3, -1,  1, -1,  1,  0},  // east  -- left limbs behind
            { 3,  1, -1,  1, -1,  0},  // west  -- right limbs behind
        };

    const std::size_t facing =
        static_cast<std::size_t>(facing_direction) % 4u;
    for (std::size_t chain = 0; chain < kLimbChainCount; ++chain) {
        int render_offset = kPoseChainRenderPlaneOffsets[facing][chain];
        // The native fixes the step's direction once, from the initial
        // offset's sign, rather than re-testing it per limb.
        const int step = render_offset < 0 ? -1 : 1;
        for (LimbPart* limb = limb_chain_heads[chain]; limb != nullptr;
             limb = limb->next_in_chain) {
            limb->set_render_plane(body->render_plane() + render_offset);
            render_offset += step;
        }
    }
}

void Skeleton::restore_normal_render_plane() {
    if (body == nullptr) {
        return;
    }
    body->set_render_plane(normal_render_plane);
    update_limb_frames_for_pose();
}

bool Skeleton::is_stranded_on_foreign_render_plane() const {
    return body != nullptr && bounds_mode() == BoundsMode::default_world &&
           bounds_reference_object() == nullptr &&
           body->render_plane() != normal_render_plane;
}

void Skeleton::clear_body_parts_and_gallery(
    SkeletonLifetimeHost& lifetime_host) {
    for (LimbPart*& chain_head : limb_chain_heads) {
        LimbPart* limb = chain_head;
        chain_head = nullptr;
        while (limb != nullptr) {
            LimbPart* next = limb->next_in_chain;
            limb->next_in_chain = nullptr;
            lifetime_host.destroy_limb(*limb);
            limb = next;
        }
    }
    body.reset();
    if (this->gallery() != nullptr) {
        lifetime_host.release_gallery(*this->gallery());
        set_gallery(nullptr);
    }
}

std::uint32_t Skeleton::select_target_pose_for_motion(
    bool force_interaction_pose) {
    if (motion_link == nullptr || motion_target_y > down_foot_y) {
        return 0xffffffffU;
    }
    // Native 0043bf73: the link is already this creature's (its bounds
    // reference is this creature, as for a carried object).
    if (motion_link->bounds_reference_object() == this) {
        return 1;
    }

    // Native @0043bf8f divides the signed offset by 0x12 and, when the
    // quotient is negative, divides again by -0x12 (IMUL 0xc71c71c7), so a
    // target to the left picks the same column as one at the same distance
    // to the right.
    const int pose_column = std::min(
        std::abs(motion_target_x - down_foot_x) / 0x12, 2);
    const int pose_row = std::clamp(floor_divide(down_foot_y - motion_target_y,
                                                0x12),
                                      0, 3);
    animation_sequence[0] = '\0';
    animation_cursor = 0;

    PoseString pose =
        pose_from_table(static_cast<std::size_t>(pose_column * 4 + pose_row));
    if (force_interaction_pose) {
        pose.characters[1] = '4';
    }
    return set_target_pose_string(std::string_view(
               pose.characters.data(), kPoseStringLength))
        ? 1U
        : 0U;
}

std::uint32_t Skeleton::select_target_pose_for_motion_guarded(
    bool force_interaction_pose) {
    const int horizontal_delta = down_foot_x - motion_target_x;
    if (std::abs(horizontal_delta) > 0x36) {
        return 0xffffffffU;
    }
    const std::uint32_t result =
        select_target_pose_for_motion(force_interaction_pose);
    // LibreCreatures deviation.  SelectTargetPoseForMotion @0043bf40 gives
    // up on a target below the creature's foot, but takes any target above
    // it, however high, as reached: the pose row only clamps to the highest
    // reaching pose.  A creature could therefore get, push or eat an object
    // far over its head ("telekinetic creatures").  `touc` (the only caller
    // without the forced interaction pose; `poin` only points) now gives up
    // the same way once the creature has stretched up and still does not
    // reach the object.  (original-bugs.md row 93)
    if (LC_FIX(93) && !force_interaction_pose && result == 1 &&
        !motion_target_is_within_reach()) {
        return 0xffffffffU;
    }
    return result;
}

bool Skeleton::motion_target_is_within_reach() const {
    // Called once the reaching pose is reached, so the sprite bounds are the
    // stretched creature, hands up.  The object must come down to within one
    // row of the reaching pose table (the 0x12-pixel height steps of
    // select_target_pose_for_motion) of the top of those bounds.  With that
    // margin the food and drink the stock world sets on the tables, the
    // stove, the shelves and the lemon tree stay within reach of a creature
    // of any life stage; only the hootch on top of the pianola, over an
    // adult's head, is left to adolescents and adults.  LibreFixes offers
    // two other margins: none (strict; then even an adult misses that
    // hootch) and two rows (generous; then every life stage reaches it).
    if (motion_link == nullptr ||
        motion_link->bounds_reference_object() == this) {
        return true;
    }
    world::WorldRect target_bounds{};
    if (!motion_link->get_bounds(&target_bounds)) {
        return true;
    }
    int reach_above_sprite = 0x12;
    switch (common::compat_choice(93)) {
    case common::kReachStrict:
        reach_above_sprite = 0;
        break;
    case common::kReachGenerous:
        reach_above_sprite = 0x24;
        break;
    default:
        break;
    }
    return target_bounds.max_y >= sprite_bounds.min_y - reach_above_sprite;
}

bool Skeleton::body_sprites_are_rebuilt_at_load(
    std::string_view image_directory, BodySpriteFileHost& file_host) const {
    if (this->gallery() == nullptr || this->gallery()->image_count == 0) {
        return false;
    }
    if (!file_host.sprite_file_opens(file_host.body_sprite_path(
            image_directory, genome_source_filename))) {
        // Deliberate deviation.  Native reaches its landing pad with the
        // rebuild flag still clear when the file will not open, which leaves
        // a creature whose generated .spr was deleted with no body sprites at
        // all -- it loads, walks and breeds, but is invisible, and nothing
        // ever restores it.  The file is derived from the genome, so rebuild
        // it here instead.  (original-bugs.md row 16)
        return LC_FIX(16);
    }
    // ValidateBodySprites @00408080 means to rebuild only a file that differs
    // from the gallery in its number of frames or in the first frame's size.
    // But it reads that width and height (two bytes each) into dwords it
    // never clears (EBP-0x20, EBP-0x24) and compares the dwords.  On this
    // path their upper halves hold palette colours that
    // InitializeGamePalette @00430b10 left on the stack, so the sizes always
    // differ and every file is rebuilt.  The game depends on it: the file is
    // written again at every life stage, the world only when it is saved, and
    // the files of two life stages can agree in all that is compared.
    return true;
}

bool Skeleton::references_object(objects::Object* object) const {
    // CanBeDestroyed asks every registered object this before a parked
    // object is deleted at save.  Without the owner's attention records a
    // norn still attending eaten food reported "not referenced", the food
    // was freed, and the attention record was left dangling.
    if (reference_owner_ != nullptr &&
        reference_owner_->owner_references_object(object)) {
        return true;
    }
    return motion_link == object || bounds_reference_object() == object ||
           caos_object_pointer == object || objects::Object::references_object(object);
}

void Skeleton::clear_references_to(objects::Object* object) {
    // The owning creature goes first, while the motion link still names the
    // object: it has to know the object was the one it attended to, to reset
    // its attention (Creature::clear_references_to_object).
    if (reference_owner_ != nullptr) {
        reference_owner_->owner_clear_references_to(object);
    }
    if (motion_link == object) {
        motion_link = nullptr;
    }
    if (bounds_reference_object() == object) {
        set_bounds_reference_object(nullptr);
    }
    if (caos_object_pointer == object) {
        caos_object_pointer = nullptr;
    }
    objects::Object::clear_references_to(object);
}

char* Skeleton::parse_animation_sequence(char* sequence_text,
                                         const char* sequence_end) {
    animation_cursor = 0;
    std::size_t write_index = 0;
    char* read_cursor = sequence_text + 1;

    // Skeleton::ParseAnimationSequence @0043beb0 copies up to the ']' into
    // the 32-byte buffer at +0xa8 without a limit, then writes the
    // terminator.  32 characters fill the buffer and the terminator lands on
    // the cursor field that follows it (+0xc8), which the parser then resets,
    // so a 32-character sequence works.  From 33 characters the original
    // writes sequence bytes over its own cursor and the object beyond it;
    // here such a sequence is refused, as is a missing ']'.  A full buffer
    // has no terminator: the end of the buffer ends the sequence
    // (is_animation_sequence_complete).
    while (read_cursor < sequence_end && *read_cursor != ']') {
        if (write_index == animation_sequence.size()) {
            return nullptr;
        }
        animation_sequence[write_index++] = *read_cursor++;
    }
    if (read_cursor >= sequence_end) {
        return nullptr;
    }
    if (write_index < animation_sequence.size()) {
        animation_sequence[write_index] = '\0';
    }
    animation_cursor = 0;

    // Keep the native parser's delimiter-stepping convention for callers
    // that continue parsing the enclosing animation text.
    return read_cursor + 2;
}

char* Skeleton::parse_image_sequence(char* sequence_text,
                                     const char* sequence_end,
                                     int part_index) {
    // The native Skeleton override receives the Object part index but does
    // not use it: a creature ANIM sequence belongs to the whole skeleton.
    (void)part_index;
    return parse_animation_sequence(sequence_text, sequence_end);
}

bool Skeleton::is_animation_sequence_complete() const {
    return animation_cursor >= animation_sequence.size() ||
           animation_sequence[animation_cursor] == '\0';
}

bool Skeleton::image_sequence_is_empty(int part_index) const {
    // See parse_image_sequence: this is the creature implementation of the
    // Object OVER query, not the Entity/part implementation.
    (void)part_index;
    return is_animation_sequence_complete();
}

bool Skeleton::set_relative_image_index(objects::CaosValue relative_index,
                                        int part_index) {
    // Native adds 0x12 then multiplies by 16 relative to the OBJECT base.
    // That is the pose table's byte offset (0x120), not eighteen entries
    // to skip in this source-level array.
    (void)part_index;
    const auto requested_pose = static_cast<std::int32_t>(relative_index);
    const auto pose_table_index = requested_pose;
    if (pose_table_index < 0 ||
        pose_table_index >= static_cast<std::int32_t>(kPoseTableEntryCount)) {
        return false;
    }

    animation_sequence[0] = '\0';
    animation_cursor = 0;
    const PoseString pose =
        pose_from_table(static_cast<std::size_t>(pose_table_index));
    return set_target_pose_string(
        std::string_view(pose.characters.data(), kPoseStringLength));
}

void Skeleton::set_target_pose_from_table_index(std::size_t pose_table_index) {
    animation_sequence[0] = '\0';
    animation_cursor = 0;
    const PoseString pose = pose_from_table(pose_table_index);
    set_target_pose_string(
        std::string_view(pose.characters.data(), kPoseStringLength));
}

namespace {

// Pose 6 as every shipped genome has it, and with its lost character back.
constexpr char kShippedPose6[] = "?12112110123XXX";
constexpr char kRestoredPose6[] = "?121121120123XX";

} // namespace

PoseString Skeleton::pose_from_table(std::size_t pose_table_index) const {
    PoseString pose = pose_string_table[pose_table_index];
    // LibreCreatures deviation (original-bugs.md row 133).  Poses 4 to 7 are
    // the reaching poses for a link 18 to 35 pixels from the standing foot
    // (SelectTargetPoseForMotion @0043bf40); pose 6 is the one for a link 36
    // to 53 pixels above it.  In every shipped genome it is fourteen
    // characters and a fill: the last digit of the second leg is missing,
    // so each digit after it sits one place early.  That leg's foot takes
    // the first digit of the arms, the first arm the next two, and the
    // forearm of the second, the reaching arm, is left as it was: the only
    // pose of the hundred with an undriven part other than the tail.  The
    // creature reaches with a foot on tiptoe and its body lifted by it.
    //
    // With the digit back the pose lies between poses 5 and 7 in every
    // part.  Only this exact text is replaced, and only as it is read: the
    // table, the genome and saved worlds keep the shipped text, and a pose 6
    // that differs from it is the creature's own.
    if (LC_FIX(133) && pose_table_index == 6 &&
        std::equal(pose.characters.begin(), pose.characters.end(),
                   kShippedPose6)) {
        std::copy_n(kRestoredPose6, kPoseStringLength,
                    pose.characters.begin());
    }
    return pose;
}

bool Skeleton::set_target_pose_string(std::string_view target_pose_text) {
    bool differs = false;
    const std::size_t copy_length =
        std::min(target_pose_text.size(), kPoseStringLength);
    for (std::size_t index = 0; index < kPoseStringLength; ++index) {
        const char incoming = index < copy_length ? target_pose_text[index] : '\0';
        if (target_pose.characters[index] != incoming) {
            differs = true;
        }
        target_pose.characters[index] = incoming;
    }
    target_pose.nul_terminator = '\0';

    if (differs) {
        return false;
    }
    return is_pose_at_target();
}

bool Skeleton::is_pose_at_target() const {
    for (std::size_t index = 0; index < kPoseStringLength; ++index) {
        if (!pose_target_character_matches(current_pose.characters[index],
                                           target_pose.characters[index])) {
            return false;
        }
    }
    return true;
}

void Skeleton::apply_pose_string(
    std::string_view pose_text,
    objects::ObjectSoundPlaybackHost& sound_host) {
    // The native routine consumes exactly fifteen bytes.  Callers obtain
    // these from a PoseString or a genome gait expansion, so retaining the
    // fixed-width contract keeps the recovered field layout visible.
    if (pose_text.size() < kPoseStringLength) {
        return;
    }

    if (pose_text[0] != 'X') {
        facing_direction = static_cast<FacingDirection>(pose_text[0] - '0');
        update_limb_frames_for_pose();
    }
    if (pose_text[2] != 'X' && body != nullptr) {
        body->pose_frame_index =
            static_cast<std::uint8_t>(pose_text[2] - '0');
    }

    for (std::size_t chain = 0; chain < kLimbChainCount; ++chain) {
        LimbPart* limb = limb_chain_heads[chain];
        for (int limb_index = 0;
             limb != nullptr && limb_index < kPoseChainLengths[chain];
             ++limb_index, limb = limb->next_in_chain) {
            const char pose_character =
                pose_text[static_cast<std::size_t>(kPoseChainOffsets[chain] +
                                                    limb_index)];
            if (pose_character != 'X') {
                limb->pose_frame_index = static_cast<std::uint8_t>(
                    pose_character - '0');
            }
        }
    }

    update_anchor_and_bounds(sound_host);

    // Three five-character groups cover all fifteen pose components.  The
    // executable merges only concrete characters; 'X' means retain the
    // component already held in current_pose.
    for (std::size_t group = 0; group < 3; ++group) {
        const std::size_t source = group * 5;
        const std::size_t destination = group * 5;
        for (std::size_t component = 0; component < 5; ++component) {
            if (pose_text[source + component] != 'X') {
                current_pose.characters[destination + component] =
                    pose_text[source + component];
            }
        }
    }
}

void Skeleton::update_anchor_and_bounds(
    objects::ObjectSoundPlaybackHost& sound_host) {
    recompute_body_part_layout();

    // The native check examines the opposite leg's endpoint.  With the
    // recovered enum values (left=0, right=1), that endpoint is
    // (down_foot == left) + 1, while RecomputeBodyPartLayout anchors from the
    // currently selected leg at index (down_foot != left) + 1.
    const std::size_t opposite_leg =
        static_cast<std::size_t>(down_foot == DownFoot::left) + 1;
    if (movement_bounds().max_y < limb_chain_end_y[opposite_leg]) {
        down_foot_x = limb_chain_end_x[opposite_leg];
        down_foot_y = movement_bounds().max_y;
        down_foot = down_foot == DownFoot::left ? DownFoot::right
                                                : DownFoot::left;
        recompute_body_part_layout();
        play_sound_effect(0x70657473U, 0, false, sound_host);
    }

    const int sprite_max_x = sprite_bounds.max_x;
    const int movement_max_x = movement_bounds().max_x;
    const int sprite_min_x = sprite_bounds.min_x;
    const int movement_min_x = movement_bounds().min_x;
    int horizontal_correction = 0;

    if (movement_max_x < sprite_max_x) {
        horizontal_correction = movement_max_x - sprite_max_x;
        boundary_correction_pending = true;
        if (movement_min_x > sprite_min_x + horizontal_correction) {
            const int combined_correction_sum =
                (horizontal_correction - sprite_min_x) + movement_min_x;
            boundary_correction_pending = false;
            horizontal_correction = combined_correction_sum / 2;
        }
    } else {
        if (movement_min_x <= sprite_min_x) {
            return;
        }
        boundary_correction_pending = true;
        horizontal_correction = movement_min_x - sprite_min_x;
        if (sprite_max_x + horizontal_correction > movement_max_x) {
            const int combined_correction_sum =
                horizontal_correction + (movement_max_x - sprite_max_x);
            boundary_correction_pending = false;
            horizontal_correction = combined_correction_sum / 2;
        }
    }

    if (horizontal_correction != 0) {
        down_foot_x += horizontal_correction;
        recompute_body_part_layout();
    }
}

void Skeleton::set_down_foot_position_and_recompute_layout(
    int x, int y, objects::ObjectMovementBoundsHost& world_host,
    objects::ObjectSoundPlaybackHost& sound_host) {
    down_foot_x = x;
    down_foot_y = y;
    recompute_body_part_layout();
    update_movement_bounds(world_host);
    update_anchor_and_bounds(sound_host);
}

void Skeleton::set_down_foot_position_and_invalidate_bounds(
    int x, int y, SkeletonWorldHost& world_host,
    objects::ObjectSoundPlaybackHost& sound_host) {
    previous_sprite_bounds = drawn_bounds();
    down_foot_x = x;
    down_foot_y = y;
    update_anchor_and_bounds(sound_host);
    world_host.queue_dirty_world_rect(previous_sprite_bounds);
    world_host.queue_dirty_world_rect(drawn_bounds());
}

int Skeleton::sprite_bounds_width() const {
    return sprite_bounds.max_x - sprite_bounds.min_x;
}

int Skeleton::sprite_bounds_height() const {
    return sprite_bounds.max_y - sprite_bounds.min_y;
}

void Skeleton::get_part_center(int* out_x, int* out_y,
                               std::int32_t part_index) const {
    if (part_index == 1) {
        // Entity::GetCurrentImageBounds leaves the rectangle empty for a
        // body with no current image, whose centre is then (0,0).
        if (body == nullptr || !body->has_current_image()) {
            *out_x = 0;
            *out_y = 0;
            return;
        }
        const int width = body->current_image_width();
        const int height = body->current_image_height();
        *out_x = width / 2 + body->world_x();
        *out_y = height / 2 + body->world_y();
        return;
    }
    *out_x = limb_chain_end_x[0];
    *out_y = limb_chain_end_y[0];
}

bool Skeleton::get_bounds(world::WorldRect* out_bounds) const {
    *out_bounds = sprite_bounds;
    return true;
}

world::WorldRect Skeleton::drawn_bounds() const {
    // LibreCreatures deviation (row 121): with the head's picture as it is
    // shown.  RecomputeBodyPartLayout @0043b5a0 works sprite_bounds out from
    // the pictures of the ten views, before it puts the face in the head's
    // place, and some shipped faces are wider than the head they belong to.
    // What lies outside was not drawn, or stayed when the creature moved.
    // Row 118 moves the picture, so it needs this, too.
    world::WorldRect bounds = sprite_bounds;
    const LimbPart* const head =
        limb_chain_heads[chain_index(BodyLimbChain::head)];
    if ((LC_FIX(118) || LC_FIX(121)) && head != nullptr) {
        world::union_wrapped_world_rects(
            bounds, sprite_bounds,
            {head->world_x(), head->world_y(),
             head->world_x() + image_width(*head),
             head->world_y() + image_height(*head)});
    }
    // LibreCreatures deviation (row 122): and with the edges that are drawn
    // beside the pictures.
    const auto take_edge_in = [&bounds](const BodyPart& part) {
        const display::Image* const image = current_image(part);
        if (image == nullptr || image->edge() == nullptr) {
            return;
        }
        const int left = wrap_world_x_once(part.world_x() + image->drawn_left());
        const world::WorldRect without_edge = bounds;
        world::union_wrapped_world_rects(
            bounds, without_edge,
            {left, part.world_y(), left + image->drawn_width(),
             part.world_y() + image->drawn_height()});
    };
    if (body != nullptr) {
        take_edge_in(*body);
    }
    for (const LimbPart* const chain_head : limb_chain_heads) {
        for (const LimbPart* limb = chain_head; limb != nullptr;
             limb = limb->next_in_chain) {
            take_edge_in(*limb);
        }
    }
    return bounds;
}

int Skeleton::render_plane() const {
    return body_render_plane();
}

int Skeleton::body_render_plane() const {
    return body != nullptr ? body->render_plane() : normal_render_plane;
}

int Skeleton::sprite_bounds_min_x() const {
    return sprite_bounds.min_x;
}

int Skeleton::sprite_bounds_min_y() const {
    return sprite_bounds.min_y;
}

int Skeleton::sound_source_x() const {
    return sprite_bounds.min_x;
}

int Skeleton::sound_source_y() const {
    return sprite_bounds.min_y;
}

int Skeleton::current_visual_width() const {
    return sprite_bounds.max_x - sprite_bounds.min_x;
}

int Skeleton::current_visual_height() const {
    return sprite_bounds.max_y - sprite_bounds.min_y;
}

void Skeleton::move_by(int delta_x, int delta_y) {
    // Object vtable slot 20 for a Skeleton is TranslateBy @0x0043c0b0.
    translate_by(delta_x, delta_y);
}

void Skeleton::translate_by(int delta_x, int delta_y) {
    const world::WorldRect bounds_before = drawn_bounds();
    auto translate_part = [delta_x, delta_y](BodyPart& part) {
        part.set_world_x(wrap_world_x_once(part.world_x() + delta_x));
        part.set_world_y(part.world_y() + delta_y);
    };

    if (body != nullptr) {
        translate_part(*body);
    }
    for (LimbPart* chain_head : limb_chain_heads) {
        for (LimbPart* limb = chain_head; limb != nullptr;
             limb = limb->next_in_chain) {
            translate_part(*limb);
        }
    }

    // TranslateBy moves the render pose anchor as well as the body and limb
    // entities.  Vehicle::Tick uses this virtual for every carried creature;
    // leaving the down-foot anchor behind makes the next layout update place
    // the creature at its old Y relative to the vehicle.
    down_foot_x = wrap_world_x_once(down_foot_x + delta_x);
    down_foot_y += delta_y;

    limb_chain_end_x[0] = wrap_world_x_once(limb_chain_end_x[0] + delta_x);
    for (std::size_t index = 1; index < kLimbChainCount; ++index) {
        limb_chain_end_x[index] =
            wrap_world_x_once(limb_chain_end_x[index] + delta_x);
    }
    for (int& end_y : limb_chain_end_y) {
        end_y += delta_y;
    }

    previous_sprite_bounds = bounds_before;
    const int old_min_x = sprite_bounds.min_x;
    const int old_width = sprite_bounds.max_x - old_min_x;
    sprite_bounds.min_x = wrap_world_x_once(old_min_x + delta_x);
    sprite_bounds.max_x = sprite_bounds.min_x + old_width;
    sprite_bounds.min_y += delta_y;
    sprite_bounds.max_y += delta_y;
}

void Skeleton::update_and_invalidate_bounds(int delta_x,
                                            int delta_y,
                                            SkeletonWorldHost& world_host) {
    previous_sprite_bounds = drawn_bounds();
    world_host.move_by(*this, delta_x, delta_y);

    world::WorldRect dirty_bounds{};
    world::union_wrapped_world_rects(dirty_bounds, drawn_bounds(),
                                     previous_sprite_bounds);
    world_host.queue_dirty_world_rect(dirty_bounds);
}

void Skeleton::recompute_body_part_layout() {
    if (body == nullptr) {
        return;
    }
    body->attachment_frame_index =
        attachment_frame_for(body->pose_frame_index, facing_direction);
    body->set_image_index(static_cast<std::uint8_t>(
        body->image_index_base() + body->attachment_frame_index));

    for (LimbPart* chain_head : limb_chain_heads) {
        for (LimbPart* limb = chain_head; limb != nullptr;
             limb = limb->next_in_chain) {
            limb->attachment_frame_index =
                attachment_frame_for(limb->pose_frame_index, facing_direction);
            limb->set_image_index(static_cast<std::uint8_t>(
                limb->image_index_base() + limb->attachment_frame_index));
        }
    }

    LimbPart* head = limb_chain_heads[chain_index(BodyLimbChain::head)];
    // LibreCreatures deviation (row 117): three shipped sprite files hold some
    // views in the wrong places (part_pictures), so an old norn looked up when
    // it should look down, a baby norn's arm stuck out behind its shoulder and
    // a grendel's hand was turned back to front.
    if (LC_FIX(117)) {
        show_misplaced_pictures(
            head, limb_chain_heads[chain_index(BodyLimbChain::left_arm)],
            limb_chain_heads[chain_index(BodyLimbChain::right_arm)]);
    }

    const BodyLimbChain down_leg =
        down_foot == DownFoot::left ? BodyLimbChain::left_leg
                                    : BodyLimbChain::right_leg;
    int leg_offset_x = 0;
    int leg_offset_y = 0;
    for (LimbPart* limb = limb_chain_heads[chain_index(down_leg)];
         limb != nullptr; limb = limb->next_in_chain) {
        const std::size_t view = limb->attachment_frame_index;
        leg_offset_x += static_cast<int>(limb->attachment_table.anchor_b_x[view]) -
                        static_cast<int>(limb->attachment_table.anchor_a_x[view]);
        leg_offset_y += static_cast<int>(limb->attachment_table.anchor_b_y[view]) -
                        static_cast<int>(limb->attachment_table.anchor_a_y[view]);
    }

    const std::size_t body_view = body->attachment_frame_index;
    const std::size_t leg_index = chain_index(down_leg);
    body->set_world_x(wrap_world_x_once(
        down_foot_x - static_cast<int>(body->attachment_table.join_x[leg_index][body_view]) -
        leg_offset_x));
    body->set_world_y(down_foot_y -
                      static_cast<int>(body->attachment_table.join_y[leg_index][body_view]) -
                      leg_offset_y);

    sprite_bounds = {
        body->world_x(),
        body->world_y(),
        body->world_x() + image_width(*body),
        body->world_y() + image_height(*body),
    };

    for (std::size_t chain = 0; chain < kLimbChainCount; ++chain) {
        int next_anchor_x = body->world_x() +
                            static_cast<int>(body->attachment_table.join_x[chain][body_view]);
        int next_anchor_y = body->world_y() +
                            static_cast<int>(body->attachment_table.join_y[chain][body_view]);

        for (LimbPart* limb = limb_chain_heads[chain]; limb != nullptr;
             limb = limb->next_in_chain) {
            const std::size_t view = limb->attachment_frame_index;
            const int limb_x = wrap_world_x_once(
                next_anchor_x - static_cast<int>(limb->attachment_table.anchor_a_x[view]));
            const int limb_y = next_anchor_y -
                               static_cast<int>(limb->attachment_table.anchor_a_y[view]);
            limb->set_world_x(limb_x);
            limb->set_world_y(limb_y);

            const world::WorldRect limb_bounds{
                limb_x,
                limb_y,
                limb_x + image_width(*limb),
                limb_y + image_height(*limb),
            };
            world::WorldRect union_bounds{};
            world::union_wrapped_world_rects(union_bounds, sprite_bounds,
                                             limb_bounds);
            sprite_bounds = union_bounds;

            next_anchor_x += static_cast<int>(limb->attachment_table.anchor_b_x[view]) -
                             static_cast<int>(limb->attachment_table.anchor_a_x[view]);
            next_anchor_y += static_cast<int>(limb->attachment_table.anchor_b_y[view]) -
                             static_cast<int>(limb->attachment_table.anchor_a_y[view]);
        }

        limb_chain_end_x[chain] = next_anchor_x;
        limb_chain_end_y[chain] = next_anchor_y;
    }

    // Native 0043b8ca..0043b8d9 selects the expression-only offset when
    // eyes are open (CMOVNZ); only closed eyes use the additional 13 frames.
    if (head != nullptr) {
        std::uint8_t head_frame_offset = 0;
        if (drive_threshold_state != 0 &&
            (facing_direction == FacingDirection::south ||
             head->pose_frame_index == 4)) {
            head_frame_offset = static_cast<std::uint8_t>(drive_threshold_state + 1);
        }
        // LibreCreatures deviation (row 88): state 3, which native never
        // makes, is the angry face, frame 12.  With an expression the head
        // is in a south view: 8, or 9 for head pose 5, where state + 1
        // would land on frame 13 (an east view, eyes closed), or 26 with
        // the eyes closed, past the head's frames.
        if (LC_FIX(88) && drive_threshold_state == 3 && head_frame_offset != 0 &&
            head->attachment_frame_index == 9) {
            head_frame_offset = 3;
        }
        if (!eyes_open) {
            head_frame_offset = static_cast<std::uint8_t>(head_frame_offset + 13);
        }
        head->set_image_index(static_cast<std::uint8_t>(
            head->image_index_base() + head_frame_offset +
            head->attachment_frame_index));
        // LibreCreatures deviation (row 118): the ten views' joints also
        // place the faces and the pictures with the eyes shut, but in most
        // shipped heads some of those are cut differently (part_pictures), so
        // the head jumped aside when the norn blinked, slept or changed its
        // face.
        if (LC_FIX(118)) {
            const HeadPictureShift shift = head_picture_shift(
                *head, static_cast<std::uint8_t>(
                           head_frame_offset + head->attachment_frame_index));
            head->set_world_x(wrap_world_x_once(head->world_x() - shift.x));
            head->set_world_y(head->world_y() - shift.y);
        }
    }
}

} // namespace creatures1::creatures
