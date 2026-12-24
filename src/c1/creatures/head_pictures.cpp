#include "head_pictures.hpp"

#include <cstddef>

namespace creatures1::creatures {
namespace {

constexpr std::size_t kHeadPictureCount = kBodyPartSpriteFrameCounts[0];

// The 32-bit FNV-1a hash of the width and height of each picture.
std::uint32_t head_sizes_hash(const BodyPart& head) {
    const display::Gallery* gallery = head.gallery();
    const std::size_t first = head.image_index_base();
    if (gallery == nullptr || gallery->images == nullptr ||
        first + kHeadPictureCount > gallery->image_count) {
        return 0;
    }
    std::uint32_t hash = 0x811c9dc5;
    for (std::size_t picture = 0; picture < kHeadPictureCount; ++picture) {
        const display::Image& image = gallery->images[first + picture];
        for (const int side : {image.width(), image.height()}) {
            hash = (hash ^ static_cast<std::uint32_t>(side)) * 0x01000193;
        }
    }
    return hash;
}

constexpr std::uint32_t kA060 = 0x434069e2;  // A060.spr

} // namespace

std::uint8_t head_picture_of_view(const BodyPart& head, std::uint8_t view) {
    if (view >= 4 && view < 8 && head_sizes_hash(head) == kA060) {
        return static_cast<std::uint8_t>(11 - view);
    }
    return view;
}

} // namespace creatures1::creatures
