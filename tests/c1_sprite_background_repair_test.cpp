// clear_opaque_black_background and has_opaque_background
// (src/c1/display/sprite_cache.cpp): row 88's repair of a head frame whose
// background is opaque black (index 245) instead of transparent (index 0),
// and the check that finds such a background in a creature's own sprite
// file, where the pigment remap has given it another index.
//
//   c1_sprite_background_repair_test [<game folder>]
//
// Without an argument it needs no game files.  With a game folder it reads
// every head file (Images/a*.spr) and checks that the repair changes only
// A020.spr frames 12 and 25, that after it their transparent share is near
// that of the file's sad frame, and that the check finds a background in
// frames 12 and 25 of A020.spr only, before the repair and not after it.
#include "display/sprite_cache.hpp"

#include <cassert>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

using creatures1::display::clear_opaque_black_background;
using creatures1::display::has_opaque_background;
using creatures1::display::kOpaqueBlackPaletteIndex;

namespace {

constexpr std::uint8_t B = kOpaqueBlackPaletteIndex;

// A 10 x 8 frame: a transparent margin of one pixel, a black box inside it
// and a "head" of colour 50 in the box, with a black pupil (245) and a
// black outline pixel on the head.
std::vector<std::uint8_t> boxed_frame() {
    const int w = 10, h = 8;
    std::vector<std::uint8_t> px(w * h, 0);
    for (int y = 1; y < h - 1; ++y)
        for (int x = 1; x < w - 1; ++x) px[y * w + x] = B;
    for (int y = 3; y < 6; ++y)
        for (int x = 3; x < 7; ++x) px[y * w + x] = 50;
    px[4 * w + 4] = B;  // pupil, inside the head
    return px;
}

void synthetic() {
    const int w = 10, h = 8;
    // The box goes, the head and its pupil stay.
    std::vector<std::uint8_t> px = boxed_frame();
    assert(clear_opaque_black_background(px.data(), w, h));
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const bool head = y >= 3 && y < 6 && x >= 3 && x < 7;
            const std::uint8_t want = !head ? 0 : (y == 4 && x == 4 ? B : 50);
            assert(px[y * w + x] == want);
        }

    // A box with no margin (it reaches the frame edge) goes too.
    std::vector<std::uint8_t> edge(w * h, B);
    edge[3 * w + 3] = 50;
    assert(clear_opaque_black_background(edge.data(), w, h));
    for (int i = 0; i < w * h; ++i) assert(edge[i] == (i == 3 * w + 3 ? 50 : 0));

    // A clean frame with a few black outline pixels beside the transparent
    // margin is not changed: those pixels are under a quarter of the frame.
    std::vector<std::uint8_t> clean(w * h, 0);
    for (int x = 2; x < 8; ++x) clean[4 * w + x] = 50;
    clean[4 * w + 1] = B;
    clean[4 * w + 8] = B;
    const std::vector<std::uint8_t> before = clean;
    assert(!clear_opaque_black_background(clean.data(), w, h));
    assert(clean == before);

    // The check finds the box in any colour (the remap moves 245), and not
    // in the clean frame or the repaired one.
    std::vector<std::uint8_t> remapped = boxed_frame();
    for (std::uint8_t& p : remapped) if (p == B) p = 243;
    assert(has_opaque_background(remapped.data(), w, h));
    assert(!clear_opaque_black_background(remapped.data(), w, h));
    assert(!has_opaque_background(clean.data(), w, h));
    assert(!has_opaque_background(px.data(), w, h));
    assert(!has_opaque_background(nullptr, w, h));

    // Nothing to do on an empty or absent frame.
    assert(!clear_opaque_black_background(nullptr, w, h));
    std::uint8_t one = B;
    assert(!clear_opaque_black_background(&one, 0, 1));
    std::cout << "synthetic frames: PASS\n";
}

struct Frame {
    int width, height;
    std::vector<std::uint8_t> pixels;
};

std::vector<Frame> read_spr(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    const std::vector<std::uint8_t> b((std::istreambuf_iterator<char>(in)), {});
    std::vector<Frame> frames;
    if (b.size() < 2) return frames;
    const unsigned count = b[0] | (b[1] << 8);
    for (unsigned i = 0; i < count && 2 + 8 * i + 8 <= b.size(); ++i) {
        const std::uint8_t* r = &b[2 + 8 * i];
        const std::size_t off = r[0] | (r[1] << 8) | (r[2] << 16) | (std::size_t(r[3]) << 24);
        const int w = r[4] | (r[5] << 8), h = r[6] | (r[7] << 8);
        if (off + std::size_t(w) * h > b.size()) break;
        frames.push_back({w, h, std::vector<std::uint8_t>(b.begin() + off, b.begin() + off + std::size_t(w) * h)});
    }
    return frames;
}

int transparent_percent(const Frame& f) {
    std::size_t clear = 0;
    for (std::uint8_t p : f.pixels) clear += p == 0;
    return int(clear * 100 / f.pixels.size());
}

void game_folder(const std::filesystem::path& root) {
    int files = 0, changed = 0, found = 0;
    bool a020 = false;
    for (const auto& entry : std::filesystem::directory_iterator(root / "Images")) {
        std::string name = entry.path().filename().string();
        for (char& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
        if (name.size() != 8 || name[0] != 'a' || name.substr(4) != ".spr" ||
            !std::isdigit(static_cast<unsigned char>(name[1])))
            continue;
        ++files;
        std::vector<Frame> frames = read_spr(entry.path());
        for (std::size_t i : {std::size_t{12}, std::size_t{25}}) {
            if (i < frames.size() && has_opaque_background(frames[i].pixels.data(), frames[i].width, frames[i].height)) {
                std::cout << "  background found: " << name << " frame " << i << '\n';
                assert(name == "a020.spr");
                ++found;
            }
        }
        for (std::size_t i = 0; i < frames.size(); ++i) {
            Frame& f = frames[i];
            if (!clear_opaque_black_background(f.pixels.data(), f.width, f.height)) continue;
            ++changed;
            std::cout << "  repaired " << name << " frame " << i << ": now " << transparent_percent(f)
                      << "% transparent\n";
            assert(name == "a020.spr" && (i == 12 || i == 25));
            // Frame 11 (sad) has the same size and about 69% transparent.
            assert(transparent_percent(f) >= transparent_percent(frames[11]) - 5);
            a020 = true;
            assert(!has_opaque_background(f.pixels.data(), f.width, f.height));
        }
    }
    std::cout << "head files: " << files << ", frames repaired: " << changed << '\n';
    if (a020) assert(changed == 2 && found == 2);
    std::cout << "game folder: PASS\n";
}

}  // namespace

int main(int argc, char** argv) {
    synthetic();
    if (argc > 1) game_folder(argv[1]);
    return 0;
}
