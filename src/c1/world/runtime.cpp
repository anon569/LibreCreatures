#include "runtime.hpp"
#include "../common/lab_trace.hpp"

#include <algorithm>
#include <stdexcept>

namespace creatures1::world {

void WorldRuntime::add_entity(objects::Entity& entity) {
    entities_.push_back(&entity);
}

objects::Entity* WorldRuntime::entity_at(std::size_t index) const {
    if (index >= entities_.size()) {
        report_invalid_index();
    }
    return entities_[index];
}

void WorldRuntime::remove_entity_at(std::size_t index) {
    if (index >= entities_.size()) {
        report_invalid_index();
    }
    entities_.erase(entities_.begin() + static_cast<std::ptrdiff_t>(index));
}

void WorldRuntime::report_invalid_index() const {
    throw std::out_of_range("C1 entity registry index");
}

void WorldRuntime::add_object(objects::Object* object) {
    if (object != nullptr) {
        objects_.push_back(object);
    }
}

objects::Object* WorldRuntime::object_at(std::size_t index) const {
    if (index >= objects_.size()) {
        report_invalid_object_index();
    }
    return objects_[index];
}

void WorldRuntime::remove_object_at(std::size_t index) {
    if (index >= objects_.size()) {
        report_invalid_object_index();
    }
    erase_object_entry(index);
}

void WorldRuntime::erase_object_entry(std::size_t index) {
    constexpr std::size_t kRemovalLogLimit = 1024;
    objects_.erase(objects_.begin() + static_cast<std::ptrdiff_t>(index));
    object_removals_.emplace_back(++object_removal_serial_, index);
    if (object_removals_.size() > kRemovalLogLimit) {
        object_removals_.pop_front();
    }
}

void WorldRuntime::erase_object_entry(objects::Object& object) {
    const auto found = std::find(objects_.begin(), objects_.end(), &object);
    if (found != objects_.end()) {
        erase_object_entry(static_cast<std::size_t>(found - objects_.begin()));
    }
}

std::optional<std::int64_t> WorldRuntime::object_index_after_removals(
    std::int64_t index, std::uint32_t since) const {
    if (object_removal_serial_ == since) {
        return index;
    }
    if (object_removals_.empty() ||
        object_removals_.front().first > since + 1) {
        return std::nullopt;
    }
    for (const auto& [serial, removed] : object_removals_) {
        if (serial > since && static_cast<std::int64_t>(removed) <= index) {
            --index;
        }
    }
    return index;
}

void WorldRuntime::report_invalid_object_index() const {
    throw std::out_of_range("C1 object registry index");
}

objects::Object& WorldRuntime::adopt_non_scenery_object(
    std::unique_ptr<objects::Object> object) {
    if (object == nullptr) {
        throw std::invalid_argument("C1 world runtime received null object");
    }

    objects::Object* const raw = object.get();
    if (std::find(objects_.begin(), objects_.end(), raw) == objects_.end()) {
        objects_.push_back(raw);
    }
    owned_objects_.push_back(std::move(object));
    return *raw;
}

creatures1::creatures::Creature& WorldRuntime::adopt_creature(
    std::unique_ptr<creatures1::creatures::Creature> creature) {
    if (creature == nullptr) {
        throw std::invalid_argument("C1 world runtime received null creature");
    }

    creatures1::creatures::Creature* const raw = creature.get();
    objects::Object* const object_identity = &raw->skeleton();
    owned_creatures_.push_back(std::move(creature));
    try {
        add_creature(*raw);
        if (std::find(objects_.begin(), objects_.end(), object_identity) ==
            objects_.end()) {
            objects_.push_back(object_identity);
        }
    } catch (...) {
        creatures_.erase(
            std::remove(creatures_.begin(), creatures_.end(),
                        static_cast<creatures1::creatures::CreatureSelectionEntry*>(raw)),
            creatures_.end());
        erase_object_entry(*object_identity);
        owned_creatures_.pop_back();
        throw;
    }
    creatures_under_construction_.erase(
        std::remove_if(creatures_under_construction_.begin(),
                       creatures_under_construction_.end(),
                       [raw](const CreatureConstruction& entry) {
                           return entry.creature == raw;
                       }),
        creatures_under_construction_.end());
    return *raw;
}

void WorldRuntime::begin_creature_construction(
    creatures1::creatures::Creature& creature) {
    objects::Object* const object = &creature.skeleton();
    creatures_under_construction_.push_back({&creature, object});
    add_object(object);
}

void WorldRuntime::end_creature_construction(
    const creatures1::creatures::Creature* creature) {
    // The creature may be gone already: only its address is used.
    const auto entry = std::find_if(
        creatures_under_construction_.begin(),
        creatures_under_construction_.end(),
        [creature](const CreatureConstruction& candidate) {
            return candidate.creature == creature;
        });
    if (entry == creatures_under_construction_.end()) {
        return;
    }
    objects::Object* const object = entry->object;
    creatures_under_construction_.erase(entry);
    erase_object_entry(*object);
}

bool WorldRuntime::is_under_construction(
    const creatures1::creatures::Creature& creature) const {
    return std::any_of(creatures_under_construction_.begin(),
                       creatures_under_construction_.end(),
                       [&creature](const CreatureConstruction& entry) {
                           return entry.creature == &creature;
                       });
}

creatures1::creatures::Creature* WorldRuntime::creature_under_construction(
    const objects::Object& object) const {
    for (const CreatureConstruction& entry : creatures_under_construction_) {
        if (entry.object == &object) {
            return entry.creature;
        }
    }
    return nullptr;
}

objects::Scenery& WorldRuntime::adopt_scenery_object(
    std::unique_ptr<objects::Scenery> object) {
    if (object == nullptr) {
        throw std::invalid_argument("C1 world runtime received null scenery");
    }

    objects::Scenery* const raw = object.get();
    scenery_.push_back(raw);
    owned_scenery_.push_back(std::move(object));
    return *raw;
}

objects::Scenery* WorldRuntime::scenery_at(std::size_t index) const {
    if (index >= scenery_.size()) {
        throw std::out_of_range("C1 scenery registry index");
    }
    return scenery_[index];
}

void WorldRuntime::destroy_first_non_scenery_object() {
    if (objects_.empty()) {
        throw std::out_of_range("C1 non-scenery object registry is empty");
    }

    objects::Object* const target = objects_.front();
    const auto owner = std::find_if(
        owned_objects_.begin(), owned_objects_.end(),
        [target](const std::unique_ptr<objects::Object>& candidate) {
            return candidate.get() == target;
        });
    if (owner == owned_objects_.end()) {
        const auto creature_owner = std::find_if(
            owned_creatures_.begin(), owned_creatures_.end(),
            [target](const std::unique_ptr<creatures1::creatures::Creature>&
                         candidate) {
                return candidate != nullptr &&
                       &candidate->skeleton() == target;
            });
        if (creature_owner == owned_creatures_.end()) {
            throw std::logic_error(
                "C1 non-scenery registry contains an unowned object");
        }
        destroy_owned_creature(**creature_owner);
        return;
    }

    erase_object_entry(0);
    remove_world_object(*target);
    erase(*target);
    owned_objects_.erase(owner);
}

void WorldRuntime::destroy_first_scenery_object() {
    if (scenery_.empty()) {
        throw std::out_of_range("C1 scenery registry is empty");
    }

    objects::Scenery* const target = scenery_.front();
    const auto owner = std::find_if(
        owned_scenery_.begin(), owned_scenery_.end(),
        [target](const std::unique_ptr<objects::Scenery>& candidate) {
            return candidate.get() == target;
        });
    if (owner == owned_scenery_.end()) {
        throw std::logic_error("C1 scenery registry contains an unowned object");
    }

    scenery_.erase(scenery_.begin());
    remove_world_object(*target);
    owned_scenery_.erase(owner);
}

bool WorldRuntime::contains(const objects::Object& object) const {
    return std::find(renderable_objects_.begin(), renderable_objects_.end(),
                     &object) != renderable_objects_.end();
}

void WorldRuntime::insert(objects::Object& object) {
    if (!contains(object)) {
        renderable_objects_.push_back(&object);
    }
}

void WorldRuntime::erase(objects::Object& object) {
    const auto found = std::find(renderable_objects_.begin(),
                                 renderable_objects_.end(), &object);
    if (found != renderable_objects_.end()) {
        renderable_objects_.erase(found);
    }
}

display::Gallery* WorldRuntime::gallery_at(std::size_t index) const {
    if (index >= galleries_.size()) {
        throw std::out_of_range("C1 gallery registry index");
    }
    return galleries_[index].get();
}

display::Gallery* WorldRuntime::add_gallery(
    std::unique_ptr<display::Gallery> gallery) {
    if (gallery == nullptr) {
        throw std::invalid_argument("C1 gallery registry received null");
    }
    display::Gallery* const result = gallery.get();
    galleries_.push_back(std::move(gallery));
    return result;
}

void WorldRuntime::clear_entity_registry() {
    entities_.clear();
}

void WorldRuntime::clear_object_registry() {
    if (!owned_objects_.empty() || !owned_scenery_.empty() ||
        !owned_creatures_.empty() ||
        !world_objects_.empty()) {
        throw std::logic_error(
            "C1 borrowed registries cleared before owned world objects");
    }
    objects_.clear();
}

void WorldRuntime::clear_renderable_registry() {
    renderable_objects_.clear();
}

void WorldRuntime::clear_creature_registry() {
    if (!owned_creatures_.empty()) {
        throw std::logic_error(
            "C1 creature registry cleared before owned creatures");
    }
    creatures_.clear();
}

void WorldRuntime::add_world_object(objects::Object& object) {
    if (std::find(world_objects_.begin(), world_objects_.end(), &object) ==
        world_objects_.end()) {
        world_objects_.push_back(&object);
    }
}

objects::Object* WorldRuntime::world_object_at(std::size_t index) const {
    if (index >= world_objects_.size()) {
        throw std::out_of_range("C1 world-object registry index");
    }
    return world_objects_[index];
}

void WorldRuntime::remove_world_object(objects::Object& object) {
    world_objects_.erase(
        std::remove(world_objects_.begin(), world_objects_.end(), &object),
        world_objects_.end());
}

bool WorldRuntime::is_live_object(const objects::Object* object) const {
    if (object == nullptr) {
        return false;
    }
    if (std::find(objects_.begin(), objects_.end(), object) != objects_.end()) {
        return true;
    }
    return std::any_of(scenery_.begin(), scenery_.end(),
                       [object](const objects::Scenery* candidate) {
                           return static_cast<const objects::Object*>(
                                      candidate) == object;
                       });
}

bool WorldRuntime::owns_non_scenery_object(const objects::Object& object) const {
    return std::any_of(owned_objects_.begin(), owned_objects_.end(),
                       [&object](const std::unique_ptr<objects::Object>& candidate) {
                           return candidate.get() == &object;
                       });
}

void WorldRuntime::destroy_world_object(objects::Object& object) {
    const auto object_owner = std::find_if(
        owned_objects_.begin(), owned_objects_.end(),
        [&object](const std::unique_ptr<objects::Object>& candidate) {
            return candidate.get() == &object;
        });
    if (object_owner != owned_objects_.end()) {
        erase_object_entry(object);
        erase(object);
        owned_objects_.erase(object_owner);
        return;
    }

    const auto scenery_owner = std::find_if(
        owned_scenery_.begin(), owned_scenery_.end(),
        [&object](const std::unique_ptr<objects::Scenery>& candidate) {
            return candidate.get() == &object;
        });
    if (scenery_owner != owned_scenery_.end()) {
        scenery_.erase(std::remove(scenery_.begin(), scenery_.end(),
                                   static_cast<objects::Scenery*>(&object)),
                       scenery_.end());
        erase(object);
        owned_scenery_.erase(scenery_owner);
        return;
    }

    const auto creature_owner = std::find_if(
        owned_creatures_.begin(), owned_creatures_.end(),
        [&object](const std::unique_ptr<creatures1::creatures::Creature>&
                      candidate) {
            return candidate != nullptr && &candidate->skeleton() == &object;
        });
    if (creature_owner != owned_creatures_.end()) {
        // Document::save removes the world-object slot by its original index
        // immediately after this call, so leave that borrowed slot present
        // until the caller completes the native two-step deletion.
        destroy_owned_creature(**creature_owner, false);
        return;
    }

    throw std::logic_error(
        "C1 world-object registry contains an unowned object");
}

void WorldRuntime::add_creature(
    creatures1::creatures::CreatureSelectionEntry& creature) {
    if (std::find(creatures_.begin(), creatures_.end(), &creature) ==
        creatures_.end()) {
        creatures_.push_back(&creature);
    }
}

creatures1::creatures::CreatureSelectionEntry* WorldRuntime::creature_at(
    std::size_t index) const {
    if (index >= creatures_.size()) {
        throw std::out_of_range("C1 creature registry index");
    }
    return creatures_[index];
}

bool WorldRuntime::remove_at(std::size_t index) {
    if (index >= creatures_.size()) {
        throw std::out_of_range("C1 creature registry index");
    }
    creatures_.erase(creatures_.begin() + static_cast<std::ptrdiff_t>(index));
    return true;
}

void WorldRuntime::destroy_owned_creature(
    creatures1::creatures::Creature& creature,
    bool remove_world_object_slot) {
    const auto owner = std::find_if(
        owned_creatures_.begin(), owned_creatures_.end(),
        [&creature](const std::unique_ptr<creatures1::creatures::Creature>&
                        candidate) {
            return candidate.get() == &creature;
        });
    if (owner == owned_creatures_.end()) {
        throw std::logic_error("C1 creature registry contains an unowned creature");
    }

    creatures_.erase(
        std::remove(creatures_.begin(), creatures_.end(), &creature),
        creatures_.end());
    objects::Object& object_identity = creature.skeleton();
    erase_object_entry(object_identity);
    if (remove_world_object_slot) {
        remove_world_object(object_identity);
    }
    erase(object_identity);
    owned_creatures_.erase(owner);
}

namespace {

// Only an untouched shared gallery is worth keeping: a private (cache
// protected) copy, or one the game has drawn into, written text over or put
// an edge to, belongs to the object that had it.
bool can_retire(const display::Gallery& gallery) {
    for (std::uint32_t index = 0; index < gallery.image_count; ++index) {
        const display::Image& image = gallery.images[index];
        if (image.is_cache_protected() || image.pixel_version() != 0 ||
            image.text_overlay_if_any() != nullptr ||
            image.edge() != nullptr) {
            return false;
        }
    }
    return true;
}

} // namespace

void WorldRuntime::release_gallery(display::Gallery& gallery) {
    auto found = std::find_if(
        galleries_.begin(), galleries_.end(),
        [&gallery](const std::unique_ptr<display::Gallery>& candidate) {
            return candidate.get() == &gallery;
        });
    if (found == galleries_.end()) {
        throw std::out_of_range("C1 gallery release for unknown gallery");
    }

    if ((*found)->reference_count > 0) {
        --(*found)->reference_count;
    }
    if ((*found)->reference_count == 0) {
        common::lab_trace(common::LabTrace::sprites,
                          "gallery release %08x %d %u",
                          static_cast<unsigned>((*found)->sprite_file_id),
                          (*found)->header_record_index,
                          static_cast<unsigned>((*found)->image_count));
        std::unique_ptr<display::Gallery> released = std::move(*found);
        galleries_.erase(found);
        if (can_retire(*released)) {
            retired_galleries_.insert(retired_galleries_.begin(), std::move(released));
            if (retired_galleries_.size() > kRetiredGalleryCapacity) {
                retired_galleries_.pop_back();
            }
        }
    }
}

void WorldRuntime::clear_galleries() {
    retired_galleries_.clear();
    galleries_.clear();
}

display::Gallery* WorldRuntime::revive_gallery(display::SpriteFileId sprite_file_id,
                                               std::int32_t header_record_index,
                                               std::uint32_t image_count) {
    for (auto it = retired_galleries_.begin(); it != retired_galleries_.end(); ++it) {
        display::Gallery& gallery = **it;
        if (gallery.sprite_file_id == sprite_file_id &&
            gallery.header_record_index == header_record_index &&
            gallery.image_count == image_count) {
            gallery.reference_count = 1;
            common::lab_trace(common::LabTrace::sprites,
                              "gallery revive %08x %d",
                              static_cast<unsigned>(sprite_file_id),
                              header_record_index);
            display::Gallery* revived = it->get();
            galleries_.push_back(std::move(*it));
            retired_galleries_.erase(it);
            return revived;
        }
    }
    return nullptr;
}

void WorldRuntime::forget_retired_galleries(display::SpriteFileId sprite_file_id) {
    retired_galleries_.erase(
        std::remove_if(retired_galleries_.begin(), retired_galleries_.end(),
                       [sprite_file_id](const std::unique_ptr<display::Gallery>& gallery) {
                           return gallery->sprite_file_id == sprite_file_id;
                       }),
        retired_galleries_.end());
}

} // namespace creatures1::world
