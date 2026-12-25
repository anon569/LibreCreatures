#include "image.hpp"
#include "../common/lab_trace.hpp"

#include "blit.hpp"
#include "../world/geometry.hpp"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <new>

namespace creatures1::display {

std::size_t Image::resident_allocation_size(int width, int height) {
    const std::size_t pixel_count =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    return (pixel_count + 1U) & ~std::size_t{1U};
}

bool Image::has_flag(ImageCacheFlag flag) const {
    return (cache_flags_ & static_cast<std::uint8_t>(flag)) != 0;
}

void Image::clear_flag(ImageCacheFlag flag) {
    cache_flags_ &= static_cast<std::uint8_t>(~static_cast<std::uint8_t>(flag));
}

bool Image::is_pixel_data_resident() const {
    return has_flag(ImageCacheFlag::pixel_data_resident);
}

Image::~Image() {
    if (resident_cache_ != nullptr) {
        release_pixel_data(*resident_cache_);
    }
}

void Image::configure(Gallery* gallery,
                      int width,
                      int height,
                      std::uint32_t sprite_data_offset,
                      std::uint8_t cache_flags) {
    if (resident_cache_ != nullptr) {
        release_pixel_data(*resident_cache_);
    }
    // Not native (neorender): new content for a renderer's texture cache.
    content_serial_ = next_content_serial();
    gallery_ = gallery;
    width_ = width;
    height_ = height;
    sprite_data_offset_ = sprite_data_offset;
    cache_flags_ = cache_flags;
    lru_stamp_ = 0;
    cache_prev_ = nullptr;
    cache_next_ = nullptr;
    resident_cache_ = nullptr;
    lru_position_valid_ = false;
    pixel_data_.reset();
    text_overlay_.reset();
    edge_.reset();
}

void Image::set_edge(ImageEdge edge) {
    const int length =
        edge.side == ImageEdge::Side::bottom ? width_ : height_;
    const bool fits = !edge.pixels.empty() && length > 0 &&
                      edge.pixels.size() == static_cast<std::size_t>(length);
    if (!fits && edge_ == nullptr) {
        return;
    }
    edge_ = fits ? std::make_unique<ImageEdge>(std::move(edge)) : nullptr;
    content_serial_ = next_content_serial();
}

void Image::copy_with_edge(const std::uint8_t* pixels,
                           std::vector<std::uint8_t>& out) const {
    const std::size_t width = static_cast<std::size_t>(width_);
    const std::size_t height = static_cast<std::size_t>(height_);
    const std::size_t left = static_cast<std::size_t>(-drawn_left());
    const std::size_t stride = static_cast<std::size_t>(drawn_width());
    out.assign(stride * static_cast<std::size_t>(drawn_height()), 0);
    for (std::size_t row = 0; row < height; ++row) {
        std::copy_n(pixels + row * width, width,
                    out.data() + row * stride + left);
    }
    if (edge_ == nullptr) {
        return;
    }
    if (edge_->side == ImageEdge::Side::bottom) {
        std::copy_n(edge_->pixels.data(), width, out.data() + height * stride);
        return;
    }
    const std::size_t column =
        edge_->side == ImageEdge::Side::left ? 0 : width;
    for (std::size_t row = 0; row < height; ++row) {
        out[row * stride + column] = edge_->pixels[row];
    }
}

std::uint64_t Image::next_content_serial() {
    static std::uint64_t serial = 0;
    return ++serial;
}

void Image::forget_file_pixels(PixelCacheState& cache) {
    if (has_flag(ImageCacheFlag::owns_pixel_data_directly) ||
        is_cache_protected() || pixel_version_ != 0) {
        return;
    }
    release_pixel_data(cache);
    content_serial_ = next_content_serial();
}

std::uint8_t* Image::text_overlay() {
    if (text_overlay_ == nullptr && width_ > 0 && height_ > 0) {
        const std::size_t count =
            static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_);
        text_overlay_.reset(new std::uint8_t[count]());
    }
    return text_overlay_.get();
}

