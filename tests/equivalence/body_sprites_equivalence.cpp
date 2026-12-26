// Function-level equivalence: which body sprite files CE 10.3 writes again
// when a world opens, against Skeleton::body_sprites_are_rebuilt_at_load.
//
//   Skeleton::ValidateBodySprites @00408080  body_sprites_are_rebuilt_at_load
//
// The original's creature is a byte block: the gallery (+0x40), the genome's
// file name (+0x50), its sex and life stage (+0x2cc0, +0x2cc1).  The gallery
// has its images (+0x4) and their number (+0x8), an image its width (+0x10)
// and height (+0x14).  CFile's constructor, Read, Close and destructor work
// on one sprite file in memory.  CGenome's
// constructor (00418400), Skeleton::LoadGenome (0043c800) and operator
// delete (0044a750) are stand-ins; LoadGenome's records that the file is
// made again.
//
// Each case is a saved gallery of 0 to 20 frames and a sprite file: the one
// the gallery came from, one with the size of one frame or the number of
// frames changed and the frames after it moved, or one of its own.  Both
// sides must decide the same.
//
// The original reads the first frame's width and height as words into two
// dwords it never clears, and compares the dwords.  In the game the two hold
// palette colours that InitializeGamePalette (00430b10) left on the stack
// just before: 0x00808080 and 0x00a4a0a0, the colours after the 255th, in a
// run of CE 10.3.  The test fills the stack below the call with these two, and
// both sides must agree in every case.  It then runs the original again on a
// cleared stack, to count the files that do not belong to the gallery and
// would stay if the comparison worked.
//
// A missing file (row 16) is not generated: the original leaves by a C++
// exception.

#include "native_image.hpp"

#include "creatures/skeleton.hpp"
#include "display/gallery.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace creatures1;
using Records = std::vector<display::GalleryImageMetadata>;

constexpr std::uint32_t kNativeValidate = 0x00408080, kNativeGenomeConstructor = 0x00418400,
                        kNativeLoadGenome = 0x0043c800, kNativeOperatorDelete = 0x0044a750,
                        kNativeDocument = 0x00468d80;
constexpr std::size_t kGallery = 0x40, kGenomeFilename = 0x50, kCreatureSize = 0x2d00,
                      kDocumentImageDirectory = 0xd60, kDocumentSize = 0xe80;
constexpr std::uint32_t kGenome = 0x31424344;  // "DCB1"

struct Random {
    std::uint64_t state;
    std::uint32_t next() {
        state ^= state << 13;
        state ^= state >> 7;
        state ^= state << 17;
        return static_cast<std::uint32_t>(state >> 16);
    }
    std::uint32_t below(std::uint32_t n) { return next() % n; }
};

// The sprite file on the disk, and what the original did with it.
std::vector<std::uint8_t> g_file;
std::size_t g_position = 0;
std::string g_opened;
int g_made_again = 0;

__attribute__((thiscall)) void* exception_link_constructor(void* self) { return self; }
__attribute__((stdcall)) void try_cleanup() {}
__attribute__((thiscall)) void* file_constructor(void* self, const char* path, unsigned) {
    g_opened = path;
    g_position = 0;
    return self;
}
__attribute__((thiscall)) unsigned file_read(void*, void* out, unsigned count) {
    const std::size_t left = g_file.size() - g_position;
    const std::size_t taken = count < left ? count : left;
    std::memcpy(out, g_file.data() + g_position, taken);
    g_position += taken;
    return static_cast<unsigned>(taken);
}
__attribute__((thiscall)) void file_close(void*) {}
__attribute__((thiscall)) void file_destructor(void*) {}
int copy_string(char* to, std::size_t, const char* from) {
    std::strcpy(to, from);
    return 0;
}
int append_string(char* to, std::size_t, const char* from) {
    std::strcat(to, from);
    return 0;
}
__attribute__((thiscall)) void* genome_constructor(void* self, std::uint32_t, unsigned, unsigned) {
    static_cast<std::uint32_t*>(self)[1] = 0;
    return self;
}
__attribute__((thiscall)) void load_genome(void*, void*, unsigned) { ++g_made_again; }
void operator_delete(void*, unsigned) {}

