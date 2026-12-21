#pragma once

#include "../display/image.hpp"
#include "../world/geometry.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>

namespace creatures1::objects {

class Entity;

// Entity registration is an application-owned concern.  The native C1
// factory inserted each Entity into an MFC pointer array and the destructor
// removed it; this interface preserves that lifetime contract without
// leaking CPtrArray layout into the Entity class.
class EntityRegistryHost {
public:
    virtual ~EntityRegistryHost() = default;
    virtual void add_entity(Entity& entity) = 0;
    virtual std::size_t entity_count() const = 0;
    virtual Entity* entity_at(std::size_t index) const = 0;
    virtual void remove_entity_at(std::size_t index) = 0;
    virtual void report_invalid_index() const = 0;
};

// The archive stream owns buffering, dynamic-object framing, and MFC error
// policy. Entity owns the proven field order and the optional 32-byte image
// sequence payload.
class EntityArchive {
public:
    virtual ~EntityArchive() = default;
    virtual bool is_loading() const = 0;
    virtual display::Gallery* read_gallery() = 0;
    virtual void write_gallery(display::Gallery* gallery) = 0;
    virtual std::uint8_t read_byte() = 0;
    virtual std::int32_t read_int32() = 0;
    virtual void write_byte(std::uint8_t value) = 0;
    virtual void write_int32(std::int32_t value) = 0;
    virtual void read_bytes(void* destination, std::size_t count) = 0;
    virtual void write_bytes(const void* source, std::size_t count) = 0;
    // Dynamic object framing is supplied by the archive/runtime boundary.
    // Body serialization uses this for the polymorphic Limb chain reference;
    // the clean game model does not reproduce MFC's CArchive object table.
    virtual void* read_object_reference(
        std::string_view runtime_class_name) = 0;
    virtual void write_object_reference(
        const void* object, std::string_view runtime_class_name) = 0;
};

// Image loading is a display/cache concern. Entity only supplies the image
// selected by a sequence; the host performs the same cache-warming operation
// as the original CImage::GetPixelData call.
class ImagePreloadHost {
public:
    virtual ~ImagePreloadHost() = default;
    virtual void preload_image(const display::Image& image) = 0;
};

// Entity owns the sequence cursor and gallery-index transition. The renderer
// owns viewport clipping, world-wrap dirty unions, DC lifetime, and its
// deferred 64-entry queue; it receives the old and new sprite rectangles.
class EntityImageSequenceRenderHost {
public:
    virtual ~EntityImageSequenceRenderHost() = default;
    virtual void redraw_image_sequence_change(
        Entity& entity, const world::WorldRect& old_bounds,
        const world::WorldRect& new_bounds) = 0;
};

// Pixel storage and CHARSET.DTA ownership belong to the display subsystem.
// Entity owns only the indexed-image traversal and palette selection policy.
class EntityRasterHost {
public:
    virtual ~EntityRasterHost() = default;
    virtual std::uint8_t* current_image_pixels(Entity& entity,
                                                int& out_width,
                                                int& out_height) = 0;
    // Not native (neorender): the current image's text overlay (see
    // Image::text_overlay), the same size as its pixels; null for none.
    virtual std::uint8_t* current_image_text_overlay(Entity& /*entity*/) {
        return nullptr;
    }
    virtual const std::uint8_t* charset_glyph_rows(
        std::uint8_t character_code) const = 0;
    virtual int charset_glyph_advance_width(
        std::uint8_t character_code) const = 0;
};

// The recovered 32-byte C1 Entity record: gallery/image selection, render
// order, world position, and two pointers for the optional image sequence.
// The owning allocation is represented explicitly so an empty parsed sequence
// remains distinct from an Entity that has never received an `anim` sequence.
class Entity {
public:
    static constexpr std::size_t kImageSequenceCapacity = 0x20;
    using ImageSequenceBuffer = std::array<char, kImageSequenceCapacity>;

    static std::unique_ptr<Entity> create_object(
        EntityRegistryHost* registry = nullptr);

    Entity();
    explicit Entity(EntityRegistryHost* registry);
    virtual ~Entity();

    Entity(const Entity&) = delete;
    Entity& operator=(const Entity&) = delete;

    int world_x() const { return world_x_; }
    int world_y() const { return world_y_; }
    void set_world_x(int value) { world_x_ = value; }
    void set_world_y(int value) { world_y_ = value; }
    void move_to(int x, int y) {
        world_x_ = x;
        world_y_ = y;
    }

    int render_plane() const { return render_plane_; }
    void set_render_plane(int value) { render_plane_ = value; }

