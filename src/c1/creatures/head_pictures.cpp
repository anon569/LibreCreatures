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

// The heads by the hash of their sizes, named after their .spr files.
constexpr std::uint32_t kA002 = 0x0dfd0f8b;
constexpr std::uint32_t kA003 = 0x09cb8d09;
constexpr std::uint32_t kA006 = 0xc5431c7c;
constexpr std::uint32_t kA007 = 0x98981f65;
constexpr std::uint32_t kA010 = 0xe59a8d5d;
constexpr std::uint32_t kA016 = 0xa38aab7d;
constexpr std::uint32_t kA020 = 0xcec9f345;
constexpr std::uint32_t kA022 = 0xdb074c9a;
constexpr std::uint32_t kA026 = 0x3741892d;
constexpr std::uint32_t kA060 = 0x434069e2;
constexpr std::uint32_t kA061 = 0x6445deb5;
constexpr std::uint32_t kA062 = 0x9a9f2a05;
constexpr std::uint32_t kA066 = 0x983641f9;
constexpr std::uint32_t kA406 = 0x419791e5;
constexpr std::uint32_t kA416 = 0x996975d5;  // and A466.spr
constexpr std::uint32_t kA420 = 0x2f42a995;
constexpr std::uint32_t kA421 = 0x734cde15;
constexpr std::uint32_t kA426 = 0x7d7cb34d;
constexpr std::uint32_t kA460 = 0x4ed41002;

struct ShiftedPicture {
    std::uint32_t head;
    std::uint8_t picture;
    std::int8_t x;
    std::int8_t y;
};

// Pictures 13 to 22 are the ten views with the eyes shut.  They are the same
// drawings as 0 to 9, so the shift is exact.  In the faces (10 to 12, and 23
// to 25 with the eyes shut) it is the skull's.  Shifts of one pixel, which
// most heads have somewhere, are left out.
constexpr ShiftedPicture kShiftedPictures[] = {
    {kA002, 10, 0, -2}, {kA002, 11, 0, -2}, {kA002, 12, 1, -2},
    {kA002, 13, 1, 2}, {kA002, 21, 0, -2}, {kA002, 23, 0, -2},
    {kA002, 24, 0, -2}, {kA002, 25, 1, -2},
    {kA003, 19, -3, 0},
    {kA006, 11, 3, 0}, {kA006, 12, -5, 3}, {kA006, 24, 4, 0},
    {kA006, 25, -4, 4},
    {kA007, 19, -3, 0},
    {kA010, 10, 0, 2}, {kA010, 23, 0, 2},
    {kA016, 11, 6, -2}, {kA016, 12, -3, 4}, {kA016, 24, 6, -2},
    {kA016, 25, -3, 4},
    {kA020, 10, -1, -4}, {kA020, 12, -2, -3}, {kA020, 23, -1, -5},
    {kA020, 25, -2, -3},
    {kA022, 19, -2, 0},
    {kA026, 11, 6, -2}, {kA026, 12, -5, 4}, {kA026, 24, 6, -2},
    {kA026, 25, -5, 4},
    {kA060, 10, 1, 3}, {kA060, 17, 2, 1}, {kA060, 23, 1, 3},
    {kA061, 10, 8, 1}, {kA061, 23, 8, 1},
    {kA062, 19, -3, 0},
    {kA066, 11, 5, -2}, {kA066, 12, -4, 4}, {kA066, 24, 5, -2},
    {kA066, 25, -4, 4},
    {kA406, 11, 4, -2}, {kA406, 12, -4, 2}, {kA406, 24, 4, -2},
    {kA406, 25, -4, 2},
    {kA416, 11, 7, -2}, {kA416, 12, -3, 3}, {kA416, 24, 6, -2},
    {kA416, 25, -3, 3},
    {kA420, 12, -2, 0}, {kA420, 16, 4, 3}, {kA420, 17, 3, 1},
    {kA420, 18, 2, 0}, {kA420, 20, 1, 3}, {kA420, 25, -3, 0},
    {kA421, 10, 0, -2}, {kA421, 11, 0, -2}, {kA421, 12, 0, -2},
    {kA421, 23, 0, -2}, {kA421, 24, 0, -2}, {kA421, 25, 0, -2},
    {kA426, 11, 6, -2}, {kA426, 12, -5, 4}, {kA426, 24, 6, -2},
    {kA426, 25, -5, 4},
    {kA460, 11, -3, -1}, {kA460, 12, 1, 4}, {kA460, 13, 2, 2},
    {kA460, 14, 5, 5}, {kA460, 15, 3, 2}, {kA460, 16, 10, 5},
    {kA460, 17, 6, 1}, {kA460, 18, 9, 5}, {kA460, 19, 2, 2}, {kA460, 20, 1, 5},
    {kA460, 24, -3, -1},
};

} // namespace

std::uint8_t head_picture_of_view(const BodyPart& head, std::uint8_t view) {
    if (view >= 4 && view < 8 && head_sizes_hash(head) == kA060) {
        return static_cast<std::uint8_t>(11 - view);
    }
    return view;
}

HeadPictureShift head_picture_shift(const BodyPart& head,
                                    std::uint8_t picture) {
    if (picture < kAttachmentViewCount) {
        return {};
    }
    const std::uint32_t hash = head_sizes_hash(head);
    for (const ShiftedPicture& shifted : kShiftedPictures) {
        if (shifted.head == hash && shifted.picture == picture) {
            return {shifted.x, shifted.y};
        }
    }
    return {};
}

} // namespace creatures1::creatures
