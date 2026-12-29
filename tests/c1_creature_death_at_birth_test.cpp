// A creature whose genome kills it in its first life stage update dies inside
// its own constructor.  Creature::Creature @0040d580 can: Object::Object
// @00425750 has listed the object by then, so its death script, which runs at
// once, has an owner.  Here the world must know the creature the same way
// before its owner adopts it, and forget it when the constructor fails.
#include "creatures/creature.hpp"
#include "world/runtime.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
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

// One receptor gene: the creature's death locus (tissue 3, locus 0) with the
// given nominal level, bound to chemical 0, for the first life stage.
std::vector<std::uint8_t> death_locus_genome(std::uint8_t nominal) {
    return {'g', 'e', 'n', 'e', 1, 0, 0, 0, 0, 0,
            1,   3,   0,   0,   0, nominal, 0, 0,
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
// them, so they outlive it.  There is no image folder,
// so the skeleton stays without a body, which the constructor allows.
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
    LoadServices(world::WorldRuntime& world, std::vector<std::uint8_t> genome)
        : world_(world),
          genome_(std::move(genome)),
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
    bool regular_file_exists(std::string_view) const override { return false; }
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
    display::PixelCacheState pixels_{};
    display::SpriteFileCache sprite_files_{};
    display::PaletteDtaBuffer palette_{};
    std::uint32_t palette_builds_ = 0;
    creatures::SkeletonSpriteBuildServices skeleton_services_;
    biochemistry::Biochemistry* biochemistry_ = nullptr;
};

// Registers with the world as the game's construction host does.
class ConstructionHost final : public creatures::CreatureConstructionHost,
                               public creatures::CreatureEnvironmentHost {
public:
    ConstructionHost(world::WorldRuntime& world, LoadServices& services,
                     std::function<void(Creature&)> on_death)
        : world_(world),
          services_(services),
          on_death_(std::move(on_death)) {}
    ~ConstructionHost() override {
        world_.end_creature_construction(creature_);
    }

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
    void append_to_object_registry(Creature& creature) override {
        creature_ = &creature;
        world_.begin_creature_construction(creature);
    }
    void append_to_creature_registry(Creature& creature) override {
        check(&creature == creature_, "the same creature is registered twice");
        check(world_.object_count() > 0, "the object is listed first");
        ++creature_registrations;
    }
    void rebuild_creature_selection_menu() override {}

    creatures::CreatureEnvironmentSample sample_at(int, int) const override {
        return {};
    }
    int sound_source_x(const objects::Object&) const override { return 0; }
    bool is_selected_creature(const Creature&) const override { return false; }
    void initialize_from_genome(Creature&) override {}
    void die(Creature& creature) override {
        ++deaths;
        on_death_(creature);
    }

    int deaths = 0;
    int creature_registrations = 0;

private:
    world::WorldRuntime& world_;
    LoadServices& services_;
    TextApi text_;
    std::function<void(Creature&)> on_death_;
    const Creature* creature_ = nullptr;
};

constexpr creatures::GenomeFilenameId kGenome = 0x31545354u;

std::unique_ptr<Creature> construct(ConstructionHost& host) {
    return std::make_unique<Creature>(
        kGenome, creatures::CreatureConstructionSex::female, host);
}

void check_known_but_not_registered(const world::WorldRuntime& world,
                                    Creature& creature) {
    check(world.is_live_object(&creature.skeleton()),
          "a dying newborn is an object of the world");
    check(world.creature_under_construction(creature.skeleton()) == &creature,
          "a dying newborn is found by its object");
    check(world.is_under_construction(creature),
          "a dying newborn is under construction");
    check(world.creature_count() == 0,
          "the creature registry takes it only when it is complete");
}

void check_adopted(const world::WorldRuntime& world, Creature& creature,
                   std::size_t objects) {
    check(world.object_count() == objects, "the object is listed once");
    check(world.is_live_object(&creature.skeleton()), "the object stays");
    check(!world.is_under_construction(creature) &&
              world.creature_under_construction(creature.skeleton()) == nullptr,
          "adoption ends the construction");
}

void dies_at_birth() {
    world::WorldRuntime world;
    LoadServices services(world, death_locus_genome(255));
    Creature* adopted = nullptr;
    {
        ConstructionHost host(world, services, [&](Creature& creature) {
            check(world.object_count() == 1, "the object is listed at death");
            check_known_but_not_registered(world, creature);
        });
        auto creature = construct(host);
        check(host.deaths == 1, "the creature died in its constructor");
        check(host.creature_registrations == 1, "the constructor went on");
        adopted = &world.adopt_creature(std::move(creature));
        check_adopted(world, *adopted, 1);
    }
    check_adopted(world, *adopted, 1);
    check(world.creature_count() == 1, "the dead newborn is in the registry");
    world.destroy_world_object(adopted->skeleton());
}

void lives() {
    world::WorldRuntime world;
    LoadServices services(world, death_locus_genome(0));
    ConstructionHost host(world, services, [](Creature&) {});
    Creature& adopted = world.adopt_creature(construct(host));
    check(host.deaths == 0, "a creature without a death level lives");
    check_adopted(world, adopted, 1);
    world.destroy_world_object(adopted.skeleton());
}

void constructor_fails() {
    world::WorldRuntime world;
    LoadServices services(world, death_locus_genome(255));
    bool failed = false;
    try {
        ConstructionHost host(world, services, [](Creature&) {
            throw std::runtime_error("the death failed");
        });
        construct(host);
    } catch (const std::runtime_error&) {
        failed = true;
    }
    check(failed, "the constructor failed");
    check(world.object_count() == 0, "a failed creature leaves the world");
    check(world.creature_count() == 0, "a failed creature is not registered");
}

// A death script may itself make a creature.
void death_creates_another() {
    world::WorldRuntime world;
    LoadServices services(world, death_locus_genome(255));
    Creature* inner = nullptr;
    ConstructionHost host(world, services, [&](Creature& outer) {
        ConstructionHost inner_host(world, services, [&](Creature& second) {
            check_known_but_not_registered(world, second);
            check_known_but_not_registered(world, outer);
        });
        inner = &world.adopt_creature(construct(inner_host));
        check(world.is_under_construction(outer),
              "the first creature is still under construction");
    });
    Creature& outer = world.adopt_creature(construct(host));
    check_adopted(world, outer, 2);
    check_adopted(world, *inner, 2);
    check(world.object_at(0) == &outer.skeleton() &&
              world.object_at(1) == &inner->skeleton(),
          "objects keep the order in which their constructors began");
    check(world.creature_at(0) == inner && world.creature_at(1) == &outer,
          "creatures keep the order in which their constructors ended");
    world.destroy_world_object(inner->skeleton());
    world.destroy_world_object(outer.skeleton());
}

}  // namespace

int main() {
    dies_at_birth();
    lives();
    constructor_fails();
    death_creates_another();
    std::puts("creature death at birth: PASS");
    return 0;
}