    void set_gallery(display::Gallery* gallery) { gallery_ = gallery; }
    display::Gallery* gallery() const { return gallery_; }
    std::uint8_t current_image_index() const { return current_image_index_; }
    std::uint8_t image_index_base() const { return image_index_base_; }
    void set_image_index(std::uint8_t index) { current_image_index_ = index; }
    void set_image_index_base(std::uint8_t index) { image_index_base_ = index; }

    // Scripted animation can briefly name the frame just beyond a gallery's
    // last entry. Keep that transient state from reaching the renderer or
    // turning the object's bounds into an empty rectangle.
    void normalize_current_image_index() {
        if (gallery_ == nullptr || gallery_->images == nullptr ||
            gallery_->image_count == 0 ||
            current_image_index_ < gallery_->image_count) {
            return;
        }
        current_image_index_ = image_index_base_ < gallery_->image_count
                                   ? image_index_base_
                                   : 0;
    }

    bool has_current_image() const {
        return gallery_ != nullptr && gallery_->images != nullptr &&
               current_image_index_ < gallery_->image_count;
    }

    const display::Image& current_image() const {
        return gallery_->images[current_image_index_];
    }
    int current_image_width() const {
        return has_current_image() ? current_image().width() : 0;
    }
    int current_image_height() const {
        return has_current_image() ? current_image().height() : 0;
    }

    // Not native (LibreCreatures): the frame the renderer draws.  Normally
    // the current one; while a dropped object falls it keeps showing the
    // frame it was carried in, and its drop script's new pose appears when
    // it lands (SimpleObject's fall).  Drawing only: bounds, hit tests and
    // CAOS all see the current frame.  Not saved.
    std::uint8_t drawn_image_index() const {
        return held_drawn_image_ >= 0 && gallery_ != nullptr &&
                       gallery_->images != nullptr &&
                       held_drawn_image_ < static_cast<int>(gallery_->image_count)
                   ? static_cast<std::uint8_t>(held_drawn_image_)
                   : current_image_index_;
    }
    bool drawn_image_held() const { return held_drawn_image_ >= 0; }
    void hold_drawn_image(std::uint8_t index) { held_drawn_image_ = index; }
    void release_drawn_image() { held_drawn_image_ = -1; }
    // The drawn frame's size (the current frame's when none is held).
    int drawn_image_width() const {
        const std::uint8_t index = drawn_image_index();
        return gallery_ != nullptr && gallery_->images != nullptr &&
                       index < gallery_->image_count
                   ? gallery_->images[index].width()
                   : 0;
    }
    int drawn_image_height() const {
        const std::uint8_t index = drawn_image_index();
        return gallery_ != nullptr && gallery_->images != nullptr &&
                       index < gallery_->image_count
                   ? gallery_->images[index].height()
                   : 0;
    }

    // sequence_end bounds both the search for the closing ']' and the
    // 32-byte destination write. Malformed CAOS -- reachable from any
    // third-party COB, not just a corrupted save -- used to read past
    // sequence_end looking for a ']' that was never coming, and to write
    // past image_sequence_'s fixed capacity with no check at all. Returns
    // nullptr on either failure instead of scanning or writing out of
    // bounds; the caller must stop executing the macro rather than
    // dereference a null cursor.
    //
    // The original (SimpleObject::ParseImageSequence @00429420, the
    // compound part's @0042b8b0) copies without a limit into its 32-byte
    // buffer and then writes the terminator. A sequence of exactly 32
    // characters therefore works there, with only the terminator landing
    // one byte past the buffer, and community COBs use that length. It is
    // stored here without a terminator: the end of the buffer ends the
    // sequence, as image_sequence_is_empty already treats it. From 33
    // characters the original writes sequence bytes past its buffer, and
    // that stays refused.
    char* parse_image_sequence(char* sequence_text, const char* sequence_end) {
        char* read_cursor = sequence_text + 1;
        if (image_sequence_ == nullptr) {
            image_sequence_ = std::make_unique<ImageSequenceBuffer>();
        }
        char* write_cursor = image_sequence_->data();
        const char* write_limit =
            image_sequence_->data() + image_sequence_->size();
        while (read_cursor < sequence_end && *read_cursor != ']') {
            if (write_cursor >= write_limit) {
                return nullptr;
            }
            *write_cursor++ = *read_cursor;
            ++read_cursor;
        }
        if (read_cursor >= sequence_end) {
            return nullptr;
        }
        if (write_cursor < write_limit) {
            *write_cursor = '\0';
        }
        image_sequence_cursor_ = 0;
        return read_cursor + 2;
    }

