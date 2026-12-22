// A creature's drawing plane after a ride (docs/original-bugs.md row 105).
//
// Boarding a vehicle draws the creature beside the vehicle's plane; every
// way off gives its own plane back except the CAOS command `tele`.  This
// tests the two Skeleton operations the fix uses: giving the plane back,
// and finding a creature that a saved world left on a vehicle's plane.
#include "creatures/skeleton.hpp"
#include "objects/object.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <memory>

using namespace creatures1::creatures;
using creatures1::objects::Object;

namespace {

constexpr int kOwnPlane = 1700;
constexpr int kTeleporterPlane = 605;  // the stock teleporter's 600, + 5

// Skeleton::UpdateLimbFramesForPose @0043b8f0: the first limb of each chain
// against the body, by facing (north, south, east, west); the next limb of
// a chain is one plane further the same way.
constexpr int kFirstLimbOffset[4][kLimbChainCount] = {
    {3, 1, 1, 1, 1, 1},
    {3, 1, 1, 1, 1, -1},
    {3, -1, 1, -1, 1, 0},
    {3, 1, -1, 1, -1, 0},
};

}  // namespace

int main() {
    Skeleton skeleton;
    skeleton.normal_render_plane = kOwnPlane;

    // No body (a failed body rebuild): nothing to do, nothing to repair.
    skeleton.restore_normal_render_plane();
    assert(!skeleton.is_stranded_on_foreign_render_plane());

    skeleton.body = std::make_unique<Body>();
    LimbPart limbs[kLimbChainCount][2];
    for (std::size_t chain = 0; chain < kLimbChainCount; ++chain) {
        skeleton.limb_chain_heads[chain] = &limbs[chain][0];
        limbs[chain][0].next_in_chain = &limbs[chain][1];
    }

    for (unsigned facing = 0; facing < 4; ++facing) {
        skeleton.facing_direction = static_cast<FacingDirection>(facing);
        skeleton.body->set_render_plane(kTeleporterPlane);
        skeleton.update_limb_frames_for_pose();
        assert(limbs[0][0].render_plane() == kTeleporterPlane + 3);
        assert(skeleton.is_stranded_on_foreign_render_plane());

        skeleton.restore_normal_render_plane();
        assert(skeleton.render_plane() == kOwnPlane);
        for (std::size_t chain = 0; chain < kLimbChainCount; ++chain) {
            const int first = kFirstLimbOffset[facing][chain];
            assert(limbs[chain][0].render_plane() == kOwnPlane + first);
            assert(limbs[chain][1].render_plane() ==
                   kOwnPlane + first + (first < 0 ? -1 : 1));
        }
        assert(!skeleton.is_stranded_on_foreign_render_plane());
    }

    // One plane off either way is stranded too.
    for (const int plane : {kOwnPlane - 1, kOwnPlane + 1}) {
        skeleton.body->set_render_plane(plane);
        assert(skeleton.is_stranded_on_foreign_render_plane());
    }

    // A creature still aboard, or held by the hand, belongs on the plane it
    // was given.
    Object vehicle;
    skeleton.set_bounds_reference_object(&vehicle);
    assert(!skeleton.is_stranded_on_foreign_render_plane());
    skeleton.set_bounds_reference_object(nullptr);
    const std::uint32_t free_state = skeleton.packed_bounds_state_for_script();
    for (const auto mode :
         {Object::BoundsMode::vehicle_local, Object::BoundsMode::unbounded_1,
          Object::BoundsMode::unbounded_2}) {
        skeleton.set_packed_bounds_state_for_script(
            static_cast<std::uint32_t>(mode));
        assert(!skeleton.is_stranded_on_foreign_render_plane());
    }
    skeleton.set_packed_bounds_state_for_script(free_state);
    assert(skeleton.is_stranded_on_foreign_render_plane());

    skeleton.limb_chain_heads.fill(nullptr);
    std::cout << "teleport plane: PASS\n";
}