void Image::release_pixel_data(PixelCacheState& cache) {
    // An Image can only be unlinked from the cache that loaded it.  In
    // particular, do not let a mismatched caller corrupt a second cache.
    if (resident_cache_ != nullptr && resident_cache_ != &cache) {
        return;
    }

    auto entry = lru_position_valid_
                     ? lru_position_
                     : cache.lru_entries.end();
    if (entry != cache.lru_entries.end() && *entry != this) {
        entry = cache.lru_entries.end();
    }
    if (entry == cache.lru_entries.end()) {
        entry = std::find(cache.lru_entries.begin(),
                          cache.lru_entries.end(), this);
    }
    if (entry != cache.lru_entries.end()) {
        Image* previous = entry == cache.lru_entries.begin()
                              ? nullptr
                              : *std::prev(entry);
        auto next_entry = std::next(entry);
        Image* next = next_entry == cache.lru_entries.end()
                          ? nullptr
                          : *next_entry;
        if (previous != nullptr) {
            previous->cache_next_ = next;
        } else {
            cache.lru_head = next;
        }
        if (next != nullptr) {
            next->cache_prev_ = previous;
        } else {
            cache.lru_tail = previous;
        }
        cache.lru_entries.erase(entry);
    } else if (!is_pixel_data_resident()) {
        // A failed/partially rolled-back insertion must not leave a stale
        // canonical entry that makes eviction retry the same non-resident
        // image forever.  There is no allocation/accounting to release in
        // this branch; only remove the orphaned list node.
        return;
    }
    if (cache.lru_entries.empty()) {
        cache.lru_head = nullptr;
        cache.lru_tail = nullptr;
    }

    if (!is_pixel_data_resident()) {
        cache_prev_ = nullptr;
        cache_next_ = nullptr;
        lru_position_valid_ = false;
        return;
    }

    clear_flag(ImageCacheFlag::pixel_data_resident);
    cache_prev_ = nullptr;
    cache_next_ = nullptr;
    resident_cache_ = nullptr;
    lru_position_valid_ = false;
    pixel_data_.reset();
    const std::uint32_t allocation_size = static_cast<std::uint32_t>(
        resident_allocation_size(width_, height_));
    if (cache.bytes_used >= allocation_size) {
        cache.bytes_used -= allocation_size;
    } else {
        cache.bytes_used = 0;
    }
    if (cache.entry_count != 0) {
        --cache.entry_count;
    }
}

std::uint8_t* Image::get_pixel_data(
    PixelCacheState& cache,
    SpriteFileCache& sprite_files,
    const SpriteFileSearchPaths& paths,
    BinaryResourceFileSystem& files) {
    if (!has_flag(ImageCacheFlag::owns_pixel_data_directly) &&
        !is_pixel_data_resident()) {
        lru_stamp_ = ++cache.access_stamp;
        return load_pixel_data(cache, sprite_files, paths, files);
    }

    if (is_pixel_data_resident()) {
        // A resident image belongs to exactly one cache.  Returning its
        // pixels for a foreign cache is safe; relinking it there is not.
        if (resident_cache_ != &cache) {
            return pixel_data_.get();
        }

        lru_stamp_ = ++cache.access_stamp;
        auto entry = lru_position_valid_
                         ? lru_position_
                         : cache.lru_entries.end();
        if (entry != cache.lru_entries.end() && *entry != this) {
            entry = cache.lru_entries.end();
        }
        if (entry == cache.lru_entries.end()) {
            entry = std::find(cache.lru_entries.begin(),
                              cache.lru_entries.end(), this);
        }
        if (entry != cache.lru_entries.end() &&
            entry != cache.lru_entries.begin()) {
            auto old_head = cache.lru_entries.begin();
            Image* previous = *std::prev(entry);
            Image* next = std::next(entry) == cache.lru_entries.end()
                              ? nullptr
                              : *std::next(entry);
            previous->cache_next_ = next;
            if (next != nullptr) {
                next->cache_prev_ = previous;
            } else {
                cache.lru_tail = previous;
            }
            cache.lru_entries.splice(cache.lru_entries.begin(),
                                     cache.lru_entries, entry);
            lru_position_ = cache.lru_entries.begin();
            lru_position_valid_ = true;
            cache_prev_ = nullptr;
            cache_next_ = *old_head;
            (*old_head)->cache_prev_ = this;
            cache.lru_head = this;
        } else if (entry == cache.lru_entries.end()) {
            // Recover a missing canonical entry without following the stale
            // Image link fields that caused the observed crash.
            lru_position_ = cache.lru_entries.insert(
                cache.lru_entries.begin(), this);
            lru_position_valid_ = true;
            cache_prev_ = nullptr;
            cache_next_ = cache.lru_entries.size() > 1
                              ? *std::next(cache.lru_entries.begin())
                              : nullptr;
            if (cache_next_ != nullptr) {
                cache_next_->cache_prev_ = this;
            } else {
                cache.lru_tail = this;
            }
            cache.lru_head = this;
        } else {
            lru_position_ = entry;
            lru_position_valid_ = true;
            cache_prev_ = nullptr;
            auto next_entry = std::next(entry);
            cache_next_ = next_entry == cache.lru_entries.end()
                              ? nullptr
                              : *next_entry;
            if (cache_next_ != nullptr) {
                cache_next_->cache_prev_ = this;
            } else {
                cache.lru_tail = this;
            }
            cache.lru_head = this;
        }
    }
    return pixel_data_.get();
}

