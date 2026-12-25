// The detailed toolbar pictures (ui/toolbar_pictures): which of the game's
// toolbar pictures have one, and that each is whole.
//
// The pictures are read from the repository, which C1_SOURCE_ROOT names (the
// current directory without it).
#include "ui/toolbar_pictures.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <vector>

namespace ui = creatures1::ui;

namespace {

void check(bool ok, const std::string& what) {
    if (!ok) {
        std::printf("FAILED: %s\n", what.c_str());
        std::exit(1);
    }
}

std::uint32_t little_endian(const std::vector<std::uint8_t>& bytes,
                            std::size_t at, int count) {
    std::uint32_t value = 0;
    for (int i = 0; i < count; ++i) {
        value |= std::uint32_t{bytes.at(at + static_cast<std::size_t>(i))}
                 << (8 * i);
    }
    return value;
}

// An uncompressed bitmap file of 16 colours.
ui::ToolbarPicture read_bitmap(const std::string& name) {
    const char* const root = std::getenv("C1_SOURCE_ROOT");
    const std::filesystem::path path =
        std::filesystem::path(root != nullptr ? root : ".") / "src" / name;
    std::ifstream in(path, std::ios::binary);
    const std::vector<std::uint8_t> bytes(
        (std::istreambuf_iterator<char>(in)), {});
    check(bytes.size() > 54 && little_endian(bytes, 28, 2) == 4 &&
              little_endian(bytes, 30, 4) == 0,
          path.string() + " is a bitmap of 16 colours");
    const std::size_t pixels = little_endian(bytes, 10, 4);
    const std::size_t colours = 14 + little_endian(bytes, 14, 4);
    ui::ToolbarPicture picture;
    picture.width = static_cast<int>(little_endian(bytes, 18, 4));
    picture.height = static_cast<int>(little_endian(bytes, 22, 4));
    const std::size_t stride =
        (static_cast<std::size_t>(picture.width) * 4 + 31) / 32 * 4;
    for (int y = picture.height - 1; y >= 0; --y) {
        for (int x = 0; x < picture.width; ++x) {
            const std::uint8_t pair =
                bytes.at(pixels + static_cast<std::size_t>(y) * stride +
                         static_cast<std::size_t>(x / 2));
            const std::size_t index = x % 2 == 0 ? pair >> 4 : pair & 15;
            picture.pixels.push_back(
                little_endian(bytes, colours + 4 * index, 3));
        }
    }
    return picture;
}

// Picture `index` of the game's own bitmap.
ui::ToolbarPicture shared_picture(const ui::ToolbarPicture& strip, int index) {
    ui::ToolbarPicture picture;
    picture.width = 16;
    picture.height = strip.height;
    for (int y = 0; y < strip.height; ++y) {
        const auto row =
            strip.pixels.begin() + y * strip.width + index * picture.width;
        picture.pixels.insert(picture.pixels.end(), row, row + picture.width);
    }
    return picture;
}

bool has_none(const ui::ToolbarPicture& picture) {
    const auto detailed = ui::detailed_toolbar_picture(picture);
    return detailed.width == 0 && detailed.height == 0 &&
           detailed.pixels.empty();
}

void detailed_picture(const ui::ToolbarPicture& picture,
                      const std::string& name) {
    const auto detailed = ui::detailed_toolbar_picture(picture);
    check(detailed.width == ui::kDetailedPictureSize &&
              detailed.height == ui::kDetailedPictureSize &&
              detailed.pixels.size() == 32 * 32,
          name + " has a detailed picture of 32 x 32 pixels");
    int drawn = 0;
    int covered_alike = 0;
    int as_enlarged = 0;
    for (int y = 0; y < 32; ++y) {
        for (int x = 0; x < 32; ++x) {
            const std::uint32_t pixel =
                detailed.pixels[static_cast<std::size_t>(y * 32 + x)];
            check(pixel == ui::kFacePixel || pixel <= 0xffffff,
                  name + " is made of colours and the button's face");
            // The enlarged picture's pixel here; it has rows 1 to 30, and
            // its silver shows the button's face.
            const bool shown = y >= 1 && y <= 30;
            const std::uint32_t original =
                shown ? picture.pixels[static_cast<std::size_t>(
                            (y - 1) / 2 * 16 + x / 2)]
                      : 0xc0c0c0;
            const std::uint32_t enlarged =
                original == 0xc0c0c0 ? ui::kFacePixel : original;
            drawn += pixel != ui::kFacePixel;
            covered_alike +=
                (pixel == ui::kFacePixel) == (enlarged == ui::kFacePixel);
            as_enlarged += pixel == enlarged;
        }
    }
    // It is another drawing of the same thing in the same place.
    check(drawn > 32 * 32 / 8 && covered_alike > 32 * 32 * 2 / 3 &&
              as_enlarged < 32 * 32,
          name + " is redrawn in its place");

    // Any other picture is left as it is.
    for (const std::size_t at : {0u, 100u, 255u}) {
        ui::ToolbarPicture other = picture;
        other.pixels[at] ^= 1;
        check(has_none(other), name + " with one pixel changed has none");
    }
    ui::ToolbarPicture shorter = picture;
    shorter.height = 15;
    shorter.pixels.resize(16 * 15);
    check(has_none(shorter), name + " without its last row has none");
    check(has_none(detailed), name + ": a detailed picture has none itself");
}

} // namespace

int main() {
    const auto strip = read_bitmap("c1/resources/images/bitmap/128.bmp");
    check(strip.width == 32 * 16 && strip.height == 16,
          "the game's bitmap holds 32 pictures");
    // Speak, Help, Track Norn, Creature's view, Which is my Norn, Hatchery,
    // the L-plate of a kit without a picture, Health Kit, Injector Kit, Web,
    // Play and Pause.  The other kits' own programs have a larger one.
    const std::set<int> drawn{0, 1, 3, 4, 5, 6, 7, 9, 13, 19, 20, 21};
    for (int index = 0; index < 32; ++index) {
        const auto picture = shared_picture(strip, index);
        const std::string name = "picture " + std::to_string(index);
        if (drawn.count(index) == 1) {
            detailed_picture(picture, name);
        } else {
            check(has_none(picture), name + " has none");
        }
    }
    for (const char* const name :
         {"kits/biochem/resources/images/bitmap/BiochemKit.bmp",
          "kits/ecology/resources/images/bitmap/Ecology Kit.bmp"}) {
        const auto picture = read_bitmap(name);
        check(picture.width == 16 && picture.height == 16,
              std::string(name) + " is a toolbar picture");
        detailed_picture(picture, name);
    }
    check(has_none({}), "an empty picture has none");
    std::puts("c1_toolbar_pictures_test: ok");
    return 0;
}