// Fills the stack that the original's frame will use.
__attribute__((noipa)) void fill_stack(std::uint32_t even, std::uint32_t odd) {
    volatile std::uint32_t values[1024];
    for (std::size_t i = 0; i < 1024; i += 2) {
        values[i] = even;
        values[i + 1] = odd;
    }
}

__attribute__((noipa)) bool native_writes_again(
    __attribute__((thiscall)) void (*validate)(void*), std::vector<std::uint8_t>& creature,
    std::uint32_t even, std::uint32_t odd) {
    g_made_again = 0;
    fill_stack(even, odd);
    validate(creature.data());
    return g_made_again != 0;
}

class FileHost final : public creatures::BodySpriteFileHost {
public:
    std::string body_sprite_path(std::string_view directory, std::uint32_t) const override {
        return std::string(directory) + "DCB1.spr";
    }
    bool sprite_file_opens(std::string_view) override { return true; }
};

void lay_out(Records& records) {
    std::uint32_t offset = static_cast<std::uint32_t>(2 + 8 * records.size());
    for (auto& record : records) {
        record.pixel_data_offset = offset;
        offset += static_cast<std::uint32_t>(record.width) * record.height;
    }
}

display::GalleryImageMetadata random_frame(Random& random) {
    return {0, static_cast<std::uint16_t>(4 * (1 + random.below(4))),
            static_cast<std::uint16_t>(10 + random.below(4))};
}

Records random_records(Random& random, std::size_t count) {
    Records records;
    for (std::size_t i = 0; i < count; ++i) {
        records.push_back(random_frame(random));
    }
    lay_out(records);
    return records;
}

void write_file(const Records& records) {
    g_file.clear();
    const auto word = [](std::uint32_t value) {
        g_file.push_back(static_cast<std::uint8_t>(value));
        g_file.push_back(static_cast<std::uint8_t>(value >> 8));
    };
    word(static_cast<std::uint32_t>(records.size()));
    for (const auto& record : records) {
        word(record.pixel_data_offset);
        word(record.pixel_data_offset >> 16);
        word(record.width);
        word(record.height);
    }
    // The original reads ten bytes whatever the count is.
    g_file.resize(g_file.size() + 8, 0);
}

