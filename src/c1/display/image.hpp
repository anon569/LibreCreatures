#pragma once

#include "palette.hpp"
#include "sprite_cache.hpp"

#include <cstddef>
#include <cstdint>
#include <list>
#include <memory>
#include <vector>

namespace creatures1::world {
struct WorldRect;
}

namespace creatures1::display {

struct Gallery;
class Image;

enum class ImageCacheFlag : std::uint8_t {
    // Bit values are the serialised on-disk flags.  CImage::LoadPixelData
    // sets bit 0 on a successful load (OR byte ptr [ESI+8], 1) and
    // CImage::Serialize clears bit 0 then tests bit 1 to decide whether the
    // image carries its own allocation (AND ...,0xFE / TEST ...,2), so
    // residency is 0x01 and direct ownership is 0x02.
    pixel_data_resident = 0x01,
    owns_pixel_data_directly = 0x02,
    cache_protected = 0x04,
};

struct PixelCacheState {
    std::uint32_t access_stamp = 0;
    std::uint32_t entry_count = 0;
    std::uint32_t bytes_used = 0;
    Image* lru_head = nullptr;
    Image* lru_tail = nullptr;

    // The link fields on Image are a native-layout-compatible view of this
    // order.  They are deliberately not the source of truth: a stale link
    // must never be dereferenced while relinking or evicting an image.
    std::list<Image*> lru_entries;
};

// The MFC CArchive object protocol is supplied by the archive adapter.  The
// image class owns the record order and cache-state semantics around it.
class ImageArchive {
public:
    virtual ~ImageArchive() = default;
    virtual bool is_loading() const = 0;
    virtual Gallery* read_gallery() = 0;
    virtual void write_gallery(Gallery* gallery) = 0;
    virtual std::uint8_t read_byte() = 0;
    virtual std::int32_t read_int32() = 0;
    virtual std::uint32_t read_uint32() = 0;
    virtual void write_byte(std::uint8_t value) = 0;
    virtual void write_int32(std::int32_t value) = 0;
    virtual void write_uint32(std::uint32_t value) = 0;
};

// Not native: one column or row of pixels that lies beside a picture and is
// drawn with it (a creature's picture that was cut off, original-bugs.md row
// 122).
struct ImageEdge {
    enum class Side : std::uint8_t { left, right, bottom };
    Side side = Side::left;
    // From top to bottom or from left to right, one for each row or column of
    // the picture; 0 is clear.  Empty: no edge.
    std::vector<std::uint8_t> pixels;
};

class Image {
public:
    Image() = default;
    ~Image();

    Image(const Image&) = delete;
    Image& operator=(const Image&) = delete;

    void release_pixel_data(PixelCacheState& cache);
    // Not native (neorender): the sprite file now reads differently (a fix to
    // its pictures was switched).  The pixels are read again when next needed,
    // and a renderer's texture cache sees a new picture.  An image the game
    // owns or has drawn into keeps its pixels.
    void forget_file_pixels(PixelCacheState& cache);

    std::uint8_t* get_pixel_data(
        PixelCacheState& cache,
        SpriteFileCache& sprite_files,
        const SpriteFileSearchPaths& paths,
        BinaryResourceFileSystem& files);

    // Applies the creature palette remap to the image's resident indexed
    // pixels.  Lazy loading and cache ownership remain Image responsibilities.
    bool remap_palette_indices(
        const PaletteRemapTable& palette,
        PixelCacheState& cache,
        SpriteFileCache& sprite_files,
        const SpriteFileSearchPaths& paths,
        BinaryResourceFileSystem& files);

    void serialize(ImageArchive& archive);

    void blit_to_dib(
        std::uint8_t* dib_pixels,
        int world_x,
        int world_y,
        const world::WorldRect& clip_rect,
        const world::WorldRect& view_rect,
        bool direct_copy,
        PixelCacheState& cache,
        SpriteFileCache& sprite_files,
        const SpriteFileSearchPaths& paths,
        BinaryResourceFileSystem& files);

    void configure(Gallery* gallery,
                   int width,
                   int height,
                   std::uint32_t sprite_data_offset,
                   std::uint8_t cache_flags = 0);

