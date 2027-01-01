// What the creature pose tests share: a creature without a body, whose pose
// steps as in the game while nothing is drawn, and the world around it.
#pragma once

#include "creatures/creature.hpp"
#include "objects/object.hpp"
#include "world/geometry.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <string_view>

namespace pose_scene {

using creatures1::creatures::Creature;
using creatures1::creatures::Skeleton;
using creatures1::objects::Object;

inline void check(bool ok, const std::string& what) {
    if (!ok) {
        std::printf("FAILED: %s\n", what.c_str());
        std::exit(1);
    }
}

// The hosts of Creature::update and Creature::advance_pose_animation.  An
// object's plane is 0 unless the test gives it one.
class World final : public creatures1::creatures::CreatureUpdateHost,
                    public creatures1::objects::ObjectSoundPlaybackHost {
public:
    std::map<const Object*, int> planes;

    int render_plane(const Object& object) const override {
        const auto found = planes.find(&object);
        return found == planes.end() ? 0 : found->second;
    }
    void queue_dirty_world_rect(const creatures1::world::WorldRect&) override {}

    bool read_view_input_and_clear_pending_flag(
        creatures1::creatures::UnboundedWorldPositionInput&) override {
        return false;
    }
    Object& object_for_creature(Creature& creature) const override {
        return creature.skeleton();
    }
    void move_to_and_redraw(Object&, int, int) override {}
    void update_pointer_tool_unbounded_position_and_redraw() override {}
    void queue_immediate_event(Object&, Object&,
                               creatures1::objects::ObjectEventId,
                               std::uint32_t) override {}
    void dispatch_sleep_indicator_event(Object&,
                                        creatures1::objects::ObjectEventId,
                                        Object*, std::uint32_t) override {}
    void initialize_sleep_indicator(Object&) override {}

    creatures1::world::ViewportBounds sound_viewport() const override {
        return {};
    }
    bool sounds_muted() const override { return true; }
    creatures1::sound::SoundManager& sound_manager() override {
        assert(false);
        return *static_cast<creatures1::sound::SoundManager*>(nullptr);
    }
    bool debug_console_available() const override { return false; }
    void log_sound_event(LogEvent, creatures1::sound::SoundId, int) override {}
};

// Puts the creature into `pose` (fifteen digits) at once, standing foot at
// `foot_x`, and makes that its target as a load does.
inline void place(Creature& creature, World& world, std::string_view pose,
                  int foot_x) {
    Skeleton& skeleton = creature.skeleton();
    skeleton.down_foot_x = foot_x;
    skeleton.apply_pose_string(pose, world);
    skeleton.set_target_pose_string(pose);
}

inline std::string pose_of(const Creature& creature) {
    const auto& characters = creature.skeleton().current_pose.characters;
    return std::string(characters.data(), characters.size());
}

inline char facing_of(const Creature& creature) {
    return creature.skeleton().current_pose.characters[0];
}

inline char head_of(const Creature& creature) {
    return creature.skeleton().current_pose.characters[1];
}

// One tick of the pose; the view (facing and head) it leaves, as "24".
inline std::string step(Creature& creature, World& world) {
    creature.advance_pose_animation(world, world);
    return std::string{facing_of(creature), head_of(creature)};
}

// `ticks` ticks; the views they leave, as "24 14 31".
inline std::string steps(Creature& creature, World& world, int ticks) {
    std::string views;
    for (int tick = 0; tick < ticks; ++tick) {
        if (tick != 0) {
            views += ' ';
        }
        views += step(creature, world);
    }
    return views;
}

// Writes `pose` (fifteen characters) into the creature's pose table.
inline void set_table_pose(Creature& creature, std::size_t index,
                           std::string_view pose) {
    auto& characters = creature.skeleton().pose_string_table[index].characters;
    for (std::size_t i = 0; i < characters.size(); ++i) {
        characters[i] = pose[i];
    }
}

// Makes `sequence` the creature's gait 0, the one Creature::select_walk_gait
// takes while no gait input is raised.
inline void set_gait(Creature& creature, std::string_view sequence) {
    auto& gait = creature.skeleton().gait_animation_table[0];
    gait.fill('\0');
    for (std::size_t i = 0; i < sequence.size(); ++i) {
        gait[i] = sequence[i];
    }
}

// Puts `sequence` in play at its first entry, as Creature::select_walk_gait
// and a script's `anim` do.
inline void set_sequence(Creature& creature, std::string_view sequence) {
    Skeleton& skeleton = creature.skeleton();
    skeleton.animation_sequence.fill('\0');
    for (std::size_t i = 0; i < sequence.size(); ++i) {
        skeleton.animation_sequence[i] = sequence[i];
    }
    skeleton.animation_cursor = 0;
}

// `ticks` whole creature ticks (Creature::update: the pose step, then the
// sequence); the views they leave.
inline std::string updates(Creature& creature, World& world, int ticks) {
    std::string views;
    for (int tick = 0; tick < ticks; ++tick) {
        if (tick != 0) {
            views += ' ';
        }
        creature.update(world, world);
        views += std::string{facing_of(creature), head_of(creature)};
    }
    return views;
}

}  // namespace pose_scene
