// Which body sprite files are written again when a world opens
// (Skeleton::ValidateBodySprites @00408080, docs/our-bugs.md L88).
//
// A creature's sprite file is written again at every life stage, the world
// only when it is saved, so after an older save is opened the file can be of
// another life stage than the gallery in the save.  Every file is made again
// from the genome at that point, as in the original.
#include "common/compat.hpp"
#include "creatures/skeleton.hpp"
#include "display/gallery.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>

using namespace creatures1;

namespace {

constexpr std::uint32_t kGenome = 0x41424344;

class File final : public creatures::BodySpriteFileHost {
public:
    bool exists = true;
    int opened = 0;

    std::string body_sprite_path(std::string_view directory,
                                 std::uint32_t genome) const override {
        assert(genome == kGenome);
        return std::string(directory) + "body.spr";
    }
    bool sprite_file_opens(std::string_view path) override {
        assert(path == "Images\\body.spr");
        ++opened;
        return exists;
    }
};

} // namespace

int main() {
    File file;
    creatures::Skeleton skeleton;
    skeleton.genome_source_filename = kGenome;

    // A creature with no gallery, or an empty one, is left alone.
    assert(!skeleton.body_sprites_are_rebuilt_at_load("Images\\", file));
    display::Gallery gallery;
    skeleton.set_gallery(&gallery);
    assert(!skeleton.body_sprites_are_rebuilt_at_load("Images\\", file));
    assert(file.opened == 0);

    // Any file that is there is made again.
    gallery.image_count = 1;
    gallery.images = std::make_unique<display::Image[]>(1);
    gallery.images[0].configure(&gallery, 72, 62, 10);
    assert(skeleton.body_sprites_are_rebuilt_at_load("Images\\", file));

    // A missing file is row 16's.
    file.exists = false;
    assert(skeleton.body_sprites_are_rebuilt_at_load("Images\\", file) ==
           static_cast<bool>(LC_FIX(16)));

    skeleton.set_gallery(nullptr);
    std::cout << "body sprite files at load: PASS\n";
}
