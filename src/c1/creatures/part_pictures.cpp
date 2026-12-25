#include "part_pictures.hpp"

#include <cstddef>

namespace creatures1::creatures {
namespace {

constexpr std::size_t kHeadPictureCount = kBodyPartSpriteFrameCounts[0];

// The 32-bit FNV-1a hash of the width and height of the first `count` pictures
// of a part.
std::uint32_t sizes_hash(const BodyPart& part, std::size_t count) {
    const display::Gallery* gallery = part.gallery();
    const std::size_t first = part.image_index_base();
    if (gallery == nullptr || gallery->images == nullptr ||
        first + count > gallery->image_count) {
        return 0;
    }
    std::uint32_t hash = 0x811c9dc5;
    for (std::size_t picture = 0; picture < count; ++picture) {
        const display::Image& image = gallery->images[first + picture];
        for (const int side : {image.width(), image.height()}) {
            hash = (hash ^ static_cast<std::uint32_t>(side)) * 0x01000193;
        }
    }
    return hash;
}

void show_picture(LimbPart& part, int picture) {
    part.attachment_frame_index = static_cast<std::uint8_t>(picture);
    part.set_image_index(
        static_cast<std::uint8_t>(part.image_index_base() + picture));
}

// The files by the hash of their pictures' sizes.
constexpr std::uint32_t kA060 = 0x434069e2;
constexpr std::uint32_t kI000 = 0x630b86ce;
constexpr std::uint32_t kK000 = 0x08f2605f;
constexpr std::uint32_t kL100 = 0x80cd5406;

} // namespace

void show_misplaced_pictures(LimbPart* head, LimbPart* left_arm,
                             LimbPart* right_arm) {
    // The old male Banana norn's head: the views to the left are stored in
    // reverse order.
    if (head != nullptr && head->attachment_frame_index >= 4 &&
        head->attachment_frame_index < 8 &&
        sizes_hash(*head, kHeadPictureCount) == kA060) {
        show_picture(*head, 11 - head->attachment_frame_index);
    }
    // The baby male Banana norn's left upper arm: the picture from behind is
    // the right arm's.  What it should be is the same drawing as the right arm
    // from the front, and it has the left arm's joints.
    if (left_arm != nullptr && right_arm != nullptr &&
        left_arm->attachment_frame_index == 9 &&
        sizes_hash(*left_arm, kAttachmentViewCount) == kI000 &&
        sizes_hash(*right_arm, kAttachmentViewCount) == kK000) {
        left_arm->set_image_index(
            static_cast<std::uint8_t>(right_arm->image_index_base() + 8));
    }
    // The male grendel's right hand: the pictures from the front and from
    // behind are exchanged.
    LimbPart* right_hand =
        right_arm != nullptr ? right_arm->next_in_chain : nullptr;
    if (right_hand != nullptr && right_hand->attachment_frame_index >= 8 &&
        sizes_hash(*right_hand, kAttachmentViewCount) == kL100) {
        show_picture(*right_hand, 17 - right_hand->attachment_frame_index);
    }
}

} // namespace creatures1::creatures
