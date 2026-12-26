#include "part_pictures.hpp"

#include <algorithm>
#include <cstddef>
#include <iterator>

namespace creatures1::creatures {
namespace {

constexpr std::size_t kHeadPictureCount = kBodyPartSpriteFrameCounts[0];

constexpr std::uint32_t kHashStart = 0x811c9dc5;

std::uint32_t add_to_hash(std::uint32_t hash, std::uint32_t value) {
    return (hash ^ value) * 0x01000193;
}

// The 32-bit FNV-1a hash of the width, the height and the pixels of a picture.
std::uint32_t picture_hash(const std::uint8_t* pixels, int width, int height) {
    std::uint32_t hash = add_to_hash(
        add_to_hash(kHashStart, static_cast<std::uint32_t>(width)),
        static_cast<std::uint32_t>(height));
    const std::size_t count =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    for (std::size_t at = 0; at < count; ++at) {
        hash = add_to_hash(hash, pixels[at]);
    }
    return hash;
}

// The 32-bit FNV-1a hash of the width and height of the first `count` pictures
// of a part.
std::uint32_t sizes_hash(const BodyPart& part, std::size_t count) {
    const display::Gallery* gallery = part.gallery();
    const std::size_t first = part.image_index_base();
    if (gallery == nullptr || gallery->images == nullptr ||
        first + count > gallery->image_count) {
        return 0;
    }
    std::uint32_t hash = kHashStart;
    for (std::size_t picture = 0; picture < count; ++picture) {
        const display::Image& image = gallery->images[first + picture];
        for (const int side : {image.width(), image.height()}) {
            hash = add_to_hash(hash, static_cast<std::uint32_t>(side));
        }
    }
    return hash;
}

void show_picture(LimbPart& part, int picture) {
    part.attachment_frame_index = static_cast<std::uint8_t>(picture);
    part.set_image_index(
        static_cast<std::uint8_t>(part.image_index_base() + picture));
}

// The files of row 117 by the hash of their pictures' sizes.
constexpr std::uint32_t kI000 = 0x630b86ce;
constexpr std::uint32_t kK000 = 0x08f2605f;
constexpr std::uint32_t kL100 = 0x80cd5406;

// The heads by the hash of the sizes, named after their .spr files.
constexpr std::uint32_t kA000 = 0xe906e115;
constexpr std::uint32_t kA001 = 0xb85c5a05;
constexpr std::uint32_t kA002 = 0x0dfd0f8b;
constexpr std::uint32_t kA003 = 0x09cb8d09;
constexpr std::uint32_t kA004 = 0xdb1670e5;
constexpr std::uint32_t kA005 = 0x9ade6835;
constexpr std::uint32_t kA006 = 0xc5431c7c;
constexpr std::uint32_t kA007 = 0x98981f65;
constexpr std::uint32_t kA010 = 0xe59a8d5d;
constexpr std::uint32_t kA012 = 0x6993cf3d;
constexpr std::uint32_t kA014 = 0xb093a60c;
constexpr std::uint32_t kA015 = 0x580580a5;  // and A065.spr
constexpr std::uint32_t kA016 = 0xa38aab7d;
constexpr std::uint32_t kA020 = 0xcec9f345;
constexpr std::uint32_t kA021 = 0xd77c7664;
constexpr std::uint32_t kA022 = 0xdb074c9a;
constexpr std::uint32_t kA024 = 0xdb5145f1;
constexpr std::uint32_t kA025 = 0xf7f882f9;
constexpr std::uint32_t kA026 = 0x3741892d;
constexpr std::uint32_t kA060 = 0x434069e2;
constexpr std::uint32_t kA061 = 0x6445deb5;
constexpr std::uint32_t kA062 = 0x9a9f2a05;
constexpr std::uint32_t kA064 = 0xa758c685;
constexpr std::uint32_t kA066 = 0x983641f9;
constexpr std::uint32_t kA400 = 0xc125c9a6;
constexpr std::uint32_t kA401 = 0x456e3820;
constexpr std::uint32_t kA402 = 0xbf1fbcd1;
constexpr std::uint32_t kA404 = 0xd59bb795;
// A405.spr has the sizes of A005.spr and is told from it by its .att file.
constexpr std::uint32_t kA405 = kA005 + 1;
constexpr std::uint32_t kA406 = 0x419791e5;
constexpr std::uint32_t kA410 = 0xd7d2549d;
constexpr std::uint32_t kA411 = 0xe4a0c108;
constexpr std::uint32_t kA415 = 0xebcdd449;
constexpr std::uint32_t kA416 = 0x996975d5;  // and A466.spr
constexpr std::uint32_t kA420 = 0x2f42a995;
constexpr std::uint32_t kA421 = 0x734cde15;
constexpr std::uint32_t kA422 = 0xf5290467;
constexpr std::uint32_t kA425 = 0x473c9539;
constexpr std::uint32_t kA426 = 0x7d7cb34d;
constexpr std::uint32_t kA460 = 0x4ed41002;
constexpr std::uint32_t kA461 = 0xf4352355;
constexpr std::uint32_t kA465 = 0x831b9195;
constexpr std::uint32_t kA500 = 0xf3d480cd;

struct ShiftedPicture {
    std::uint32_t head;
    std::uint8_t picture;
    std::int8_t x;
    std::int8_t y;
};

// Pictures 13 to 22 are the ten views with the eyes shut.  They are the same
// drawings as 0 to 9, so the shift is exact; eight of A020's and A060's lie
// between two whole pixels and get the nearer one.  In the faces (10 to 12, and
// 23 to 25 with the eyes shut) it is the skull's.
constexpr ShiftedPicture kShiftedPictures[] = {
    {kA000, 10, -1, 0}, {kA000, 11, -1, 0}, {kA000, 12, -1, 0},
    {kA000, 23, -1, 0}, {kA000, 24, -1, 0}, {kA000, 25, -1, 0},
    {kA001, 10, 0, 1}, {kA001, 14, 1, 1}, {kA001, 15, 0, -1},
    {kA001, 16, -1, 0}, {kA001, 18, -1, 0}, {kA001, 19, 1, 0},
    {kA001, 20, 0, 1}, {kA001, 23, 0, 1}, {kA001, 25, -1, 0},
    {kA002, 10, 0, -2}, {kA002, 11, 0, -2}, {kA002, 12, 1, -2},
    {kA002, 13, 1, 2}, {kA002, 14, 0, 1}, {kA002, 15, 0, -1}, {kA002, 16, 1, 0},
    {kA002, 17, -1, 0}, {kA002, 18, 0, 1}, {kA002, 21, 0, -2},
    {kA002, 23, 0, -2}, {kA002, 24, 0, -2}, {kA002, 25, 1, -2},
    {kA003, 16, -1, 0}, {kA003, 19, -3, 0},
    {kA004, 10, -1, 0}, {kA004, 23, -1, 0},
    {kA005, 10, 1, 0}, {kA005, 11, 1, -1}, {kA005, 12, 2, 0},
    {kA005, 18, -1, 0}, {kA005, 19, 1, 0}, {kA005, 20, 1, 0}, {kA005, 21, 1, 0},
    {kA005, 23, 1, 0}, {kA005, 24, 0, -1}, {kA005, 25, 1, 0},
    {kA006, 10, 0, 1}, {kA006, 11, 3, 0}, {kA006, 12, -4, 3},
    {kA006, 22, -1, 0}, {kA006, 23, 0, 1}, {kA006, 24, 4, 0},
    {kA006, 25, -3, 4},
    {kA007, 19, -3, 0}, {kA007, 22, -1, 0},
    {kA010, 10, 0, 2}, {kA010, 23, 0, 2}, {kA010, 25, -1, 0},
    {kA012, 11, 0, 1}, {kA012, 24, 0, 1},
    {kA014, 10, -1, 0}, {kA014, 11, -1, 0}, {kA014, 17, 0, -1},
    {kA015, 10, -1, 2}, {kA015, 11, -1, -1}, {kA015, 17, -1, 0},
    {kA015, 21, -1, 0}, {kA015, 23, -1, 2}, {kA015, 24, -1, -1},
    {kA015, 25, -1, 0},
    {kA016, 10, 1, 0}, {kA016, 11, 6, -2}, {kA016, 12, -2, 3},
    {kA016, 18, 1, 0}, {kA016, 19, 1, 0}, {kA016, 22, -1, 0},
    {kA016, 24, 6, -2}, {kA016, 25, -2, 3},
    {kA020, 10, -1, -4}, {kA020, 11, -2, 0}, {kA020, 12, -2, -3},
    {kA020, 13, -1, 0}, {kA020, 14, -1, 0}, {kA020, 17, 1, 0},
    {kA020, 18, -1, 0}, {kA020, 19, 1, 0}, {kA020, 20, 1, 0},
    {kA020, 23, -1, -5}, {kA020, 24, -2, 0}, {kA020, 25, -2, -3},
    {kA021, 12, 1, 0}, {kA021, 17, -1, 0}, {kA021, 25, 0, 1},
    {kA022, 13, -1, 0}, {kA022, 14, -1, 0}, {kA022, 15, 0, -1},
    {kA022, 16, 1, -1}, {kA022, 17, -1, 1}, {kA022, 18, 0, 1},
    {kA022, 19, -2, 0}, {kA022, 20, 0, 1},
    {kA024, 22, -1, 0}, {kA024, 25, 1, 0},
    {kA025, 10, -1, 1}, {kA025, 11, -1, -1}, {kA025, 17, 1, 0},
    {kA025, 23, -1, 1}, {kA025, 24, 0, -1},
    {kA026, 11, 6, -2}, {kA026, 12, -5, 3}, {kA026, 19, -1, 0},
    {kA026, 20, 1, 0}, {kA026, 24, 6, -2}, {kA026, 25, -5, 3},
    {kA060, 10, 1, 3}, {kA060, 11, -1, 0}, {kA060, 13, -1, 0},
    {kA060, 14, -1, 0}, {kA060, 16, 1, 0}, {kA060, 17, 2, 0}, {kA060, 23, 1, 3},
    {kA060, 25, -1, 0},
    {kA061, 10, 8, 1}, {kA061, 23, 8, 1},
    {kA062, 19, -3, 0},
    {kA064, 10, -1, 0}, {kA064, 12, 0, -1}, {kA064, 24, 1, 0},
    {kA066, 11, 5, -2}, {kA066, 12, -4, 3}, {kA066, 18, 1, 0},
    {kA066, 24, 5, -2}, {kA066, 25, -4, 3},
    {kA400, 10, 1, 0}, {kA400, 17, 1, 0}, {kA400, 18, 1, 0}, {kA400, 19, 0, -1},
    {kA400, 21, 1, 0}, {kA400, 23, 1, 0}, {kA400, 24, 1, 0},
    {kA401, 18, 0, -1}, {kA401, 20, 1, 0},
    {kA402, 13, 0, 1}, {kA402, 16, 1, 0}, {kA402, 17, 1, 0}, {kA402, 19, -1, 0},
    {kA402, 25, 0, 1},
    {kA404, 10, 1, 0}, {kA404, 11, 1, 0}, {kA404, 12, 1, 0}, {kA404, 23, 1, 0},
    {kA404, 24, 1, 0}, {kA404, 25, 1, 0},
    {kA405, 17, -1, 0}, {kA405, 24, -1, 0}, {kA405, 25, -1, 0},
    {kA406, 11, 4, -2}, {kA406, 12, -3, 1}, {kA406, 24, 4, -2},
    {kA406, 25, -3, 1},
    {kA410, 11, 1, 0}, {kA410, 12, 1, 0}, {kA410, 17, -1, 0}, {kA410, 21, 0, 1},
    {kA410, 24, 1, 1},
    {kA411, 18, 1, 0}, {kA411, 19, 1, 0},
    {kA415, 10, -1, 2}, {kA415, 11, -2, -1}, {kA415, 17, 1, 0},
    {kA415, 19, -1, 0}, {kA415, 23, -1, 2}, {kA415, 24, -1, -1},
    {kA415, 25, -1, 0},
    {kA416, 10, 1, -1}, {kA416, 11, 7, -2}, {kA416, 12, -3, 2},
    {kA416, 18, 1, 0}, {kA416, 21, 1, 0}, {kA416, 23, 2, -1},
    {kA416, 24, 6, -2}, {kA416, 25, -3, 2},
    {kA420, 10, -1, 0}, {kA420, 11, -2, 0}, {kA420, 12, -2, 0},
    {kA420, 13, 0, 1}, {kA420, 14, 1, 0}, {kA420, 15, 1, 0}, {kA420, 16, 4, 3},
    {kA420, 17, 3, 1}, {kA420, 18, 2, 0}, {kA420, 19, 1, 0}, {kA420, 20, 1, 3},
    {kA420, 21, -1, 0}, {kA420, 23, -1, 0}, {kA420, 24, -2, 0},
    {kA420, 25, -3, 0},
    {kA421, 10, 0, -2}, {kA421, 11, 0, -2}, {kA421, 12, 0, -2},
    {kA421, 19, -1, 0}, {kA421, 21, 0, -1}, {kA421, 23, 0, -2},
    {kA421, 24, 0, -2}, {kA421, 25, 0, -2},
    {kA422, 13, 1, 1}, {kA422, 14, 1, 1}, {kA422, 15, 1, 1}, {kA422, 18, -1, 0},
    {kA422, 19, -1, 0}, {kA422, 20, 1, 0},
    {kA425, 10, -2, 1}, {kA425, 11, -1, -1}, {kA425, 18, 1, 0},
    {kA425, 22, 1, 0}, {kA425, 23, -3, 1}, {kA425, 24, -2, -1},
    {kA426, 11, 6, -2}, {kA426, 12, -5, 3}, {kA426, 19, -1, 0},
    {kA426, 24, 6, -2}, {kA426, 25, -5, 3},
    {kA460, 10, -1, -1}, {kA460, 11, -3, -1}, {kA460, 12, 1, 3},
    {kA460, 13, 2, 2}, {kA460, 14, 5, 5}, {kA460, 15, 3, 2}, {kA460, 16, 10, 5},
    {kA460, 17, 6, 1}, {kA460, 18, 9, 5}, {kA460, 19, 2, 2}, {kA460, 20, 1, 5},
    {kA460, 23, -1, -1}, {kA460, 24, -3, -1}, {kA460, 25, 0, -1},
    {kA461, 18, 1, 0}, {kA461, 25, 1, 0},
    {kA465, 10, -1, 0}, {kA465, 11, -2, -1}, {kA465, 17, -1, 0},
    {kA465, 23, -1, 0}, {kA465, 24, -1, -1},
    {kA500, 13, 1, 0}, {kA500, 25, -1, 0},
};

// The marks of row 120 by the hash of the picture.
struct StrayMark {
    std::uint32_t picture;
    std::uint8_t x;
    std::uint8_t y;
    std::uint8_t width;
    std::uint8_t height;
};
constexpr StrayMark kStrayMarks[] = {
    {0x9060b11c, 7, 29, 1, 1},  // C011.spr 9
    {0xc2f7cd5b, 8, 23, 9, 1},  // D011.spr 3
    {0xc2f7cd5b, 20, 23, 3, 1},  // D011.spr 3
    {0xf1edd1d6, 6, 29, 1, 1},  // F011.spr 9
    {0xf1edd1d6, 14, 29, 2, 1},  // F011.spr 9
    {0x7b752736, 7, 23, 3, 1},  // G011.spr 7
    {0x7b752736, 13, 23, 9, 1},  // G011.spr 7
    {0x5c2a102b, 5, 0, 1, 1},  // G011.spr 9
    {0x5c2a102b, 13, 0, 2, 1},  // G011.spr 9
    {0x4d55173c, 2, 5, 1, 2},  // I011.spr 8
    {0x56a94e22, 7, 8, 1, 19},  // J011.spr 4
    {0xf26e7aaa, 20, 7, 1, 19},  // L011.spr 0
    {0xc71593d5, 0, 0, 1, 6},  // E004.spr 8
    {0xac273f19, 2, 11, 1, 1},  // I400.spr 0
    {0x97ea6911, 2, 22, 1, 1},  // A002.spr 13
    {0xd5e2fc65, 26, 8, 1, 1},  // A022.spr 11
    {0xd9a17b74, 26, 8, 1, 1},  // A022.spr 12
    {0xd9a17b74, 42, 8, 1, 1},  // A022.spr 12
    {0x7c0d969e, 53, 17, 1, 1},  // A061.spr 14
    {0x88332b9c, 2, 17, 1, 1},  // A061.spr 18
    {0xb9325c6c, 42, 8, 1, 1},  // A062.spr 12
    {0xdb419ebb, 0, 18, 1, 1},  // A401.spr 14
    {0xdb419ebb, 0, 22, 1, 2},  // A401.spr 14
    {0xb0fb12bc, 13, 1, 1, 1},  // A411.spr 18
    {0xb0fb12bc, 22, 1, 2, 1},  // A411.spr 18
    {0x6d8dff43, 25, 49, 1, 1},  // A411.spr 20
    {0x6d8dff43, 28, 49, 2, 1},  // A411.spr 20
    {0x0747c0b7, 7, 32, 1, 1},  // A422.spr 9 and 22
    {0x0747c0b7, 8, 33, 1, 1},  // A422.spr 9 and 22
    {0x69623cf2, 7, 32, 1, 1},  // A462.spr 9 and 22
    {0x69623cf2, 8, 33, 1, 1},  // A462.spr 9 and 22
    {0xf3d99798, 52, 11, 1, 1},  // A462.spr 23
    {0x7b6948eb, 0, 3, 1, 1},  // A500.spr 2
    {0xfdbebe84, 1, 11, 1, 1},  // B401.spr 0
    {0x3183a0c5, 12, 37, 1, 1},  // B401.spr 3
    {0x78cfb9ab, 18, 14, 1, 1},  // C401.spr 3
    {0xa2d02910, 3, 11, 1, 1},  // D402.spr 0
    {0xa2d02910, 3, 12, 2, 1},  // D402.spr 0
    {0xa1f4264c, 21, 9, 1, 2},  // D412.spr 4
    {0xa1f4264c, 6, 10, 1, 1},  // D412.spr 4
    {0x3afd62c5, 3, 18, 1, 1},  // G402.spr 2
    {0x3afd62c5, 3, 19, 2, 1},  // G402.spr 2
    {0x9d5f3898, 7, 12, 1, 1},  // G411.spr 2
    {0x61367e9c, 5, 12, 1, 1},  // G411.spr 3
    {0x61367e9c, 19, 13, 1, 1},  // G411.spr 3
    {0x61367e9c, 18, 19, 1, 1},  // G411.spr 3
    {0x61367e9c, 12, 20, 1, 1},  // G411.spr 3
    {0xe17299b3, 17, 8, 1, 1},  // H401.spr 7
    {0x6c30e4a9, 9, 5, 1, 1},  // I004.spr 5
    {0x8fc972db, 1, 1, 1, 1},  // I401.spr 2
    {0x46ff3b3a, 2, 7, 1, 1},  // J002.spr and J402.spr 6
    {0xa5eb43eb, 14, 18, 1, 1},  // J414.spr and J464.spr 4
    {0xa5eb43eb, 14, 20, 1, 1},  // J414.spr and J464.spr 4
    {0xd19994f9, 20, 0, 4, 1},  // J414.spr 6
    {0xbe96fa82, 20, 0, 4, 1},  // J464.spr 6
    {0x44b961af, 0, 5, 1, 1},  // K004.spr 1
    {0x86f5a80b, 15, 20, 1, 1},  // L402.spr 7
    {0x86f5a80b, 14, 21, 2, 1},  // L402.spr 7
    {0x1c5d0930, 8, 15, 1, 1},  // L402.spr 8
    {0xa622bab0, 1, 18, 1, 1},  // L414.spr 0
    {0xa622bab0, 1, 20, 1, 1},  // L414.spr 0
    {0x7af66911, 3, 0, 4, 1},  // L414.spr 2
    {0x748bfdf8, 0, 18, 1, 1},  // L464.spr 0
    {0x748bfdf8, 0, 20, 1, 1},  // L464.spr 0
    {0x50e1e541, 4, 1, 4, 1},  // L464.spr 2
};

// The pictures that keep some of the sheet they were drawn on at the edge of
// the drawing.  It was white or magenta; nothing else in these pictures has one
// of the two colours.
constexpr std::uint8_t kSheetWhite = 255;
constexpr std::uint8_t kSheetMagenta = 151;
constexpr std::uint32_t kSheetPictures[] = {
    // A000.spr 11 and 24
    0xdeb8ff9a, 0x6aa1b5bc,
    // A022.spr, all of it
    0xb4172d84, 0x68fa0cca, 0x69015f3b, 0x1c160534, 0x6887e228, 0x726a4802,
    0x99f2b05e, 0xdb3dab36, 0xb4ba1d6d, 0x2329cee5, 0x5304bc44, 0xd5e2fc65,
    0xd9a17b74, 0x69ff5606, 0xd6d4408e, 0xf9275369, 0x8a7423b6, 0x39cb8f02,
    0x1561ac08, 0x293ccb5c, 0xa403057a, 0x4f55b766, 0x5f05842b, 0x9a30bb30,
    0xc990a296,
    // A062.spr, all of it
    0xb6ba4276, 0x94f1c79e, 0x4d87d833, 0xfcba4b47, 0x12309a94, 0xf8d78dee,
    0x061288af, 0x981267a3, 0x41a26cc5, 0x1634a6ae, 0xc4d208de, 0x23b36dbb,
    0xb9325c6c, 0x47389e56, 0xa49e1d88, 0xfd27d7ce, 0x452562cc, 0x02a22ca0,
    0xcf3c4dbc, 0xf2e7724e, 0x99174f54, 0x9f951ed3, 0xed8fb0aa, 0x7d46ad00,
    0x32647551,
    // A422.spr, all but 3, 7, 16 and 20
    0x6ef4c13f, 0x905223e3, 0x39500f5c, 0x5a5ff0e3, 0xc32042f4, 0xac0520b2,
    0x1dc7fef3, 0x0747c0b7, 0x8353f0f7, 0x0ad38ce5, 0x96bdfc6e, 0x908a9cfa,
    0xd6920b53, 0xed9db1bf, 0x443937de, 0xcc66f45b, 0x9588dd2c, 0x694440c6,
    0x62dc6f67, 0x58eb3417, 0x79cdc631,
    // A462.spr 8 to 12 and 21 to 25
    0xa2546942, 0x69623cf2, 0xe0ec313d, 0xf47316a5, 0xc5d2bad0, 0xb2b3d1ac,
    0xf3d99798, 0xabebf732, 0x296cd488,
    // G411.spr 2 and 3
    0x9d5f3898, 0x61367e9c,
};

// The pictures of row 122.
constexpr CutPicture kCutPictures[] = {
    {0x0d2f5408, 0xf9ab0171, 21, false, 1, 0},  // A005.spr 8
    {0xb7277dfa, 0xb0de7bee, 11, false, 1, 0},  // A005.spr 24
    {0xc657c9f9, 0xe8969c86, 24, false, 1, 0},  // A006.spr 11
    {0xa80c2842, 0x4a524433, 25, false, 1, 1},  // A006.spr 12
    {0x6cca5a49, 0xb1030e87, 0, true, 3, 0},  // A015.spr 17
    {0xa0b0516a, 0xfb4c36c1, 8, false, 1, 0},  // A015.spr 21
    {0x3cca293e, 0xbdaed8fc, 12, false, 1, 0},  // A015.spr 25
    {0xc5a81ac1, 0x5650d7e8, 1, true, 4, 0},  // A016.spr 5
    {0xf07b2b78, 0x740ac76c, 2, true, 3, 0},  // A016.spr 6
    {0xd27db2a2, 0xdd8ae98f, 10, false, 1, 0},  // A016.spr 23
    {0x5d3779ed, 0x58da5b1a, 0, true, 4, 0},  // A025.spr 4
    {0x90db9d4a, 0xec76e862, 24, false, 1, 0},  // A025.spr 11
    {0x1146785b, 0x99b8071b, 3, true, 1, 0},  // A026.spr 7
    {0xafcf0a2f, 0x26c0bc72, 2, true, 2, 0},  // A026.spr 19
    {0xa226ed99, 0xc25c8491, 8, false, 1, 0},  // A065.spr 21
    {0x8c02b17c, 0xabe09ae3, 12, false, 1, 0},  // A065.spr 25
    {0x147f7cf4, 0x7045717f, 1, true, 4, 0},  // A066.spr 5
    {0x27d6867d, 0x0fa7c4d3, 11, false, 1, 0},  // A405.spr 24
    {0x6814d3e1, 0xea261d06, 12, false, 1, 0},  // A405.spr 25
    {0xccacd2e9, 0x3b5d9db0, 7, true, 3, 0},  // A415.spr 3
    {0xca823d65, 0x32d19bef, 24, false, 1, 0},  // A415.spr 11
    {0xa31884be, 0x889566b8, 2, true, 3, 0},  // A415.spr 19
    {0xcbcb8339, 0x545cc64c, 1, true, 3, 0},  // A416.spr 5
    {0x2c333ebf, 0x897a0ce6, 21, false, 1, 0},  // A416.spr 8
    {0xab9f8b31, 0xbcb0015a, 23, false, 1, 0},  // A416.spr 10
    {0x5c0c2a03, 0xac8f9bbf, 11, false, 1, 0},  // A416.spr 24
    {0x97b1a894, 0x952a2fa3, 1, true, 4, 0},  // A425.spr 5
    {0x9180e7af, 0x0d6cf033, 2, true, 4, 0},  // A425.spr 6
    {0xcc63d76b, 0x0d6cf033, 2, true, 4, 0},  // A425.spr 19
    {0x88be2e75, 0xe49c43dc, 2, true, 2, 0},  // A426.spr 19
    {0x51cb5247, 0xc8ffc4aa, 24, false, 1, 0},  // A465.spr 11
    {0x59394582, 0x76041fd7, 1, true, 3, 0},  // A466.spr 5
    {0x01283077, 0xddb248ba, 21, false, 1, 0},  // A466.spr 8
    {0x3d0e7ec3, 0xbbf73ab2, 23, false, 1, 0},  // A466.spr 10
    {0xfb6b9210, 0x5649e406, 11, false, 1, 0},  // A466.spr 24
    {0x85c973a0, 0x72ce8e95, 0, true, 1, 0},  // B015.spr and B065.spr 4
    {0xa8ed0c09, 0xdb834d7a, 0, true, 1, 0},  // B016.spr and B066.spr 4
    {0xf0ebdc07, 0x333aa3d5, 3, true, 4, 0},  // B024.spr 7
    {0x4e7075cf, 0xdd36649d, 6, true, 4, 0},  // B026.spr 2
    {0xa3037398, 0xe6ccf6a5, 0, true, 1, 0},  // B026.spr 4
    {0x48a1e8d6, 0xa052b454, 1, true, 4, 0},  // B026.spr 5
    {0xb13c84ed, 0x9353973a, 6, true, 4, 0},  // B426.spr 2
    {0x51f96709, 0x484c5f7f, 0, true, 1, 0},  // B426.spr 4
    {0x818c4730, 0xac7b3576, 1, true, 4, 0},  // B426.spr 5
    {0xe1ed1427, 0x6609c59a, 0, true, 2, 0},  // B465.spr 4
    {0x658e2bcc, 0x435f65d1, 1, true, 2, 0},  // B465.spr 5
    {0xeb311231, 0x88dd1f5d, 2, true, 3, 0},  // B465.spr 6
    {0x5fd942cd, 0xff846966, 2, true, 2, 0},  // C026.spr 6
    {0xc1fefc9d, 0x1023549b, 3, true, 2, 0},  // C026.spr 7
    {0xc2b4a47d, 0x78dd29a3, 7, true, 0, 0},  // C416.spr and C466.spr 3
    {0x573bf5ac, 0x4e44711d, 2, true, 2, 0},  // C426.spr 6
    {0xd56c2419, 0x7d429eed, 3, true, 2, 0},  // C426.spr 7
    {0x794f57e2, 0x1f0b6e49, 3, true, 2, 0},  // D026.spr 7
    {0xa575b001, 0x25080afc, 3, true, 2, 0},  // D426.spr 7
    {0xaeec6b58, 0x5d4d75f3, 2, true, 4, 0},  // F006.spr 6
    {0x4b1bbf87, 0xf7f1c4a0, 0, true, 2, 0},  // F416.spr and F466.spr 4
    {0xbc601818, 0x792ccdd0, 4, true, 3, 0},  // F426.spr 0
    {0x73630133, 0xa9fdf720, 1, true, 3, 0},  // F426.spr 5
    {0xc9b9cffb, 0x97bb3ed9, 3, true, 3, 0},  // G026.spr 7
    {0x00aa781d, 0x2f3be325, 3, true, 3, 0},  // G426.spr 7
    {0x3e8ed619, 0xa67377dd, 6, true, 2, 0},  // H004.spr 2
    {0xf9db9734, 0xb00f0624, 3, true, 2, 0},  // I026.spr 7
    {0x8b7be617, 0x78d41eda, 5, true, 2, 0},  // I416.spr and I466.spr 1
    {0x12b4bbcd, 0xa4597a07, 3, true, 2, 0},  // I426.spr 7
    {0x678bd6ee, 0x1eb85765, 5, true, 3, 0},  // J416.spr and J466.spr 1
    {0xe16b0135, 0xdd752b19, 5, true, 1, 0},  // K016.spr and K066.spr 1
    {0xa15bb345, 0x2cb4deab, 5, true, 1, -1},  // L006.spr 1
    {0x08b75ae1, 0x38252429, 3, true, 4, 0},  // L026.spr 7
    {0xa395d8e2, 0x70da87d8, 3, true, 4, 0},  // L426.spr 7
};

// A sprite file by the first four letters of its name.
constexpr display::SpriteFileId sprite_file(const char (&name)[5]) {
    return static_cast<display::SpriteFileId>(name[0]) |
           static_cast<display::SpriteFileId>(name[1]) << 8 |
           static_cast<display::SpriteFileId>(name[2]) << 16 |
           static_cast<display::SpriteFileId>(name[3]) << 24;
}

// The pictures of row 122 whose column comes from several others.
constexpr EdgePiece kEdgePieces[] = {
    // C005.spr 1
    {0x4c14dbea, 0x89154bf8, sprite_file("C025"), 1,
     {{5, 0, 7, 2}, {7, 0, 10, 3}, {10, 0, 14, 1}}},
    // C405.spr 7
    {0x36b3948f, 0x749c1fd2, sprite_file("C425"), 7,
     {{10, 0, 14, 2}, {12, 0, 17, 1}}},
    // C415.spr 7
    {0x2359c1bb, 0x5ec00038, sprite_file("C465"), 7, {{11, 0, 11, 5}}},
    // C465.spr 8
    {0x9f48f38e, 0xdc433f4b, sprite_file("C415"), 8, {{0, 0, 0, 19}}},
    // D026.spr 8
    {0x84528cfc, 0x7733830f, sprite_file("D016"), 8,
     {{0, 0, 0, 2}, {10, 0, 8, 5}}},
    // D405.spr 6
    {0xce6c8aac, 0x1b8d12d2, sprite_file("D425"), 6,
     {{0, 1, 0, 2}, {2, 1, 3, 2}, {4, 1, 6, 2}, {6, 1, 9, 3}, {9, 1, 13, 2},
      {11, 1, 16, 3}, {14, 1, 20, 2}}},
    // D405.spr 7
    {0xb039eadf, 0xc7d90d02, sprite_file("D425"), 7,
     {{10, 1, 14, 2}, {12, 1, 17, 1}}},
    // E015.spr 8
    {0xa3d60f01, 0x8d751d56, sprite_file("C015"), 6,
     {{2, 3, 17, 1}, {3, 3, 17, 1}}},
    {0xa3d60f01, 0xa3d60f01, sprite_file("E015"), 8, {{4, 1, 3, 1}}},
    {0xa3d60f01, 0x2d712756, sprite_file("E025"), 8, {{5, 0, 6, 1}}},
    // E065.spr 8
    {0xd1e9aeb5, 0x8d751d56, sprite_file("C065"), 6,
     {{2, 3, 17, 1}, {3, 3, 17, 1}}},
    {0xd1e9aeb5, 0xd1e9aeb5, sprite_file("E065"), 8, {{4, 1, 3, 1}}},
    {0xd1e9aeb5, 0x2d712756, sprite_file("E025"), 8, {{5, 0, 6, 1}}},
    // E405.spr 8
    {0xce934f99, 0x841970cb, sprite_file("E425"), 8,
     {{2, 1, 3, 2}, {4, 1, 6, 1}}},
    // E465.spr 8
    {0x756b5618, 0x65d445c6, sprite_file("E415"), 8, {{2, 0, 2, 4}}},
    // F005.spr 9
    {0xbdc57221, 0xbda67654, sprite_file("F025"), 9,
     {{0, 1, 1, 2}, {2, 1, 4, 2}, {4, 1, 7, 3}, {7, 1, 11, 2}, {9, 1, 14, 2},
      {11, 1, 17, 3}, {14, 1, 21, 2}}},
    {0xbdc57221, 0xbdc57221, sprite_file("F005"), 9, {{16, 1, 13, 1}}},
    // F405.spr 7
    {0x195cf57b, 0x195cf57b, sprite_file("F405"), 7, {{8, 0, 8, 1}}},
    {0x195cf57b, 0x00abf155, sprite_file("F425"), 7,
     {{9, 1, 13, 1}, {10, 1, 15, 2}, {12, 1, 18, 1}}},
    // F465.spr 7
    {0xa5063c1c, 0x940b27a6, sprite_file("F415"), 7, {{11, 0, 11, 4}}},
    // G015.spr 9
    {0x62f6e675, 0xf9de0c9c, sprite_file("G025"), 9, {{8, 0, 10, 6}}},
    // G065.spr 9
    {0x90c64d0d, 0xf9de0c9c, sprite_file("G025"), 9, {{8, 0, 10, 6}}},
    // G465.spr 8
    {0x98649c28, 0xfacddeba, sprite_file("G415"), 8, {{12, 0, 12, 2}}},
    // H025.spr 8
    {0xe1e74140, 0xeb0bc38f, sprite_file("H015"), 8, {{3, 0, 3, 3}}},
    {0xe1e74140, 0x1325f8ce, sprite_file("H005"), 8, {{6, 0, 4, 1}}},
    // H026.spr 8
    {0xc8e107e0, 0x5c372c08, sprite_file("H016"), 8, {{4, 0, 3, 3}}},
    // H425.spr 9
    {0x52c08d3b, 0xd4c0a10e, sprite_file("H405"), 9, {{3, 0, 2, 1}}},
    {0x52c08d3b, 0x9a20593e, sprite_file("H415"), 9, {{4, 0, 4, 2}}},
    // I015.spr and I065.spr 8
    {0x07ab3cd9, 0xef57e14d, sprite_file("I025"), 8,
     {{0, 0, 0, 6}, {6, 0, 7, 2}}},
    // I405.spr 5
    {0xaeea814b, 0x8f394cb6, sprite_file("I425"), 5,
     {{1, 1, 2, 2}, {3, 1, 5, 2}, {5, 1, 8, 3}, {8, 1, 12, 2}}},
    // J015.spr and J065.spr 8
    {0x91ff3d20, 0xc349ec69, sprite_file("J025"), 8, {{14, 0, 17, 2}}},
    // J015.spr and J065.spr 9
    {0x2b196444, 0xa668ec27, sprite_file("J025"), 9,
     {{0, 0, 0, 6}, {6, 0, 7, 6}, {12, 0, 14, 6}}},
    // J405.spr 6
    {0x2fb5cfa9, 0x5018139a, sprite_file("J425"), 6,
     {{1, 1, 2, 1}, {3, 1, 5, 2}, {5, 1, 8, 2}}},
    {0x2fb5cfa9, 0x2fb5cfa9, sprite_file("J405"), 6, {{2, 0, 2, 1}}},
    // J405.spr 8
    {0x986119f8, 0xe59f194e, sprite_file("J425"), 8, {{12, 0, 17, 1}}},
    // J405.spr 9
    {0x42b5879f, 0x95aefc45, sprite_file("J425"), 9,
     {{0, 1, 1, 2}, {4, 1, 6, 1}, {8, 1, 12, 2}, {10, 1, 15, 2}, {12, 1, 18, 2},
      {14, 1, 21, 1}}},
    {0x42b5879f, 0x7bba8614, sprite_file("C405"), 4,
     {{2, 5, 0, 1}, {5, 5, 0, 1}}},
    {0x42b5879f, 0x42b5879f, sprite_file("J405"), 9,
     {{3, 0, 3, 1}, {6, 0, 5, 1}, {7, 0, 7, 1}}},
    // J465.spr 8
    {0x6a57ff23, 0x8cab639d, sprite_file("J415"), 8, {{14, 0, 14, 2}}},
    // K465.spr 9
    {0xde6f2833, 0xbae1839c, sprite_file("K415"), 9, {{0, 0, 0, 8}}},
    // L005.spr 8
    {0xed6424e3, 0xb9facf22, sprite_file("L015"), 8,
     {{0, 0, 0, 2}, {2, 0, 3, 1}, {4, 0, 5, 3}, {7, 0, 9, 1}, {8, 0, 9, 1},
      {9, 0, 11, 2}, {11, 0, 14, 2}}},
    {0xed6424e3, 0xed6424e3, sprite_file("L005"), 8, {{3, 0, 3, 1}}},
    {0xed6424e3, 0xa114ce64, sprite_file("L025"), 8, {{13, 2, 22, 1}}},
    // L025.spr 8
    {0xa114ce64, 0xb9facf22, sprite_file("L015"), 8,
     {{0, 0, 0, 4}, {5, 0, 4, 6}, {11, 0, 9, 7}}},
    {0xa114ce64, 0xa114ce64, sprite_file("L025"), 8,
     {{4, 8, 15, 1}, {18, 2, 22, 1}}},
    // L415.spr and L465.spr 8
    {0x8cc8d0b3, 0x412d4dac, sprite_file("L425"), 8,
     {{0, 0, 0, 1}, {5, 0, 6, 1}, {7, 0, 8, 1}, {9, 0, 10, 1}, {10, 0, 12, 6}}},
    {0x8cc8d0b3, 0x8cc8d0b3, sprite_file("L415"), 8,
     {{1, 0, 5, 1}, {2, 0, 0, 1}, {3, 6, 13, 1}, {4, 3, 2, 1}, {6, 0, 9, 1}}},
    {0x8cc8d0b3, 0x987018e6, sprite_file("C415"), 0, {{8, 11, 0, 1}}},
    // L415.spr 9
    {0x203d3098, 0xff0f4a98, sprite_file("L465"), 9, {{14, 0, 14, 2}}},
};

constexpr display::SpriteFileId kHorseHead = sprite_file("A022");
constexpr display::SpriteFileId kAgedHead = sprite_file("A466");
constexpr PatchedPicture kPatchedPictures[] = {
    // K411.spr 5, 6 and 7
    {120, 0x7c6d1065, 0xa92f74ac, sprite_file("I411"), 1, 2, -3,
     {{6, 6, 1}, {12, 6, 1}, {5, 8, 1}, {11, 11, 1}, {11, 12, 1}, {10, 13, 1},
      {10, 14, 1}, {9, 16, 1}, {9, 17, 1}}, 0, true},
    {120, 0x7c6d1065, 0xa92f74ac, sprite_file("I411"), 1, 2, -3,
     {{8, 18, 2}, {8, 19, 1}, {8, 20, 1}}, 0, true},
    {120, 0x55eef1a7, 0x175afd4c, sprite_file("I411"), 2, 0, -1,
     {{12, 6, 2}, {17, 6, 1}, {11, 7, 1}, {10, 8, 1}, {18, 8, 1}, {9, 9, 1},
      {18, 9, 1}, {7, 10, 1}, {6, 11, 1}}, 0, true},
    {120, 0x55eef1a7, 0x175afd4c, sprite_file("I411"), 2, 0, -1,
     {{14, 12, 2}, {12, 13, 2}, {10, 14, 2}, {8, 15, 2}}, 0, true},
    {120, 0x1b833e7f, 0x2c7d9323, sprite_file("I411"), 3, 1, 0,
     {{11, 5, 1}, {12, 6, 1}, {13, 7, 1}, {7, 8, 1}, {14, 8, 1}, {7, 9, 1},
      {15, 9, 1}, {7, 10, 1}, {16, 10, 1}}, 0, true},
    {120, 0x1b833e7f, 0x2c7d9323, sprite_file("I411"), 3, 1, 0,
     {{8, 11, 1}, {16, 11, 1}, {9, 12, 1}, {17, 12, 1}}, 0, true},
    // A003.spr 0 to 7, 16 and 20
    {123, 0x4d3bf69f, 0xb4172d84, kHorseHead, 0, 4, 2},
    {123, 0xf22ceec8, 0x68fa0cca, kHorseHead, 1, 4, 1},
    {123, 0xe3eaeee4, 0x69015f3b, kHorseHead, 2, 3, 3},
    {123, 0x41333bcd, 0x1c160534, kHorseHead, 3, 2, 3},
    {123, 0xe26610a0, 0x6887e228, kHorseHead, 4, 3, 1},
    {123, 0x19520d11, 0x726a4802, kHorseHead, 5, 3, 1},
    {123, 0x19440f3d, 0x99f2b05e, kHorseHead, 6, 1, 1},
    {123, 0x22330921, 0xdb3dab36, kHorseHead, 7, -4, 1},
    {123, 0x2d232063, 0x8a7423b6, kHorseHead, 16, 4, 2},
    {123, 0xf43c7dc3, 0xa403057a, kHorseHead, 20, -4, 2},
    // F424.spr 9
    {124, 0x344df8fe, 0xe27bf7f9, sprite_file("F024"), 9, -1, -1,
     {{13, 8, 1}, {13, 9, 1}, {13, 15, 1}, {13, 16, 1}, {13, 17, 1},
      {12, 19, 1}, {12, 20, 1}, {12, 21, 1}, {12, 22, 1}}},
    // J415.spr 9 and J465.spr 9
    {125, 0xb31de09c, 0x95aefc45, sprite_file("J425"), 9, 0, 0, {{3, 1, 2}}},
    {125, 0xb31de09c, 0x95aefc45, sprite_file("J425"), 9, 1, 0,
     {{3, 2, 2}, {3, 3, 2}}},
    // A006.spr 16, 20 and 24
    {126, 0xbc40a51e, 0x9b4bed8a, sprite_file("A026"), 16, 12, 2, {{28, 6, 2}}},
    {126, 0xbc40a51e, 0xbc40a51e, sprite_file("A006"), 16, 0, 1, {{25, 5, 3}}},
    {126, 0xf3090be8, 0x99162ef2, sprite_file("A026"), 20, 6, 2, {{12, 6, 2}}},
    {126, 0xf3090be8, 0xf3090be8, sprite_file("A006"), 20, 0, 1, {{14, 5, 3}}},
    {126, 0xe8969c86, 0xe8969c86, sprite_file("A006"), 24, -1, 0,
     {{16, 17, 1}}},
    // A016.spr 16, 20 and 25
    {126, 0xba9ed584, 0xff5658db, sprite_file("A066"), 3, 0, 0, {{31, 6, 2}}},
    {126, 0xba9ed584, 0x9b4bed8a, sprite_file("A026"), 16, 6, 3,
     {{36, 14, 2}, {35, 15, 3}, {34, 16, 3}}},
    {126, 0x56c357ec, 0x6191d273, sprite_file("A066"), 7, 2, 0, {{18, 6, 2}}},
    {126, 0x56c357ec, 0x99162ef2, sprite_file("A026"), 20, 3, 3,
     {{13, 14, 2}, {13, 15, 3}, {14, 16, 3}}},
    {126, 0x51a70306, 0x2fa03948, sprite_file("A066"), 25, 0, 0,
     {{29, 21, 1}, {29, 22, 1}, {29, 23, 1}, {29, 24, 1}, {9, 26, 6},
      {24, 26, 6}}},
    // A026.spr 16 and 20
    {126, 0x9b4bed8a, 0x9b4bed8a, sprite_file("A026"), 16, 0, 1, {{36, 7, 3}}},
    {126, 0x99162ef2, 0x99162ef2, sprite_file("A026"), 20, 0, 1, {{21, 7, 3}}},
    // A066.spr 16 and 20
    {126, 0xfc764f52, 0xff5658db, sprite_file("A066"), 3, 0, 0, {{31, 6, 2}}},
    {126, 0xfc764f52, 0x9b4bed8a, sprite_file("A026"), 16, 6, 3,
     {{36, 14, 2}, {35, 15, 3}, {34, 16, 3}}},
    {126, 0xa11331b2, 0x6191d273, sprite_file("A066"), 7, 0, 0, {{20, 6, 2}}},
    {126, 0xa11331b2, 0x99162ef2, sprite_file("A026"), 20, 1, 3,
     {{15, 14, 2}, {15, 15, 3}, {16, 16, 3}}},
    // A406.spr 16 and 20
    {126, 0x1d567960, 0xc61db71b, sprite_file("A426"), 16, 11, 3, {{24, 5, 2}}},
    {126, 0x55d94dc0, 0x58617327, sprite_file("A426"), 20, 7, 3, {{15, 5, 2}}},
    // A426.spr 16 and 20
    {126, 0xc61db71b, 0xc61db71b, sprite_file("A426"), 16, 0, 1, {{35, 7, 3}}},
    {126, 0x58617327, 0x58617327, sprite_file("A426"), 20, 0, 1, {{21, 7, 3}}},
    // A466.spr 14, 15, 16, 18, 19 and 20
    {126, 0xba1d0f9c, 0xb4cf7326, sprite_file("A416"), 14, 0, 0,
     {{22, 24, 11}, {23, 25, 9}}},
    {126, 0xa8eeeba2, 0xee03e31d, sprite_file("A416"), 15, 0, 0,
     {{36, 16, 2}, {26, 17, 1}, {35, 17, 2}, {26, 18, 12}}},
    {126, 0xc1d9b27c, 0xc3548ae0, sprite_file("A416"), 16, 0, 0,
     {{25, 5, 1}, {37, 11, 1}, {36, 12, 2}, {36, 13, 2}, {35, 14, 1},
      {34, 15, 2}, {33, 16, 3}}},
    {126, 0x75dc76f6, 0xc2f1f020, sprite_file("A416"), 18, 0, 0,
     {{9, 24, 11}, {10, 25, 9}}},
    {126, 0x2d7b1828, 0xdef55a25, sprite_file("A416"), 19, 0, 0,
     {{12, 16, 2}, {13, 17, 2}, {23, 17, 1}, {12, 18, 12}}},
    {126, 0xd0d06786, 0xae506b2a, sprite_file("A416"), 20, 0, 0,
     {{24, 5, 1}, {12, 11, 1}, {12, 12, 2}, {12, 13, 2}, {14, 14, 1},
      {14, 15, 2}, {14, 16, 3}}},
    // A002.spr 16 and 20
    {126, 0x49116e5b, 0x49116e5b, sprite_file("A002"), 16, -1, 0,
     {{29, 18, 1}}},
    {126, 0x01f7c6c9, 0x01f7c6c9, sprite_file("A002"), 20, 1, 0, {{12, 17, 1}}},
    // A022.spr 16 and 20
    {126, 0x8a7423b6, 0x8a7423b6, kHorseHead, 16, -1, 0, {{42, 28, 1}}},
    {126, 0xa403057a, 0xa403057a, kHorseHead, 20, 1, 0, {{20, 28, 1}}},
    // A062.spr 16 and 20
    {126, 0x452562cc, 0x452562cc, sprite_file("A062"), 16, -1, 0,
     {{38, 24, 1}}},
    {126, 0x99174f54, 0x99174f54, sprite_file("A062"), 20, 1, 0, {{16, 24, 1}}},
    // A402.spr 16 and 20
    {126, 0x5932480a, 0x5932480a, sprite_file("A402"), 16, -1, 0,
     {{29, 19, 1}}},
    {126, 0x2da39afe, 0x2da39afe, sprite_file("A402"), 20, 1, 0, {{11, 19, 1}}},
    // A003.spr 16 and 20
    {126, 0x2d232063, 0x2d232063, sprite_file("A003"), 16, -1, 0,
     {{38, 26, 1}}},
    {126, 0xf43c7dc3, 0xf43c7dc3, sprite_file("A003"), 20, 1, 0, {{24, 26, 1}}},
    // A007.spr 16, 20 and 25
    {126, 0x6297f33f, 0x6297f33f, sprite_file("A007"), 16, -1, 0,
     {{37, 24, 1}}},
    {126, 0xeaab0a5d, 0xeaab0a5d, sprite_file("A007"), 20, 1, 0, {{22, 24, 1}}},
    {126, 0x8505b82f, 0x8505b82f, sprite_file("A007"), 25, 0, -1,
     {{47, 24, 1}}},
    // A065.spr 24
    {126, 0x51fa99af, 0x0c189acc, sprite_file("A015"), 24, 0, 0, {{25, 25, 1}}},
    // A466.spr 25
    {127, 0x8d9a6b23, 0x364f6943, kAgedHead, 12, 0, 0,
     {{0, 1, 2}, {33, 1, 2}, {0, 2, 3}, {33, 2, 2}, {0, 3, 2}, {3, 3, 1},
      {34, 3, 1}, {0, 4, 2}, {31, 4, 2}}, kAgedHead},
    {127, 0x8d9a6b23, 0x364f6943, kAgedHead, 12, 0, 0,
     {{34, 4, 1}, {0, 5, 3}, {30, 5, 5}, {0, 6, 4}, {29, 6, 6}, {0, 7, 1},
      {2, 7, 5}, {29, 7, 4}, {34, 7, 1}}, kAgedHead},
    {127, 0x8d9a6b23, 0x364f6943, kAgedHead, 12, 0, 0,
     {{0, 8, 1}, {2, 8, 7}, {27, 8, 5}, {34, 8, 1}, {0, 9, 1}, {3, 9, 1},
      {5, 9, 5}, {26, 9, 4}, {0, 10, 1}}, kAgedHead},
    {127, 0x8d9a6b23, 0x364f6943, kAgedHead, 12, 0, 0,
     {{4, 10, 8}, {25, 10, 5}, {5, 11, 9}, {25, 11, 5}, {7, 12, 20},
      {8, 13, 20}, {9, 14, 1}, {13, 14, 9}, {25, 14, 3}}, kAgedHead},
    {127, 0x8d9a6b23, 0x364f6943, kAgedHead, 12, 0, 0,
     {{9, 15, 1}, {17, 15, 2}, {27, 15, 1}, {29, 16, 1},
      {8, 19, 1}}, kAgedHead},
    // A406.spr 10
    {128, 0xa354f353, 0x67d0fe7b, sprite_file("A426"), 10, 6, 5, {{15, 12, 1}}},
    // A416.spr 10
    {128, 0xab9f8b31, 0xab9f8b31, sprite_file("A416"), 10, -1, 0,
     {{18, 14, 1}}},
    {128, 0xab9f8b31, 0xab9f8b31, sprite_file("A416"), 10, 1, 0, {{22, 17, 1}}},
    // A426.spr 1, 3, 5, 7 and 10.  A416.spr 1 and 5 are transparent there.
    {128, 0xf8eb7430, 0x545cc64c, sprite_file("A416"), 1, -5, -3,
     {{36, 19, 1}}},
    {128, 0xa01c6cba, 0xa01c6cba, sprite_file("A426"), 3, 0, 1, {{35, 7, 1}}},
    {128, 0xdd386268, 0xcbcb8339, sprite_file("A416"), 5, -3, -3,
     {{12, 19, 1}}},
    {128, 0x5a6b738e, 0x5a6b738e, sprite_file("A426"), 7, 0, 1, {{23, 7, 1}}},
    {128, 0x67d0fe7b, 0x67d0fe7b, sprite_file("A426"), 10, -1, 0,
     {{22, 17, 1}}},
    {128, 0x67d0fe7b, 0x67d0fe7b, sprite_file("A426"), 10, 1, 0, {{27, 21, 1}}},
    // A466.spr 10
    {128, 0x3d0e7ec3, 0x3d0e7ec3, kAgedHead, 10, 1, 0, {{22, 17, 1}}},
};

// The two greens that the pictures of row 123 lack.
constexpr std::uint8_t kLostGreens[] = {81, 86};

// What a list says of a picture.
template <typename Entry, std::size_t kCount>
std::vector<const Entry*> find_picture(const Entry (&list)[kCount],
                                       const std::uint8_t* pixels, int width,
                                       int height) {
    std::vector<const Entry*> found;
    if (pixels == nullptr || width <= 0 || height <= 0) {
        return found;
    }
    const std::uint32_t hash = picture_hash(pixels, width, height);
    for (const Entry& entry : list) {
        if (entry.picture == hash) {
            found.push_back(&entry);
        }
    }
    return found;
}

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

HeadPictureShift head_picture_shift(const LimbPart& head,
                                    std::uint8_t picture) {
    if (picture < kAttachmentViewCount) {
        return {};
    }
    std::uint32_t hash = sizes_hash(head, kHeadPictureCount);
    if (hash == kA005 && head.attachment_table.anchor_a_x[9] != 18) {
        hash = kA405;
    }
    for (const ShiftedPicture& shifted : kShiftedPictures) {
        if (shifted.head == hash && shifted.picture == picture) {
            return {shifted.x, shifted.y};
        }
    }
    return {};
}

void clear_stray_marks(std::uint8_t* pixels, int width, int height) {
    if (pixels == nullptr || width <= 0 || height <= 0) {
        return;
    }
    const std::size_t row = static_cast<std::size_t>(width);
    const std::uint32_t hash = picture_hash(pixels, width, height);
    for (const StrayMark& mark : kStrayMarks) {
        if (mark.picture != hash) {
            continue;
        }
        for (std::size_t y = mark.y; y < mark.y + mark.height; ++y) {
            std::fill_n(pixels + y * row + mark.x, mark.width,
                        std::uint8_t{0});
        }
    }
    if (std::find(std::begin(kSheetPictures), std::end(kSheetPictures),
                  hash) != std::end(kSheetPictures)) {
        std::replace_if(
            pixels, pixels + row * static_cast<std::size_t>(height),
            [](std::uint8_t pixel) {
                return pixel == kSheetWhite || pixel == kSheetMagenta;
            },
            std::uint8_t{0});
    }
}

const CutPicture* find_cut_picture(const std::uint8_t* pixels, int width,
                                   int height) {
    const std::vector<const CutPicture*> found =
        find_picture(kCutPictures, pixels, width, height);
    return found.empty() ? nullptr : found.front();
}

display::ImageEdge missing_edge(const CutPicture& cut, int width, int height,
                                const std::uint8_t* whole, int whole_width,
                                int whole_height) {
    using Side = display::ImageEdge::Side;
    if (whole == nullptr || width <= 0 || height <= 0 || whole_width <= 0 ||
        whole_height <= 0 ||
        picture_hash(whole, whole_width, whole_height) != cut.whole) {
        return {};
    }
    display::ImageEdge edge;
    for (int row = 0; row < whole_height; ++row) {
        for (int column = 0; column < whole_width; ++column) {
            const std::uint8_t pixel =
                whole[row * whole_width +
                      (cut.mirrored ? whole_width - 1 - column : column)];
            const int x = column - cut.x;
            const int y = row - cut.y;
            const bool in_width = x >= 0 && x < width;
            const bool in_height = y >= 0 && y < height;
            if (pixel == 0 || (in_width && in_height)) {
                continue;
            }
            // Whatever it draws beyond the cut picture has to lie in the one
            // column or row beside it.
            Side side = Side::bottom;
            if (in_height && x == -1) {
                side = Side::left;
            } else if (in_height && x == width) {
                side = Side::right;
            } else if (!in_width || y != height) {
                return {};
            }
            if (edge.pixels.empty()) {
                edge.side = side;
                edge.pixels.resize(static_cast<std::size_t>(
                    side == Side::bottom ? width : height));
            } else if (edge.side != side) {
                return {};
            }
            edge.pixels[static_cast<std::size_t>(side == Side::bottom ? x
                                                                      : y)] =
                pixel;
        }
    }
    return edge;
}

std::vector<const EdgePiece*> find_edge_pieces(const std::uint8_t* pixels,
                                               int width, int height) {
    return find_picture(kEdgePieces, pixels, width, height);
}

bool add_edge_piece(display::ImageEdge& edge, const EdgePiece& piece,
                    int height, const std::uint8_t* source, int source_width,
                    int source_height) {
    if (source == nullptr || height <= 0 || source_width <= 0 ||
        source_height <= 0 ||
        picture_hash(source, source_width, source_height) != piece.source) {
        return false;
    }
    edge.side = display::ImageEdge::Side::left;
    edge.pixels.resize(static_cast<std::size_t>(height));
    for (const EdgeRun& run : piece.runs) {
        if (run.row + run.count > height || run.x >= source_width ||
            run.y + run.count > source_height) {
            return false;
        }
        for (int at = 0; at < run.count; ++at) {
            edge.pixels[static_cast<std::size_t>(run.row + at)] =
                source[(run.y + at) * source_width + run.x];
        }
    }
    return true;
}

std::vector<const PatchedPicture*> find_patched_pictures(
    const std::vector<int>& rows, display::SpriteFileId file,
    const std::uint8_t* pixels, int width, int height) {
    std::vector<const PatchedPicture*> found;
    for (const PatchedPicture* const patched :
         find_picture(kPatchedPictures, pixels, width, height)) {
        if (std::find(rows.begin(), rows.end(), patched->row) != rows.end() &&
            (patched->only_in == 0 || patched->only_in == file)) {
            found.push_back(patched);
        }
    }
    return found;
}

std::vector<PatchPixel> picture_patch(const PatchedPicture& patched,
                                      const std::uint8_t* pixels, int width,
                                      int height, const std::uint8_t* source,
                                      int source_width, int source_height) {
    if (pixels == nullptr || source == nullptr || source_width <= 0 ||
        source_height <= 0 ||
        picture_hash(source, source_width, source_height) != patched.source) {
        return {};
    }
    std::vector<PatchPixel> patch;
    for (const PixelRun& run : patched.pixels) {
        for (int x = run.x; x < run.x + run.count; ++x) {
            const int turned_x = x + patched.x;
            const int from_x =
                patched.mirrored ? source_width - 1 - turned_x : turned_x;
            const int from_y = run.y + patched.y;
            if (x >= width || run.y >= height || from_x < 0 ||
                from_x >= source_width || from_y < 0 ||
                from_y >= source_height) {
                return {};
            }
            patch.push_back({static_cast<std::size_t>(run.y * width + x),
                             source[from_y * source_width + from_x]});
        }
    }
    if (patched.row != 123) {
        return patch;
    }
    for (int row = 0; row < source_height; ++row) {
        for (int column = 0; column < source_width; ++column) {
            const std::uint8_t pixel = source[row * source_width + column];
            if (std::find(std::begin(kLostGreens), std::end(kLostGreens),
                          pixel) == std::end(kLostGreens)) {
                continue;
            }
            const int x = column - patched.x;
            const int y = row - patched.y;
            if (x < 0 || x >= width || y < 0 || y >= height ||
                pixels[y * width + x] != 0) {
                return {};
            }
            patch.push_back({static_cast<std::size_t>(y * width + x), pixel});
        }
    }
    return patch;
}

} // namespace creatures1::creatures