    bool image_sequence_is_empty() const {
        return image_sequence_ == nullptr ||
               image_sequence_cursor_ >= image_sequence_->size() ||
               (*image_sequence_)[image_sequence_cursor_] == '\0';
    }
    int relative_image_index() const {
        return static_cast<int>(current_image_index_) -
               static_cast<int>(image_index_base_);
    }
    void get_current_image_bounds(world::WorldRect& out_bounds) const;
    void advance_image_sequence(EntityImageSequenceRenderHost& renderer);
    // Vehicle::Tick uses the native direct cursor update while moving. It
    // deliberately does not perform the stationary path's redraw.
    void advance_image_sequence_for_moving_vehicle();

    // Native image selection captures the sprite bounds either side of the
    // index change and hands both rectangles to the renderer, which owns the
    // wrapped dirty union and viewport clipping.
    void set_image_index_and_redraw(std::uint8_t image_index,
                                    EntityImageSequenceRenderHost& renderer);
    void set_relative_image_index_and_redraw(
        std::int32_t relative_index, EntityImageSequenceRenderHost& renderer);
    void unregister_from_registry(EntityRegistryHost& registry);
    void serialize(EntityArchive& archive);
    void fill_current_image_rect(std::uint8_t palette_index,
                                 int min_x, int min_y, int max_x, int max_y,
                                 EntityRasterHost& raster);
    void draw_text_to_current_image(int pixel_x, int pixel_y,
                                    const char* text,
                                    std::uint8_t palette_index_0,
                                    std::uint8_t palette_index_1,
                                    std::uint8_t palette_index_2,
                                    EntityRasterHost& raster);
    // Not native (neorender): text drawn over this entity's picture instead
    // of into it.  A speech bubble's balloon is then one shared image, not a
    // private copy pinned in the pixel cache for each bubble.  The overlay
    // is indexed like the picture, 0 is clear, and it has the picture's 1x
    // size.  Both renderers draw it over the picture.  The serial changes
    // with each edit, so a texture cache can tell old text from new.
    void fill_text_overlay_rect(std::uint8_t palette_index, int min_x,
                                int min_y, int max_x, int max_y);
    void draw_text_to_text_overlay(int pixel_x, int pixel_y, const char* text,
                                   std::uint8_t palette_index_0,
                                   std::uint8_t palette_index_1,
                                   std::uint8_t palette_index_2,
                                   EntityRasterHost& raster);
    const std::uint8_t* text_overlay_pixels() const {
        return text_overlay_.get();
    }
    int text_overlay_width() const { return text_overlay_width_; }
    int text_overlay_height() const { return text_overlay_height_; }
    std::uint32_t text_overlay_serial() const { return text_overlay_serial_; }
    // See parse_image_sequence: sequence_end bounds the search for ']' so a
    // missing terminator (any third-party COB can send one) can't walk this
    // read past the script buffer. Returns nullptr on that failure.
    char* preload_image_sequence(char* sequence_text, const char* sequence_end,
                                 ImagePreloadHost& preload_host) const {
        char* read_cursor = sequence_text + 1;
        while (read_cursor < sequence_end && *read_cursor != ']') {
            const int image_index =
                static_cast<int>(*read_cursor) + image_index_base_ - '0';
            if (gallery_ != nullptr && gallery_->images != nullptr &&
                image_index >= 0 &&
                static_cast<std::uint32_t>(image_index) < gallery_->image_count) {
                preload_host.preload_image(gallery_->images[image_index]);
            }
            ++read_cursor;
        }
        if (read_cursor >= sequence_end) {
            return nullptr;
        }
        return read_cursor + 2;
    }

private:
    display::Gallery* gallery_ = nullptr;
    std::uint8_t current_image_index_ = 0;
    int held_drawn_image_ = -1;  // see drawn_image_index
    std::uint8_t image_index_base_ = 0;
    int render_plane_ = 0;
    int world_x_ = 0;
    int world_y_ = 0;
    std::unique_ptr<ImageSequenceBuffer> image_sequence_;
    std::size_t image_sequence_cursor_ = 0;
    EntityRegistryHost* registry_ = nullptr;
    std::uint8_t* prepare_text_overlay();
    std::unique_ptr<std::uint8_t[]> text_overlay_;
    int text_overlay_width_ = 0;
    int text_overlay_height_ = 0;
    std::uint32_t text_overlay_serial_ = 0;
};

} // namespace creatures1::objects
