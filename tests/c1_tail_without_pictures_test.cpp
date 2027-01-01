// A mutated appearance gene can ask for a separate tail, and the shipped game
// has no pictures for one.  Skeleton::LoadGenome @0043c800 throws there and
// the egg never hatches; with row 84 (docs/original-bugs.md) the tail is left
// out.
// A creature whose body cannot be loaded for another reason is not made, as
// in the original (docs/our-bugs.md L105).
#include "common/compat.hpp"
#include "creatures/creature.hpp"
#include "creatures/skeleton.hpp"
#include "world/runtime.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using namespace creatures1;
using creatures::Creature;

void check(bool condition, const char* what) {
    if (!condition) {
        std::fprintf(stderr, "FAILED: %s\n", what);
        std::exit(1);
    }
}

// One appearance gene: the part group and the variant.
std::vector<std::uint8_t> appearance_genome(std::uint8_t group,
                                            std::uint8_t variant) {
    return {'g', 'e', 'n', 'e', 2, 2, 0, 0, 0, 0,
            group, variant,
            'g', 'e', 'n', 'd'};
}

class TextApi final : public creatures::MultibyteTextApi {
public:
    const char* find_character(const char* text,
                               unsigned char character) const override {
        return std::strchr(text, character);
    }
    const char* find_substring(const char* text,
                               const char* fragment) const override {
        return std::strstr(text, fragment);
    }
    const char* next_character(const char* text) const override {
        return text + 1;
    }
    int compare_strings(const char* left, const char* right) const override {
        return std::strcmp(left, right);
    }
    void copy_string(char* destination, std::size_t capacity,
                     const char* source) const override {
        std::snprintf(destination, capacity, "%s", source);
    }
    void append_string(char* destination, std::size_t capacity,
                       const char* source) const override {
        const std::size_t used = std::strlen(destination);
        std::snprintf(destination + used, capacity - used, "%s", source);
    }
};