bool Image::remap_palette_indices(
    const PaletteRemapTable& palette,
    PixelCacheState& cache,
    SpriteFileCache& sprite_files,
    const SpriteFileSearchPaths& paths,
    BinaryResourceFileSystem& files) {
    std::uint8_t* pixels =
        get_pixel_data(cache, sprite_files, paths, files);
    if (pixels == nullptr || width_ < 0 || height_ < 0) {
        return false;
    }

    const std::size_t pixel_count =
        static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_);
    for (std::size_t index = 0; index < pixel_count; ++index) {
        pixels[index] = palette.remapped_palette_index[pixels[index]];
    }
    mark_pixels_changed();
    return true;
}

void Image::serialize(ImageArchive& archive) {
    if (archive.is_loading()) {
        if (resident_cache_ != nullptr) {
            release_pixel_data(*resident_cache_);
        }
        cache_prev_ = nullptr;
        cache_next_ = nullptr;
        resident_cache_ = nullptr;
        lru_position_valid_ = false;
        gallery_ = archive.read_gallery();
        cache_flags_ = archive.read_byte();
        width_ = archive.read_int32();
        height_ = archive.read_int32();
        sprite_data_offset_ = archive.read_uint32();

        cache_flags_ &= static_cast<std::uint8_t>(
            ~static_cast<std::uint8_t>(ImageCacheFlag::pixel_data_resident));
        lru_stamp_ = 0;
        edge_.reset();
        if (has_flag(ImageCacheFlag::owns_pixel_data_directly)) {
            pixel_data_.reset(new std::uint8_t[
                static_cast<std::size_t>(width_) *
                static_cast<std::size_t>(height_)]);
        } else {
            pixel_data_.reset();
        }
        return;
    }

    archive.write_gallery(gallery_);
    archive.write_byte(cache_flags_);
    archive.write_int32(width_);
    archive.write_int32(height_);
    archive.write_uint32(sprite_data_offset_);
}

bool place_dib_blit(int width, int height, int world_x, int world_y,
                    const world::WorldRect& clip_rect,
                    const world::WorldRect& view_rect,
                    DibBlitPlacement& out) {
    int source_right = width - 1;
    int source_bottom = height - 1;
    int relative_x = world_x - clip_rect.min_x;
    const int clip_origin_y = clip_rect.min_y;
    int relative_y = world_y - clip_origin_y;

    if (relative_x < (world::kWorldWidth / 2 + 1)) {
        if (relative_x < -(world::kWorldWidth / 2)) {
            relative_x += world::kWorldWidth;
        }
    } else {
        relative_x -= world::kWorldWidth;
    }

    const int image_right = relative_x + source_right;
    const int image_bottom = relative_y + source_bottom;
    const int clip_right = clip_rect.max_x - clip_rect.min_x - 1;
    const int clip_bottom = clip_rect.max_y - clip_origin_y - 1;
    if (relative_x > clip_right || relative_y > clip_bottom ||
        image_right < 0 || image_bottom < 0) {
        return false;
    }

    const int destination_x_offset = relative_x >= 0 ? relative_x : 0;
    int source_x = relative_x < 0 ? -relative_x : 0;
    const int destination_y_offset = relative_y >= 0 ? relative_y : 0;
    int source_y = relative_y < 0 ? -relative_y : 0;

    if (clip_right < image_right) {
        source_right += clip_right - image_right;
    }
    if (clip_bottom < image_bottom) {
        source_bottom += clip_bottom - image_bottom;
    }

    const int unwrapped_destination_x =
        clip_rect.min_x + destination_x_offset - view_rect.min_x;
    int destination_x = unwrapped_destination_x;
    const int destination_stride = view_rect.max_x - view_rect.min_x;
    if (destination_stride <= 0) {
        return false;
    }

    // A wrapped world coordinate and a one-pixel alignment pad can both make
    // the local destination negative.  Only add/subtract the world width when
    // that produces a destination that actually overlaps this DIB.  The old
    // unconditional `+ world width` turned a harmless -1 into 8351 and then
    // wrote a sprite into the next row/heap object at the viewport edge.
    const int initial_copy_width = source_right - source_x + 1;
    const auto destination_overlaps_dib = [&](int candidate) {
        return candidate < destination_stride &&
               candidate + initial_copy_width > 0;
    };
    if (!destination_overlaps_dib(destination_x)) {
        if (destination_overlaps_dib(destination_x + world::kWorldWidth)) {
            destination_x += world::kWorldWidth;
        } else if (destination_overlaps_dib(destination_x -
                                             world::kWorldWidth)) {
            destination_x -= world::kWorldWidth;
        } else {
            return false;
        }
    }

    int destination_y = destination_y_offset - view_rect.min_y +
                         clip_origin_y;
    int copy_width = initial_copy_width;
    int row_count = source_bottom - source_y + 1;

    if (destination_x < 0) {
        const int clipped_columns = -destination_x;
        source_x += clipped_columns;
        copy_width -= clipped_columns;
        destination_x = 0;
    }
    if (destination_x + copy_width > destination_stride) {
        copy_width = destination_stride - destination_x;
    }
    if (destination_y < 0) {
        const int clipped_rows = -destination_y;
        source_y += clipped_rows;
        row_count -= clipped_rows;
        destination_y = 0;
    }
    const int destination_height = view_rect.max_y - view_rect.min_y;
    if (destination_y + row_count > destination_height) {
        row_count = destination_height - destination_y;
    }
    if (copy_width <= 0 || row_count <= 0 || source_x > source_right ||
        source_y > source_bottom) {
        return false;
    }

    out.source_x = source_x;
    out.source_y = source_y;
    out.destination_x = destination_x;
    out.destination_y = destination_y;
    out.copy_width = copy_width;
    out.row_count = row_count;
    out.destination_stride = destination_stride;
    return true;
}