    // Not native (neorender): the game recoloured these pixels while running
    // (a creature's pigment remap).  The version lets a renderer's texture
    // cache notice; the flag keeps such an image drawn from its own 1x
    // indexed pixels, never from S32 art.  Text goes to the overlay below.
    void mark_pixels_changed() {
        ++pixel_version_;
        runtime_drawn_ = true;
    }
    std::uint32_t pixel_version() const { return pixel_version_; }
    // Not native (neorender): text the game wrote (blackboard words, speech)
    // over a picture that may have S32 art.  The 1x pixels take the text as
    // ever; the overlay holds only the text's own pixels (0 is clear), so a
    // renderer can draw it over the S32 art instead of falling back to 1x.
    // Fills clear it.  Same size as the 1x image; made on first use.
    std::uint8_t* text_overlay();
    const std::uint8_t* text_overlay_if_any() const { return text_overlay_.get(); }
    void mark_text_changed() { ++pixel_version_; }
    // Not native (neorender): different for every configure(), so a texture
    // cache keyed by the image's address can tell a new picture from the
    // old one.  A creature's body gallery is rebuilt under the same file
    // when it ages, and its images can land where the old ones were.
    std::uint64_t content_serial() const { return content_serial_; }
    bool runtime_drawn() const { return runtime_drawn_; }
    // Not native: puts an edge beside the picture, or takes it away.  It is
    // only drawn: the picture's size, which the game and the saved world go
    // by, its pixels and its file stay as they are.
    void set_edge(ImageEdge edge);
    const ImageEdge* edge() const { return edge_.get(); }
    // The picture with its edge: where it begins beside the picture's own left
    // side (its top is the picture's), and its size.
    int drawn_left() const {
        return has_edge_at(ImageEdge::Side::left) ? -1 : 0;
    }
    int drawn_width() const {
        return width_ + (has_edge_at(ImageEdge::Side::left) ||
                                 has_edge_at(ImageEdge::Side::right)
                             ? 1
                             : 0);
    }
    int drawn_height() const {
        return height_ + (has_edge_at(ImageEdge::Side::bottom) ? 1 : 0);
    }
    // Both in one piece of that size; `pixels` are the picture's own.
    void copy_with_edge(const std::uint8_t* pixels,
                        std::vector<std::uint8_t>& out) const;

    std::uint8_t* pixel_data() const { return pixel_data_.get(); }
    int width() const { return width_; }
    int height() const { return height_; }
    bool is_pixel_data_resident() const;
    // A private copy the game may draw into (native "cache protection").
    bool is_cache_protected() const {
        return has_flag(ImageCacheFlag::cache_protected);
    }

private:
    friend struct PixelCacheState;

    static std::uint64_t next_content_serial();
    static std::size_t resident_allocation_size(int width, int height);
    bool has_edge_at(ImageEdge::Side side) const {
        return edge_ != nullptr && edge_->side == side;
    }
    void blit_edge_to_dib(std::uint8_t* dib_pixels, int world_x, int world_y,
                          const world::WorldRect& clip_rect,
                          const world::WorldRect& view_rect) const;
    bool has_flag(ImageCacheFlag flag) const;
    void clear_flag(ImageCacheFlag flag);
    std::uint8_t* load_pixel_data(
        PixelCacheState& cache,
        SpriteFileCache& sprite_files,
        const SpriteFileSearchPaths& paths,
        BinaryResourceFileSystem& files);

    Gallery* gallery_ = nullptr;
    std::uint8_t cache_flags_ = 0;
    std::unique_ptr<std::uint8_t[]> pixel_data_;
    int width_ = 0;
    int height_ = 0;
    std::uint32_t sprite_data_offset_ = 0;
    std::uint32_t lru_stamp_ = 0;
    Image* cache_prev_ = nullptr;
    Image* cache_next_ = nullptr;
    PixelCacheState* resident_cache_ = nullptr;
    std::list<Image*>::iterator lru_position_;
    bool lru_position_valid_ = false;
    std::uint32_t pixel_version_ = 0;
    std::uint64_t content_serial_ = 0;
    bool runtime_drawn_ = false;
    std::unique_ptr<std::uint8_t[]> text_overlay_;
    std::unique_ptr<ImageEdge> edge_;
};

// Where an image-sized rectangle at a world position lands in the renderer's
// DIB, after world wrap and clipping; false when none of it shows.  Image's
// own blit and the text overlay blit share it.
struct DibBlitPlacement {
    int source_x = 0;
    int source_y = 0;
    int destination_x = 0;
    int destination_y = 0;
    int copy_width = 0;
    int row_count = 0;
    int destination_stride = 0;
};
bool place_dib_blit(int width, int height, int world_x, int world_y,
                    const world::WorldRect& clip_rect,
                    const world::WorldRect& view_rect,
                    DibBlitPlacement& out);
// Not native (neorender): draws an entity's text overlay (0 is clear) over
// what is already in the DIB.
void blit_text_overlay_to_dib(const std::uint8_t* overlay, int width,
                              int height, std::uint8_t* dib_pixels,
                              int world_x, int world_y,
                              const world::WorldRect& clip_rect,
                              const world::WorldRect& view_rect);

// A gallery owns the fixed Image array described by the C1 sprite metadata
// file.  The native implementation used an MFC allocation header and a
// CPtrArray registry; those implementation details are represented by the
// owning unique_ptr and the GalleryHost boundary in gallery.hpp.
struct Gallery {
    Gallery() = default;
    ~Gallery() = default;

    Gallery(const Gallery&) = delete;
    Gallery& operator=(const Gallery&) = delete;
    Gallery(Gallery&&) = delete;
    Gallery& operator=(Gallery&&) = delete;

    SpriteFileId sprite_file_id = 0;
    std::int32_t header_record_index = 0;
    std::uint32_t image_count = 0;
    std::uint32_t reference_count = 0;
    std::unique_ptr<Image[]> images;
};

} // namespace creatures1::display