// The files and services a genome load asks for; a creature keeps using
// them, so they outlive it.  The sprite files named in `pictures` exist, but
// the creature's own sprite file cannot be written, so every load fails after
// the parts are chosen.
class LoadServices final : public Creature::InitializationHost,
                           public Creature::GenomeInitializationHost,
                           public creatures::GenomeFileStore,
                           public creatures::VoiceFileStore,
                           public creatures::SkeletonRenderPlaneHost,
                           public creatures::SkeletonLifetimeHost,
                           public creatures::BodyResourceHost,
                           public objects::ObjectSoundPlaybackHost,
                           public objects::ObjectMovementBoundsHost,
                           public display::GalleryHost,
                           public display::SpriteIndexOutputFileSystem,
                           public display::BinaryResourceFileSystem,
                           public biochemistry::BiochemistryLocusHost {
public:
    LoadServices(world::WorldRuntime& world, std::vector<std::uint8_t> genome,
                 std::vector<std::string> pictures)
        : world_(world),
          genome_(std::move(genome)),
          pictures_(std::move(pictures)),
          skeleton_services_{*this,        *this, *this,    world,
                             *this,        *this, pixels_,  sprite_files_,
                             palette_,     palette_builds_, "", ""} {}

    const creatures::StimulusContext* default_stimulus_context(
        std::size_t) const override {
        return nullptr;
    }
    std::string localized_birthplace() const override { return {}; }
    std::string format_moniker(std::uint32_t) const override { return {}; }

    creatures::GenomeFileStore& genome_files() override { return *this; }
    const creatures::SkeletonSpriteBuildServices& skeleton_services()
        const override {
        return skeleton_services_;
    }
    creatures::SkeletonRenderPlaneHost& render_plane_host() override {
        return *this;
    }
    objects::ObjectSoundPlaybackHost& sound_host() override { return *this; }
    biochemistry::BiochemistryLocusHost& biochemistry_locus_host(
        biochemistry::Biochemistry& value) override {
        biochemistry_ = &value;
        return *this;
    }
    creatures::VoiceFileStore& voice_files() override { return *this; }

    std::string secondary_genetics_path(
        creatures::GenomeFilenameId) const override {
        return "genome";
    }
    std::string primary_genetics_path(
        creatures::GenomeFilenameId) const override {
        return "genome";
    }
    bool regular_file_exists(const std::string&) const override {
        return true;
    }
    std::vector<std::uint8_t> read_file(const std::string&) override {
        return genome_;
    }
    void write_secondary_genetics_file(
        creatures::GenomeFilenameId,
        const std::vector<std::uint8_t>&) override {}
    // A silent voice; the loader refuses a file shorter than its tables.
    std::vector<std::uint8_t> read_voice_file(std::string_view) override {
        return std::vector<std::uint8_t>(4096, 0);
    }

    std::uint32_t next_random_value() override { return 0; }
    std::size_t creature_count() const override { return 0; }
    objects::Object* creature_at(std::size_t) const override {
        return nullptr;
    }

    void destroy_limb(creatures::LimbPart& limb) override { delete &limb; }
    void stop_continuous_sound(int) override {}
    void remove_from_renderable_set(creatures::Skeleton& skeleton) override {
        world_.erase(skeleton);
    }
    void unregister_from_object_registry(creatures::Skeleton&) override {}
    void release_gallery(display::Gallery&) override {}

    std::string resource_directory(int) const override { return {}; }
    std::string body_data_directory() const override { return {}; }
    bool regular_file_exists(std::string_view path) const override {
        for (const std::string& picture : pictures_) {
            if (path.find(picture) != std::string_view::npos) {
                return true;
            }
        }
        return false;
    }
    bool read_text_file(std::string_view, std::string&) const override {
        return false;
    }

    world::ViewportBounds sound_viewport() const override { return {}; }
    bool sounds_muted() const override { return true; }
    sound::SoundManager& sound_manager() override {
        throw std::logic_error("no sound was expected");
    }
    bool debug_console_available() const override { return false; }
    void log_sound_event(LogEvent, sound::SoundId, int) override {}

    void clear_edit_object() override {}
    void find_nearest_room_bounds_at_point(int, int,
                                           world::WorldRect&) const override {}
    world::WorldRect vehicle_local_bounds(
        const objects::Object&) const override {
        return {};
    }
    int vehicle_primary_entity_x(const objects::Object&) const override {
        return 0;
    }
    int vehicle_primary_entity_y(const objects::Object&) const override {
        return 0;
    }
    objects::Object* edit_object() const override { return nullptr; }

    std::string sprite_metadata_path(std::string_view,
                                     display::SpriteFileId) const override {
        return {};
    }
    std::vector<display::GalleryImageMetadata> read_image_metadata(
        std::string_view, std::size_t, std::size_t) override {
        return {};
    }
    std::unique_ptr<display::SpriteIndexOutputFile> open_for_create(
        std::string_view) override {
        return nullptr;
    }
    std::unique_ptr<display::BinaryResourceFile> open_for_read(
        std::string_view) override {
        return nullptr;
    }

    std::uint8_t* resolve_brain_locus(creatures::GenomeLocusKind, std::uint8_t,
                                      std::uint8_t) override {
        return nullptr;
    }
    std::uint8_t* resolve_creature_locus(creatures::GenomeLocusKind kind,
                                         std::uint8_t tissue,
                                         std::uint8_t locus) override {
        return biochemistry_->owner()->resolve_genome_locus(kind, tissue,
                                                            locus);
    }

private:
    world::WorldRuntime& world_;
    std::vector<std::uint8_t> genome_;
    std::vector<std::string> pictures_;
    display::PixelCacheState pixels_{};
    display::SpriteFileCache sprite_files_{};
    display::PaletteDtaBuffer palette_{};
    std::uint32_t palette_builds_ = 0;
    creatures::SkeletonSpriteBuildServices skeleton_services_;
    biochemistry::Biochemistry* biochemistry_ = nullptr;
};

