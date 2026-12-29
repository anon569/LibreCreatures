#pragma once

#include "map.hpp"

#include "../creatures/creature.hpp"
#include "../display/gallery.hpp"
#include "../objects/entity.hpp"
#include "../objects/object.hpp"
#include "../objects/scenery.hpp"
#include "../creatures/selection.hpp"

#include <cstddef>
#include <memory>
#include <vector>
#include <utility>
#include <optional>
#include <deque>

namespace creatures1::world {

// Owns the C1 world registries and top-level world objects.  Registry entries
// remain non-owning views, while the owner vectors express the native
// DeleteContents destruction boundary. Nested Entity allocations remain owned
// by their concrete Object/Creature owners and unregister themselves.
class WorldRuntime final : public objects::EntityRegistryHost,
                           public objects::ObjectRegistryHost,
                           public objects::ObjectRenderableSetHost,
                           public display::GalleryRegistry,
                           public creatures1::creatures::CreatureRegistryMutation {
public:
    WorldRuntime() = default;
    ~WorldRuntime() override = default;

    WorldRuntime(const WorldRuntime&) = delete;
    WorldRuntime& operator=(const WorldRuntime&) = delete;

    MapData& map_data() { return map_data_; }
    const MapData& map_data() const { return map_data_; }

    void add_entity(objects::Entity& entity) override;
    std::size_t entity_count() const override { return entities_.size(); }
    objects::Entity* entity_at(std::size_t index) const override;
    void remove_entity_at(std::size_t index) override;
    void report_invalid_index() const override;

    void add_object(objects::Object* object) override;
    std::size_t object_count() const override { return objects_.size(); }
    // Counts registry removals; a position saved at serial `since` is moved
    // back once for each removal at or before it since then.  Nullopt when
    // the log no longer reaches back that far.
    std::uint32_t object_removal_serial() const { return object_removal_serial_; }
    std::optional<std::int64_t> object_index_after_removals(
        std::int64_t index, std::uint32_t since) const;
    objects::Object* object_at(std::size_t index) const override;
    void remove_object_at(std::size_t index) override;
    void report_invalid_object_index() const;

    // Adoption is the only path for a dynamically created top-level world
    // object to enter this runtime. The object is registered before ownership
    // is transferred, so archive/load and scheduler walks see the same object
    // immediately. A missing owner is a hard error at destruction time.
    objects::Object& adopt_non_scenery_object(
        std::unique_ptr<objects::Object> object);
    creatures1::creatures::Creature& adopt_creature(
        std::unique_ptr<creatures1::creatures::Creature> creature);

    // A creature is an object of the world from the start of its constructor
    // and a member of the creature registry only at its end.  In between it
    // may die and run its death script, so the object is listed and the
    // creature can be found by it, without an owner yet.  adopt_creature ends
    // this state; end_creature_construction does so for a constructor that
    // failed, and does nothing for an adopted creature.
    void begin_creature_construction(
        creatures1::creatures::Creature& creature);
    void end_creature_construction(
        const creatures1::creatures::Creature* creature);
    creatures1::creatures::Creature* creature_under_construction(
        const objects::Object& object) const;
    bool is_under_construction(
        const creatures1::creatures::Creature& creature) const;
    objects::Scenery& adopt_scenery_object(
        std::unique_ptr<objects::Scenery> object);
    std::size_t scenery_count() const { return scenery_.size(); }
    objects::Scenery* scenery_at(std::size_t index) const;
    void destroy_first_non_scenery_object();
    void destroy_first_scenery_object();
    void add_world_object(objects::Object& object);
    std::size_t world_object_count() const { return world_objects_.size(); }
    objects::Object* world_object_at(std::size_t index) const;
    void remove_world_object(objects::Object& object);
    // Destroys the owned object and removes every borrowed registry view that
    // names it, including a creature's embedded Skeleton identity.
    void destroy_world_object(objects::Object& object);
    bool owns_non_scenery_object(const objects::Object& object) const;

    // Membership test for a pointer of unknown provenance: a CAOS value cast
    // to an object.  Answered from the same registries the rest of the world
    // iterates, so it cannot drift out of step with them, and it never
    // dereferences the candidate.
    bool is_live_object(const objects::Object* object) const;
    void reset_map_data() { map_data_.reset_for_document_delete(); }

    bool contains(const objects::Object& object) const override;
    void insert(objects::Object& object) override;
    void erase(objects::Object& object) override;

    std::size_t gallery_count() const override { return galleries_.size(); }
    display::Gallery* gallery_at(std::size_t index) const override;
    display::Gallery* add_gallery(
        std::unique_ptr<display::Gallery> gallery) override;

    // Called only after object/entity destructors have removed their borrowed
    // entries.  The ordering mirrors SFCDoc::DeleteContents: registries are
    // cleared before gallery storage is finally released.
    void clear_entity_registry();
    void clear_object_registry();
    void clear_renderable_registry();

    // The viewport scroll path shifts every renderable object by the same
    // delta, so the registry needs ordered access as well as membership.
    std::size_t renderable_count() const {
        return renderable_objects_.size();
    }
    objects::Object* renderable_at(std::size_t index) const {
        return index < renderable_objects_.size()
                   ? renderable_objects_[index]
                   : nullptr;
    }
    void clear_creature_registry();

    void add_creature(creatures1::creatures::CreatureSelectionEntry& creature);
    std::size_t creature_count() const override { return creatures_.size(); }
    creatures1::creatures::CreatureSelectionEntry* creature_at(
        std::size_t index) const override;
    bool remove_at(std::size_t index) override;
    void release_gallery(display::Gallery& gallery);
    void clear_galleries();
    display::Gallery* revive_gallery(display::SpriteFileId sprite_file_id,
                                     std::int32_t header_record_index,
                                     std::uint32_t image_count) override;
    void forget_retired_galleries(display::SpriteFileId sprite_file_id) override;

private:
    struct CreatureConstruction {
        creatures1::creatures::Creature* creature;
        objects::Object* object;
    };

    void destroy_owned_creature(
        creatures1::creatures::Creature& creature,
        bool remove_world_object_slot = true);

    MapData map_data_{};
    std::vector<objects::Entity*> entities_;
    std::vector<objects::Object*> objects_;
    // Every removal from objects_, newest last, so a CAOS `enum` paused at
    // a registry position can be moved back past entries removed under it.
    std::deque<std::pair<std::uint32_t, std::size_t>> object_removals_;
    std::uint32_t object_removal_serial_ = 0;
    void erase_object_entry(std::size_t index);
    void erase_object_entry(objects::Object& object);
    std::vector<objects::Object*> renderable_objects_;
    std::vector<creatures1::creatures::CreatureSelectionEntry*> creatures_;
    std::vector<std::unique_ptr<display::Gallery>> galleries_;
    // Shared galleries no object uses any more, newest first (see
    // GalleryRegistry::revive_gallery).  Not part of the registry, so a
    // saved world never sees them.
    static constexpr std::size_t kRetiredGalleryCapacity = 32;
    std::vector<std::unique_ptr<display::Gallery>> retired_galleries_;
    std::vector<std::unique_ptr<objects::Object>> owned_objects_;
    std::vector<std::unique_ptr<creatures1::creatures::Creature>>
        owned_creatures_;
    // Creatures whose constructor is running: a death script may create
    // another, so there can be more than one.
    std::vector<CreatureConstruction> creatures_under_construction_;
    std::vector<objects::Scenery*> scenery_;
    std::vector<std::unique_ptr<objects::Scenery>> owned_scenery_;
    // SFCDoc serializes the initialized world-object set, not every object
    // present in the broader non-scenery registry.
    std::vector<objects::Object*> world_objects_;
};

} // namespace creatures1::world