void blit_text_overlay_to_dib(const std::uint8_t* overlay, int width,
                              int height, std::uint8_t* dib_pixels,
                              int world_x, int world_y,
                              const world::WorldRect& clip_rect,
                              const world::WorldRect& view_rect) {
    DibBlitPlacement placement;
    if (overlay == nullptr || dib_pixels == nullptr ||
        !place_dib_blit(width, height, world_x, world_y, clip_rect, view_rect,
                        placement)) {
        return;
    }
    blit_zero_transparent_pixels(
        {const_cast<std::uint8_t*>(overlay), width}, placement.source_x,
        placement.source_y, {dib_pixels, placement.destination_stride},
        placement.destination_x, placement.destination_y,
        static_cast<std::uint32_t>(placement.copy_width), placement.row_count);
}

void Image::blit_edge_to_dib(std::uint8_t* dib_pixels, int world_x,
                             int world_y, const world::WorldRect& clip_rect,
                             const world::WorldRect& view_rect) const {
    int width = 1;
    int height = height_;
    switch (edge_->side) {
        case ImageEdge::Side::left:
            --world_x;
            break;
        case ImageEdge::Side::right:
            world_x += width_;
            break;
        case ImageEdge::Side::bottom:
            world_y += height_;
            width = width_;
            height = 1;
            break;
    }
    DibBlitPlacement placement;
    if (!place_dib_blit(width, height, world_x, world_y, clip_rect, view_rect,
                        placement)) {
        return;
    }
    blit_zero_transparent_pixels(
        {edge_->pixels.data(), width}, placement.source_x, placement.source_y,
        {dib_pixels, placement.destination_stride}, placement.destination_x,
        placement.destination_y,
        static_cast<std::uint32_t>(placement.copy_width), placement.row_count);
}