// Refuses a creature without a body, as the game's construction host does.
class ConstructionHost final : public creatures::CreatureConstructionHost,
                               public creatures::CreatureEnvironmentHost {
public:
    ConstructionHost(world::WorldRuntime& world, LoadServices& services)
        : world_(world), services_(services) {}

    Creature::InitializationHost& initialization_host() override {
        return services_;
    }
    Creature::GenomeInitializationHost& genome_initialization_host() override {
        return services_;
    }
    std::size_t living_creature_count() const override { return 0; }
    const Creature* living_creature_at(std::size_t) const override {
        return nullptr;
    }
    void report_invalid_living_creature_index() const override {}
    objects::ObjectRenderableSetHost& renderable_set() override {
        return world_;
    }
    objects::ObjectMovementBoundsHost& movement_bounds() override {
        return services_;
    }
    objects::ObjectSoundPlaybackHost& sound_playback() override {
        return services_;
    }
    const creatures::MultibyteTextApi& text_api() const override {
        return text_;
    }
    creatures::CreatureEnvironmentHost& environment() override {
        return *this;
    }
    void body_load_failed() override {
        throw std::runtime_error("no body");
    }
    // Nothing to list: the test only asks whether a creature comes out.
    virtual void append_to_object_registry(Creature&) {}
    void append_to_creature_registry(Creature&) override {
        ++creature_registrations;
    }
    void rebuild_creature_selection_menu() override {}

    creatures::CreatureEnvironmentSample sample_at(int, int) const override {
        return {};
    }
    int sound_source_x(const objects::Object&) const override { return 0; }
    bool is_selected_creature(const Creature&) const override { return false; }
    void initialize_from_genome(Creature&) override {}
    void die(Creature&) override {}

    int creature_registrations = 0;

private:
    world::WorldRuntime& world_;
    LoadServices& services_;
    TextApi text_;
};

constexpr creatures::GenomeFilenameId kGenome = 0x31545354u;
constexpr std::uint8_t kTail = 4;
constexpr std::uint8_t kMutatedHead = 64;   // 64 % 5 is the tail
constexpr std::uint8_t kMutatedBody = 129;  // and so is 129 % 5

// How many tail genes are in force after a load.
unsigned tails(std::uint8_t group, std::uint8_t variant,
               std::vector<std::string> pictures) {
    world::WorldRuntime world;
    LoadServices services(world, appearance_genome(group, variant),
                          std::move(pictures));
    creatures::Skeleton skeleton;
    creatures::Genome genome(kGenome, creatures::GenomeSex::male,
                             creatures::GenomeLifeStage::stage_zero,
                             &services.genome_files());
    check(!skeleton.load_genome(genome, services.skeleton_services(),
                                services, services),
          "the sprite file cannot be written");
    return skeleton.tail_variant_count;
}

void tail_needs_pictures() {
    const unsigned without = LC_FIX(84) ? 0U : 1U;
    for (const std::uint8_t group : {kTail, kMutatedHead, kMutatedBody}) {
        check(tails(group, 0, {}) == without, "no picture, no tail");
        check(tails(group, 0, {"M000"}) == without, "a root alone is no tail");
        check(tails(group, 0, {"N000"}) == without, "a tip alone is no tail");
        check(tails(group, 0, {"M000", "N000"}) == 1, "a whole tail stays");
        // A lower variant and the other sex's picture serve, as for any part.
        check(tails(group, 3, {"M001", "N000"}) == 1, "a lower variant serves");
        check(tails(group, 0, {"M400", "N400"}) == 1, "the other sex's serves");
        check(tails(group, 0, {"M001", "N001"}) == without,
              "a higher variant does not");
        check(tails(group, 0, {"M010", "N010"}) == without,
              "an older stage's does not");
    }
    check(tails(0, 0, {}) == 0, "no tail gene, no tail");
}

void no_creature_without_a_body() {
    world::WorldRuntime world;
    LoadServices services(world, appearance_genome(0, 0), {});
    ConstructionHost host(world, services);
    bool refused = false;
    try {
        const Creature creature(
            kGenome, creatures::CreatureConstructionSex::female, host);
    } catch (const std::runtime_error&) {
        refused = true;
    }
    check(refused, "the constructor does not return");
    check(host.creature_registrations == 0, "and registers no creature");
}

}  // namespace

int main() {
    tail_needs_pictures();
    no_creature_without_a_body();
    std::puts("tail without pictures: PASS");
    return 0;
}