bool same_records(const Records& a, const Records& b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i].pixel_data_offset != b[i].pixel_data_offset || a[i].width != b[i].width ||
            a[i].height != b[i].height) {
            return false;
        }
    }
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <Creatures.exe> [-cases N] [-seed S]\n", argv[0]);
        return 2;
    }
    long cases = 200000;
    std::uint64_t seed = 0x5b0d1e5u;
    for (int i = 2; i + 1 < argc; i += 2) {
        const std::string arg = argv[i];
        if (arg == "-cases") {
            cases = std::atol(argv[i + 1]);
        } else if (arg == "-seed") {
            seed = std::strtoull(argv[i + 1], nullptr, 0);
        }
    }
    equivalence::NativeImage image;
    std::string error;
    if (!image.load(argv[1], error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 2;
    }
    const struct {
        const char* name;
        void* function;
    } imports[] = {
        {"!#321", reinterpret_cast<void*>(exception_link_constructor)},
        {"!#2394", reinterpret_cast<void*>(try_cleanup)},
        {"!#498", reinterpret_cast<void*>(file_constructor)},
        {"!#12294", reinterpret_cast<void*>(file_read)},
        {"!#2880", reinterpret_cast<void*>(file_close)},
        {"!#1140", reinterpret_cast<void*>(file_destructor)},
        {"!strcpy_s", reinterpret_cast<void*>(copy_string)},
        {"!strcat_s", reinterpret_cast<void*>(append_string)},
    };
    for (const auto& import : imports) {
        if (!image.bind_import(import.name, import.function)) {
            std::fprintf(stderr, "the exe does not import %s\n", import.name);
            return 2;
        }
    }
    image.redirect(kNativeGenomeConstructor, reinterpret_cast<const void*>(genome_constructor));
    image.redirect(kNativeLoadGenome, reinterpret_cast<const void*>(load_genome));
    image.redirect(kNativeOperatorDelete, reinterpret_cast<const void*>(operator_delete));

    std::vector<std::uint8_t> document(kDocumentSize, 0);
    std::strcpy(reinterpret_cast<char*>(document.data() + kDocumentImageDirectory), "Images\\");
    *image.at<void**>(kNativeDocument) = document.data();

    const auto validate = image.at<__attribute__((thiscall)) void (*)(void*)>(kNativeValidate);
    FileHost host;
    Random random{seed};
    long differing = 0, cleared_kept = 0, cleared_wrong = 0;
    for (long index = 0; index < cases; ++index) {
        const Records saved = random_records(random, random.below(21));
        Records file = saved;
        switch (random.below(5)) {
            case 0:
                break;
            case 1:
            case 2:
                if (!file.empty()) {
                    file[random.below(static_cast<std::uint32_t>(file.size()))] =
                        random_frame(random);
                }
                break;
            case 3:
                if (!file.empty() && random.below(2) == 0) {
                    file.pop_back();
                } else {
                    file.push_back(random_frame(random));
                }
                break;
            default:
                file = random_records(random, random.below(21));
                break;
        }
        lay_out(file);
        write_file(file);

        std::vector<std::uint8_t> native_images(0x18 * (saved.size() + 1), 0);
        std::uint32_t native_gallery[4] = {
            0, reinterpret_cast<std::uint32_t>(native_images.data()),
            static_cast<std::uint32_t>(saved.size()), 0};
        display::Gallery gallery;
        gallery.image_count = static_cast<std::uint32_t>(saved.size());
        gallery.images = std::make_unique<display::Image[]>(saved.size());
        for (std::size_t i = 0; i < saved.size(); ++i) {
            gallery.images[i].configure(&gallery, saved[i].width, saved[i].height,
                                        saved[i].pixel_data_offset);
        }
        if (!saved.empty()) {
            const std::int32_t size[2] = {saved[0].width, saved[0].height};
            std::memcpy(native_images.data() + 0x10, size, sizeof size);
        }
        std::vector<std::uint8_t> creature(kCreatureSize, 0);
        const std::uint32_t gallery_address = reinterpret_cast<std::uint32_t>(native_gallery);
        std::memcpy(creature.data() + kGallery, &gallery_address, 4);
        std::memcpy(creature.data() + kGenomeFilename, &kGenome, 4);

        const bool native =
            native_writes_again(validate, creature, 0x00808080, 0x00a4a0a0);
        if (!saved.empty() && g_opened != "Images\\DCB1.SPR") {
            std::printf("case %ld: the original opened %s\n", index, g_opened.c_str());
            return 1;
        }
        creatures::Skeleton skeleton;
        skeleton.genome_source_filename = kGenome;
        skeleton.set_gallery(&gallery);
        const bool lc = skeleton.body_sprites_are_rebuilt_at_load("Images\\", host);
        skeleton.set_gallery(nullptr);

        if (native != lc) {
            ++differing;
            std::printf("case %ld: %u saved frames, native %s, lc %s\n", index,
                        static_cast<unsigned>(saved.size()), native ? "again" : "kept",
                        lc ? "again" : "kept");
        }
        if (!saved.empty() && !native_writes_again(validate, creature, 0, 0)) {
            ++cleared_kept;
            if (!same_records(saved, file)) ++cleared_wrong;
        }
    }
    std::printf("on a cleared stack the original keeps %ld files, %ld of them not the gallery's\n",
                cleared_kept, cleared_wrong);
    const bool ok = differing == 0;
    std::printf("%ld cases: %ld differ -> %s\n", cases, differing, ok ? "OK" : "FAILED");
    return ok ? 0 : 1;
}