void Image::blit_to_dib(
    std::uint8_t* dib_pixels,
    int world_x,
    int world_y,
    const world::WorldRect& clip_rect,
    const world::WorldRect& view_rect,
    bool direct_copy,
    PixelCacheState& cache,
    SpriteFileCache& sprite_files,
    const SpriteFileSearchPaths& paths,
    BinaryResourceFileSystem& files) {
    // The edge has a place of its own: the area to draw can hold it and
    // nothing of the picture.
    if (edge_ != nullptr &&
        get_pixel_data(cache, sprite_files, paths, files) != nullptr) {
        blit_edge_to_dib(dib_pixels, world_x, world_y, clip_rect, view_rect);
    }
    DibBlitPlacement placement;
    if (!place_dib_blit(width_, height_, world_x, world_y, clip_rect,
                        view_rect, placement)) {
        return;
    }
    const int source_x = placement.source_x;
    const int source_y = placement.source_y;
    const int destination_x = placement.destination_x;
    const int destination_y = placement.destination_y;
    const int copy_width = placement.copy_width;
    const int row_count = placement.row_count;
    const int destination_stride = placement.destination_stride;

    std::uint8_t* pixels =
        get_pixel_data(cache, sprite_files, paths, files);
    if (pixels == nullptr) {
        return;
    }

    const int source_stride = width_;
    const std::uint32_t safe_copy_width =
        static_cast<std::uint32_t>(copy_width);
    if (!direct_copy) {
        blit_zero_transparent_pixels(
            {pixels, source_stride}, source_x, source_y,
            {dib_pixels, destination_stride}, destination_x, destination_y,
            safe_copy_width, row_count);
        return;
    }

    std::uint8_t* source_row = pixels + source_y * source_stride + source_x;
    std::uint8_t* destination_row =
        dib_pixels + destination_y * destination_stride + destination_x;
    for (int row = 0; row < row_count; ++row) {
        std::memcpy(destination_row, source_row, safe_copy_width);
        source_row += source_stride;
        destination_row += destination_stride;
    }
}

std::uint8_t* Image::load_pixel_data(
    PixelCacheState& cache,
    SpriteFileCache& sprite_files,
    const SpriteFileSearchPaths& paths,
    BinaryResourceFileSystem& files) {
    common::lab_trace(common::LabTrace::sprites, "pixels load %d %d",
                      static_cast<int>(width()), static_cast<int>(height()));
    if (gallery_ == nullptr || width_ < 0 || height_ < 0) {
        return nullptr;
    }

    BinaryResourceFile* sprite_file =
        sprite_files.acquire(gallery_->sprite_file_id, paths, files);
    if (sprite_file == nullptr ||
        !sprite_file->seek_from_beginning(sprite_data_offset_)) {
        return nullptr;
    }

    const std::size_t pixel_count =
        static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_);
    const std::size_t allocation_size =
        resident_allocation_size(width_, height_);
    constexpr std::uint32_t kPixelCacheByteLimit = 0x0c800000U;

    for (;;) {
        const std::uint64_t projected_size =
            static_cast<std::uint64_t>(cache.bytes_used) + allocation_size;
        if (projected_size <= kPixelCacheByteLimit) {
            // Value-initialised: resident_allocation_size rounds the pixel
            // count up to an even length, so the trailing byte is never
            // written by the read.
            std::unique_ptr<std::uint8_t[]> pixel_buffer(
                new (std::nothrow) std::uint8_t[allocation_size]());
            if (pixel_buffer != nullptr) {
                if (!sprite_file->read_exact(pixel_buffer.get(), pixel_count)) {
                    // Publishing the allocation regardless is what made a
                    // failed read invisible: the image was marked resident and
                    // then blitted from a buffer nothing had written.  Report
                    // it the way an unavailable image is already reported.
                    return nullptr;
                }
                pixel_data_ = std::move(pixel_buffer);
                cache.bytes_used += static_cast<std::uint32_t>(allocation_size);
                ++cache.entry_count;
                lru_position_ = cache.lru_entries.insert(
                    cache.lru_entries.begin(), this);
                lru_position_valid_ = true;
                cache_prev_ = nullptr;
                cache_next_ = cache.lru_entries.size() > 1
                                  ? *std::next(cache.lru_entries.begin())
                                  : nullptr;
                if (cache_next_ != nullptr) {
                    cache_next_->cache_prev_ = this;
                } else {
                    cache.lru_tail = this;
                }
                cache.lru_head = this;
                cache_flags_ |= static_cast<std::uint8_t>(
                    ImageCacheFlag::pixel_data_resident);
                resident_cache_ = &cache;
                return pixel_data_.get();
            }
        }

        // The canonical list is authoritative.  If a previous failed
        // insertion left this image listed while non-resident, discard that
        // node before retrying so the next eviction pass can make progress.
        auto stale_entry = std::find(cache.lru_entries.begin(),
                                     cache.lru_entries.end(), this);
        if (stale_entry != cache.lru_entries.end()) {
            release_pixel_data(cache);
        }

        Image* candidate = nullptr;
        for (auto entry = cache.lru_entries.rbegin();
             entry != cache.lru_entries.rend(); ++entry) {
            if (!(*entry)->has_flag(ImageCacheFlag::cache_protected)) {
                candidate = *entry;
                break;
            }
        }
        if (candidate == nullptr) {
            return nullptr;
        }
        candidate->release_pixel_data(cache);
    }
}

} // namespace creatures1::display
