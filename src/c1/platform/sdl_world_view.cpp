#include "windows_shell.hpp"

#include "sdl_world_view.hpp"
#include "../common/lab_trace.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace creatures1::platform {
namespace {

// Textures kept on the GPU before the least recently drawn are dropped.
constexpr std::size_t kTextureBudgetBytes = 256u * 1024u * 1024u;

bool ensure_sdl_video() {
    static bool attempted = false;
    static bool ready = false;
    if (attempted) {
        return ready;
    }
    attempted = true;
    // SDL is a guest in an MFC window: MFC runs the message loop, owns the
    // mouse capture, the menus and Alt+F4.  SDL only draws.  Unless told
    // otherwise it also keeps the display awake and the screen saver off.
    SDL_SetHint(SDL_HINT_WINDOWS_ENABLE_MESSAGELOOP, "0");
    SDL_SetHint(SDL_HINT_MOUSE_AUTO_CAPTURE, "0");
    SDL_SetHint(SDL_HINT_WINDOWS_CLOSE_ON_ALT_F4, "0");
    SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "1");
    ready = SDL_Init(SDL_INIT_VIDEO);
    // SDL makes every window it knows a drop target while these are enabled,
    // so a file dropped on the view went to SDL and not to the main frame.
    SDL_SetEventEnabled(SDL_EVENT_DROP_FILE, false);
    SDL_SetEventEnabled(SDL_EVENT_DROP_TEXT, false);
    return ready;
}

// The on-screen position of something at world_x, with the world's
// horizontal wrap: as Image::blit_to_dib does it, the copy nearest the
// viewport, moved a world-width either way if that is the one that shows.
int wrapped_screen_x(int world_x, int width, const world::WorldRect& view) {
    const int view_width = view.max_x - view.min_x;
    int x = world_x - view.min_x;
    if (x > world::kWorldWidth / 2) {
        x -= world::kWorldWidth;
    } else if (x < -(world::kWorldWidth / 2)) {
        x += world::kWorldWidth;
    }
    const auto shows = [&](int candidate) {
        return candidate < view_width && candidate + width > 0;
    };
    if (!shows(x)) {
        if (shows(x + world::kWorldWidth)) {
            x += world::kWorldWidth;
        } else if (shows(x - world::kWorldWidth)) {
            x -= world::kWorldWidth;
        }
    }
    return x;
}

// The window properties that hold SDL's window procedure and the one the
// window had before SDL wrapped it.
constexpr char kSdlWindowProcProperty[] = "LibreCreatures.SdlWindowProc";
constexpr char kMfcWindowProcProperty[] = "LibreCreatures.MfcWindowProc";

// What SDL has to see to draw: that the window is shown, its size, the
// display it is on, and what is to be painted.
bool sdl_needs_message(UINT message) {
    switch (message) {
    case WM_SHOWWINDOW:
    case WM_WINDOWPOSCHANGING:
    case WM_WINDOWPOSCHANGED:
    case WM_DISPLAYCHANGE:
    case WM_PAINT:
    case WM_ERASEBKGND:
        return true;
    default:
        return false;
    }
}

// SDL's own procedure passes most messages on to MFC's, but not all, and acts
// on some first.  It drops SC_KEYMENU, so Alt and a letter opened no menu;
// it sets its own cursor, the system arrow, when the mouse comes in and at
// WM_SETCURSOR, so the Windows pointer showed through the hand; it turns off
// press and hold, the right click of a touch screen.  So SDL gets only what
// it needs to draw, and everything else goes straight to MFC.
LRESULT CALLBACK guest_window_proc(HWND window, UINT message, WPARAM w_param,
                                   LPARAM l_param) {
    const auto procedure = reinterpret_cast<WNDPROC>(::GetPropA(
        window, sdl_needs_message(message) ? kSdlWindowProcProperty
                                           : kMfcWindowProcProperty));
    return procedure == nullptr
               ? ::DefWindowProcA(window, message, w_param, l_param)
               : ::CallWindowProcA(procedure, window, message, w_param,
                                   l_param);
}

} // namespace

std::unique_ptr<SdlWorldView> SdlWorldView::create(void* window,
                                                   const std::string& driver) {
    if (window == nullptr || !ensure_sdl_video()) {
        return nullptr;
    }
    HWND hwnd = static_cast<HWND>(window);
    const LONG_PTR mfc_proc = ::GetWindowLongPtrA(hwnd, GWLP_WNDPROC);
    const SDL_PropertiesID properties = SDL_CreateProperties();
    SDL_SetPointerProperty(properties,
                           SDL_PROP_WINDOW_CREATE_WIN32_HWND_POINTER, window);
    SDL_Window* sdl_window = SDL_CreateWindowWithProperties(properties);
    SDL_DestroyProperties(properties);
    if (sdl_window == nullptr) {
        return nullptr;
    }
    // SDL asks for WM_TOUCH, and Windows then makes no mouse messages of a
    // touch.  The game knows only the mouse.
    ::UnregisterTouchWindow(hwnd);
    SDL_Renderer* renderer = SDL_CreateRenderer(
        sdl_window, driver.empty() ? nullptr : driver.c_str());
    if (renderer == nullptr) {
        SDL_DestroyWindow(sdl_window);
        return nullptr;
    }
    std::unique_ptr<SdlWorldView> view(new SdlWorldView(sdl_window, renderer));
    view->hook_messages(window, mfc_proc);
    return view;
}

void SdlWorldView::hook_messages(void* window, std::intptr_t mfc_proc) {
    HWND hwnd = static_cast<HWND>(window);
    const LONG_PTR sdl_proc = ::GetWindowLongPtrA(hwnd, GWLP_WNDPROC);
    if (sdl_proc == 0 || mfc_proc == 0) {
        return;
    }
    if (!::SetPropA(hwnd, kSdlWindowProcProperty,
                    reinterpret_cast<HANDLE>(sdl_proc)) ||
        !::SetPropA(hwnd, kMfcWindowProcProperty,
                    reinterpret_cast<HANDLE>(mfc_proc))) {
        ::RemovePropA(hwnd, kSdlWindowProcProperty);
        return;
    }
    ::SetWindowLongPtrA(hwnd, GWLP_WNDPROC,
                        reinterpret_cast<LONG_PTR>(&guest_window_proc));
    hooked_window_ = window;
    sdl_window_proc_ = sdl_proc;
}

void SdlWorldView::unhook_messages() {
    if (hooked_window_ == nullptr) {
        return;
    }
    HWND hwnd = static_cast<HWND>(hooked_window_);
    // SDL puts MFC's procedure back when it lets go of the window, so its
    // own must be back in place first.
    if (::GetWindowLongPtrA(hwnd, GWLP_WNDPROC) ==
        reinterpret_cast<LONG_PTR>(&guest_window_proc)) {
        ::SetWindowLongPtrA(hwnd, GWLP_WNDPROC, sdl_window_proc_);
    }
    ::RemovePropA(hwnd, kSdlWindowProcProperty);
    ::RemovePropA(hwnd, kMfcWindowProcProperty);
    hooked_window_ = nullptr;
}

SdlWorldView::SdlWorldView(SDL_Window* window, SDL_Renderer* renderer)
    : window_(window), renderer_(renderer) {}

SdlWorldView::~SdlWorldView() {
    unhook_messages();
    clear_textures();
    if (composed_ != nullptr) {
        SDL_DestroyTexture(composed_);
    }
    if (renderer_ != nullptr) {
        SDL_DestroyRenderer(renderer_);
    }
    if (window_ != nullptr) {
        // A wrapped window is only let go of, not destroyed: MFC owns it.
        SDL_DestroyWindow(window_);
    }
}

const char* SdlWorldView::driver_name() const {
    const char* name = SDL_GetRendererName(renderer_);
    return name == nullptr ? "" : name;
}

void SdlWorldView::clear_textures() {
    for (auto& [key, cached] : textures_) {
        if (cached.texture != nullptr) {
            SDL_DestroyTexture(cached.texture);
        }
    }
    textures_.clear();
    texture_bytes_ = 0;
}

SDL_Texture* SdlWorldView::upload(const std::uint8_t* rgba, int width,
                                  int height, std::size_t& bytes) {
    common::lab_trace(common::LabTrace::sprites, "texture upload %d %d", width,
                      height);
    SDL_Texture* texture =
        SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32,
                          SDL_TEXTUREACCESS_STATIC, width, height);
    if (texture == nullptr) {
        return nullptr;
    }
    if (!SDL_UpdateTexture(texture, nullptr, rgba, width * 4)) {
        SDL_DestroyTexture(texture);
        return nullptr;
    }
    bytes = static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u;
    return texture;
}

SDL_Texture* SdlWorldView::texture_for(C1WindowsDocument& document,
                                       display::Gallery& gallery,
                                       std::size_t index,
                                       display::ImageTier tier, bool opaque) {
    display::Image& image = gallery.images[index];
    const TextureKey key{&image, gallery.sprite_file_id,
                         gallery.header_record_index, index, tier, opaque,
                         false};
    auto found = textures_.find(key);
    if (found != textures_.end()) {
        if (found->second.content_serial == image.content_serial() &&
            (tier != display::ImageTier::spr ||
             found->second.pixel_version == image.pixel_version())) {
            found->second.last_used = frame_number_;
            return found->second.texture;
        }
        // The game has drawn into the image since it was uploaded, or it is
        // a new image where an old one was (a creature's body gallery,
        // rebuilt as it ages).
        SDL_DestroyTexture(found->second.texture);
        texture_bytes_ -= found->second.bytes;
        textures_.erase(found);
    }

    CachedTexture cached;
    cached.pixel_version = image.pixel_version();
    cached.content_serial = image.content_serial();
    cached.last_used = frame_number_;
    if (tier == display::ImageTier::spr) {
        const std::uint8_t* pixels = document.indexed_image_pixels(image);
        if (pixels == nullptr || image.width() <= 0 || image.height() <= 0) {
            return nullptr;
        }
        // The picture and an edge beside it are one texture, so that they are
        // scaled in one piece.
        if (image.edge() != nullptr) {
            image.copy_with_edge(pixels, scratch_indexed_);
            pixels = scratch_indexed_.data();
        }
        const int width = image.drawn_width();
        const int height = image.drawn_height();
        const auto& palette = document.frame_palette();
        scratch_rgba_.resize(static_cast<std::size_t>(width) * height * 4u);
        std::uint8_t* out = scratch_rgba_.data();
        for (std::size_t i = 0, n = static_cast<std::size_t>(width) * height;
             i < n; ++i, out += 4) {
            const std::uint8_t value = pixels[i];
            const display::FrameColour& colour = palette[value];
            out[0] = colour.red;
            out[1] = colour.green;
            out[2] = colour.blue;
            // The 8-bit blitter skips index 0 on sprites and copies it on
            // background tiles; alpha says the same thing.
            out[3] = (value == 0 && !opaque) ? 0 : 255;
        }
        cached.texture = upload(scratch_rgba_.data(), width, height,
                                cached.bytes);
    } else {
        display::RgbaImage decoded;
        if (!document.decode_image_tier(gallery, index, tier, decoded)) {
            return nullptr;
        }
        cached.texture = upload(decoded.rgba.data(), decoded.width,
                                decoded.height, cached.bytes);
    }
    if (cached.texture == nullptr) {
        return nullptr;
    }
    SDL_SetTextureBlendMode(cached.texture,
                            opaque ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_BLEND);
    texture_bytes_ += cached.bytes;
    SDL_Texture* texture = cached.texture;
    textures_.emplace(key, cached);
    return texture;
}

// The text the game wrote over an image (Image::text_overlay), for drawing
// over its S32 art: the overlay's pixels in the game's palette, 0 clear.
SDL_Texture* SdlWorldView::text_overlay_texture_for(C1WindowsDocument& document,
                                                    display::Gallery& gallery,
                                                    std::size_t index) {
    display::Image& image = gallery.images[index];
    const std::uint8_t* overlay = image.text_overlay_if_any();
    const int width = image.width();
    const int height = image.height();
    if (overlay == nullptr || width <= 0 || height <= 0) {
        return nullptr;
    }
    const TextureKey key{&image, gallery.sprite_file_id,
                         gallery.header_record_index, index,
                         display::ImageTier::spr, false, true};
    auto found = textures_.find(key);
    if (found != textures_.end()) {
        if (found->second.content_serial == image.content_serial() &&
            found->second.pixel_version == image.pixel_version()) {
            found->second.last_used = frame_number_;
            return found->second.texture;
        }
        SDL_DestroyTexture(found->second.texture);
        texture_bytes_ -= found->second.bytes;
        textures_.erase(found);
    }
    CachedTexture cached;
    cached.pixel_version = image.pixel_version();
    cached.content_serial = image.content_serial();
    cached.last_used = frame_number_;
    const auto& palette = document.frame_palette();
    scratch_rgba_.resize(static_cast<std::size_t>(width) * height * 4u);
    std::uint8_t* out = scratch_rgba_.data();
    for (std::size_t i = 0, n = static_cast<std::size_t>(width) * height; i < n;
         ++i, out += 4) {
        const display::FrameColour& colour = palette[overlay[i]];
        out[0] = colour.red;
        out[1] = colour.green;
        out[2] = colour.blue;
        out[3] = overlay[i] == 0 ? 0 : 255;
    }
    cached.texture = upload(scratch_rgba_.data(), width, height, cached.bytes);
    if (cached.texture == nullptr) {
        return nullptr;
    }
    SDL_SetTextureBlendMode(cached.texture, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(cached.texture, SDL_SCALEMODE_NEAREST);
    texture_bytes_ += cached.bytes;
    SDL_Texture* texture = cached.texture;
    textures_.emplace(key, cached);
    return texture;
}

// An entity's own text overlay (a speech bubble's words over the shared
// balloon).  Keyed by the entity; the overlay serial tells new text, or a new
// entity at the same address, from what was uploaded.
SDL_Texture* SdlWorldView::entity_text_overlay_texture_for(
    C1WindowsDocument& document, const objects::Entity& entity) {
    const std::uint8_t* overlay = entity.text_overlay_pixels();
    const int width = entity.text_overlay_width();
    const int height = entity.text_overlay_height();
    if (overlay == nullptr || width <= 0 || height <= 0) {
        return nullptr;
    }
    const TextureKey key{nullptr, 0, 0,
                         reinterpret_cast<std::size_t>(&entity),
                         display::ImageTier::spr, false, true};
    auto found = textures_.find(key);
    if (found != textures_.end()) {
        if (found->second.content_serial == entity.text_overlay_serial()) {
            found->second.last_used = frame_number_;
            return found->second.texture;
        }
        SDL_DestroyTexture(found->second.texture);
        texture_bytes_ -= found->second.bytes;
        textures_.erase(found);
    }
    CachedTexture cached;
    cached.content_serial = entity.text_overlay_serial();
    cached.last_used = frame_number_;
    const auto& palette = document.frame_palette();
    scratch_rgba_.resize(static_cast<std::size_t>(width) * height * 4u);
    std::uint8_t* out = scratch_rgba_.data();
    for (std::size_t i = 0, n = static_cast<std::size_t>(width) * height; i < n;
         ++i, out += 4) {
        const display::FrameColour& colour = palette[overlay[i]];
        out[0] = colour.red;
        out[1] = colour.green;
        out[2] = colour.blue;
        out[3] = overlay[i] == 0 ? 0 : 255;
    }
    cached.texture = upload(scratch_rgba_.data(), width, height, cached.bytes);
    if (cached.texture == nullptr) {
        return nullptr;
    }
    SDL_SetTextureBlendMode(cached.texture, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(cached.texture, SDL_SCALEMODE_NEAREST);
    texture_bytes_ += cached.bytes;
    SDL_Texture* texture = cached.texture;
    textures_.emplace(key, cached);
    return texture;
}

void SdlWorldView::evict_to_budget() {
    while (texture_bytes_ > kTextureBudgetBytes && !textures_.empty()) {
        auto oldest = std::min_element(
            textures_.begin(), textures_.end(),
            [](const auto& left, const auto& right) {
                return left.second.last_used < right.second.last_used;
            });
        if (oldest->second.last_used == frame_number_) {
            return;  // everything left is on screen now
        }
        SDL_DestroyTexture(oldest->second.texture);
        texture_bytes_ -= oldest->second.bytes;
        textures_.erase(oldest);
    }
}

void SdlWorldView::draw_scene(C1WindowsDocument& document,
                              const std::vector<display::SceneItem>& scene,
                              std::size_t first, std::size_t last,
                              const world::WorldRect& viewport, float zoom,
                              float scale, float text_scale) {
    for (std::size_t position = first; position < last; ++position) {
        const display::SceneItem& item = scene[position];
        display::Gallery* gallery = item.gallery;
        if (gallery == nullptr || gallery->images == nullptr ||
            item.image_index >= gallery->image_count) {
            continue;
        }
        const display::Image& image = gallery->images[item.image_index];
        const int width = image.width();
        const int height = image.height();
        if (width <= 0 || height <= 0) {
            continue;
        }
        display::ImageTier tier =
            document.draw_tier_for(*gallery, item.image_index, zoom);
        SDL_Texture* texture = texture_for(document, *gallery, item.image_index,
                                           tier, item.opaque);
        if (texture == nullptr && tier != display::ImageTier::spr) {
            tier = display::ImageTier::spr;
            texture = texture_for(document, *gallery, item.image_index, tier,
                                  item.opaque);
        }
        if (texture == nullptr) {
            continue;
        }
        // Whole-number magnification of a tier's pixels stays crisp
        // (nearest); anything else is filtered.
        const float tier_magnification =
            scale / static_cast<float>(display::tier_scale(tier));
        SDL_SetTextureScaleMode(texture,
                                tier_magnification >= 1.0f &&
                                        tier_magnification ==
                                            std::floor(tier_magnification)
                                    ? SDL_SCALEMODE_NEAREST
                                    : SDL_SCALEMODE_LINEAR);
        // An edge beside the picture is drawn with its 1x pixels; S32 art is a
        // drawing of its own and fills the picture's place alone.
        const bool with_edge = tier == display::ImageTier::spr;
        const int drawn_left = with_edge ? image.drawn_left() : 0;
        const int drawn_width = with_edge ? image.drawn_width() : width;
        const int drawn_height = with_edge ? image.drawn_height() : height;
        const int x = wrapped_screen_x(item.world_x + drawn_left, drawn_width,
                                       viewport);
        const int y = item.world_y - viewport.min_y;
        // Edges on whole screen pixels, so neighbouring background tiles
        // meet exactly at any zoom.
        const float left = std::round(static_cast<float>(x) * scale);
        const float top = std::round(static_cast<float>(y) * scale);
        const SDL_FRect destination{
            left, top,
            std::round(static_cast<float>(x + drawn_width) * scale) - left,
            std::round(static_cast<float>(y + drawn_height) * scale) - top};
        SDL_RenderTexture(renderer_, texture, nullptr, &destination);
        // Text the game wrote over S32 art (a blackboard's words) goes on
        // top; the 1x pixels already carry it.
        if (tier != display::ImageTier::spr) {
            if (SDL_Texture* text =
                    text_overlay_texture_for(document, *gallery, item.image_index)) {
                SDL_RenderTexture(renderer_, text, nullptr, &destination);
            }
        }
        if (item.entity != nullptr &&
            item.entity->text_overlay_pixels() != nullptr) {
            if (SDL_Texture* text =
                    entity_text_overlay_texture_for(document, *item.entity)) {
                if (text_scale == scale) {
                    SDL_RenderTexture(renderer_, text, nullptr, &destination);
                } else {
                    // Each letter pixel a whole number of screen pixels,
                    // centred on the balloon: the same crisp words on
                    // every renderer.
                    SDL_SetTextureScaleMode(text, SDL_SCALEMODE_NEAREST);
                    const float text_width =
                        static_cast<float>(item.entity->text_overlay_width()) *
                        text_scale;
                    const float text_height =
                        static_cast<float>(item.entity->text_overlay_height()) *
                        text_scale;
                    const SDL_FRect centred{
                        std::round(destination.x +
                                   (destination.w - text_width) / 2.0f),
                        std::round(destination.y +
                                   (destination.h - text_height) / 2.0f),
                        text_width, text_height};
                    SDL_RenderTexture(renderer_, text, nullptr, &centred);
                }
            }
        }
    }
}

SDL_Texture* SdlWorldView::composition_target(int width, int height) {
    if (composed_ != nullptr && composed_width_ == width &&
        composed_height_ == height) {
        return composed_;
    }
    if (composed_ != nullptr) {
        SDL_DestroyTexture(composed_);
        composed_ = nullptr;
    }
    const int largest = static_cast<int>(SDL_GetNumberProperty(
        SDL_GetRendererProperties(renderer_),
        SDL_PROP_RENDERER_MAX_TEXTURE_SIZE_NUMBER, 0));
    if (width <= 0 || height <= 0 ||
        (largest > 0 && (width > largest || height > largest))) {
        return nullptr;
    }
    composed_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_XRGB8888,
                                  SDL_TEXTUREACCESS_TARGET, width, height);
    if (composed_ == nullptr) {
        return nullptr;
    }
    composed_width_ = width;
    composed_height_ = height;
    SDL_SetTextureBlendMode(composed_, SDL_BLENDMODE_NONE);
    // Pixel art scaling keeps every source pixel a solid block and blends
    // only the screen pixel where two meet.  SDL's Direct3D 9 renderer
    // accepts it but samples nearest, which doubles rows and columns, so
    // that one gets linear filtering.
    const char* name = SDL_GetRendererName(renderer_);
    const bool direct3d9 =
        name != nullptr && std::strcmp(name, "direct3d") == 0;
    if (direct3d9 ||
        !SDL_SetTextureScaleMode(composed_, SDL_SCALEMODE_PIXELART)) {
        SDL_SetTextureScaleMode(composed_, SDL_SCALEMODE_LINEAR);
    }
    return composed_;
}

void SdlWorldView::render_frame(C1WindowsDocument& document,
                                const std::vector<display::SceneItem>& scene,
                                const world::WorldRect& viewport, float zoom,
                                const world::WorldRect* debug_highlight,
                                const RoomOutlines* rooms,
                                display::RgbFrame* capture) {
    ++frame_number_;
    // A whole-number zoom draws every sprite straight to the screen.  Any
    // other zoom (scale world height to window) first draws the view at the
    // nearest whole multiple of its size (at least 1x), where every tier's
    // pixels land on whole pixels exactly as at 1x or 2x, then scales that
    // one picture to the window.  Scaling each sprite on its own sampled
    // neighbouring sprites at different phases: seams showed where scenery
    // repeats the background under it.
    const bool whole_zoom = zoom >= 1.0f && zoom == std::floor(zoom);
    const int view_width = viewport.max_x - viewport.min_x;
    const int view_height = viewport.max_y - viewport.min_y;
    // Speech bubbles carry their words as a separate overlay.  Magnified,
    // from the first of them on (bubbles and the hand are the top planes),
    // items go straight to the screen, so the words can be drawn at a whole
    // scale.  Below 1x the words shrink with their balloon.
    std::size_t composed_end = scene.size();
    if (!whole_zoom && zoom > 1.0f) {
        for (std::size_t position = 0; position < scene.size(); ++position) {
            const objects::Entity* entity = scene[position].entity;
            if (entity != nullptr && entity->text_overlay_pixels() != nullptr) {
                composed_end = position;
                break;
            }
        }
    }
    SDL_Texture* composed = nullptr;
    if (!whole_zoom && zoom > 0.0f) {
        const int multiple =
            (std::max)(1, static_cast<int>(std::lround(zoom)));
        composed = composition_target(view_width * multiple,
                                      view_height * multiple);
        if (composed != nullptr && SDL_SetRenderTarget(renderer_, composed)) {
            SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
            SDL_RenderClear(renderer_);
            // Tiers as for the multiple drawn: @2x only when that is 2x.
            const float composed_scale = static_cast<float>(multiple);
            draw_scene(document, scene, 0, composed_end, viewport,
                       composed_scale, composed_scale, composed_scale);
            SDL_SetRenderTarget(renderer_, nullptr);
        } else {
            composed = nullptr;
        }
    }
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
    SDL_RenderClear(renderer_);
    if (composed != nullptr) {
        const SDL_FRect destination{
            0.0f, 0.0f, static_cast<float>(view_width) * zoom,
            static_cast<float>(view_height) * zoom};
        SDL_RenderTexture(renderer_, composed, nullptr, &destination);
        const float text_scale = std::floor(zoom);
        draw_scene(document, scene, composed_end, scene.size(), viewport,
                   zoom, zoom, text_scale);
    } else {
        draw_scene(document, scene, 0, scene.size(), viewport, zoom, zoom,
                   zoom);
    }

    if (rooms != nullptr) {
        for (std::size_t index = 0; index < rooms->table.room_count; ++index) {
            const world::MapRectangle& room = rooms->table.rooms[index].bounds;
            const bool highlighted =
                rooms->highlighted != nullptr &&
                std::find(rooms->highlighted->begin(), rooms->highlighted->end(),
                          index) != rooms->highlighted->end();
            if (highlighted) {
                SDL_SetRenderDrawColor(renderer_, 255, 255, 255, 255);
            } else {
                SDL_SetRenderDrawColor(renderer_, 255, 220, 0, 255);
            }
            const int width = room.right - room.left;
            const int x = wrapped_screen_x(room.left, width, viewport);
            // Whole screen pixels, so the outline stays one pixel wide.
            const SDL_FRect outline{
                std::round(static_cast<float>(x) * zoom),
                std::round(static_cast<float>(room.top - viewport.min_y) * zoom),
                std::round(static_cast<float>(width) * zoom) + 1.0f,
                std::round(static_cast<float>(room.bottom - room.top) * zoom) + 1.0f};
            SDL_RenderRect(renderer_, &outline);
        }
    }

    if (debug_highlight != nullptr && debug_highlight->max_x != 0) {
        SDL_SetRenderDrawColor(renderer_, 255, 0, 255, 255);
        const SDL_FRect outline{
            static_cast<float>(debug_highlight->min_x - viewport.min_x) * zoom,
            static_cast<float>(debug_highlight->min_y - viewport.min_y) * zoom,
            static_cast<float>(debug_highlight->max_x - debug_highlight->min_x) *
                zoom,
            static_cast<float>(debug_highlight->max_y - debug_highlight->min_y) *
                zoom};
        SDL_RenderRect(renderer_, &outline);
    }

    if (capture != nullptr) {
        *capture = {};
        const SDL_Rect area{
            0, 0,
            static_cast<int>(static_cast<float>(viewport.max_x - viewport.min_x) * zoom),
            static_cast<int>(static_cast<float>(viewport.max_y - viewport.min_y) * zoom)};
        if (SDL_Surface* read = SDL_RenderReadPixels(renderer_, &area)) {
            if (SDL_Surface* xrgb =
                    SDL_ConvertSurface(read, SDL_PIXELFORMAT_XRGB8888)) {
                capture->width = xrgb->w;
                capture->height = xrgb->h;
                capture->pixels.resize(static_cast<std::size_t>(xrgb->w) *
                                       static_cast<std::size_t>(xrgb->h));
                for (int row = 0; row < xrgb->h; ++row) {
                    const auto* source = reinterpret_cast<const std::uint32_t*>(
                        static_cast<const std::uint8_t*>(xrgb->pixels) +
                        static_cast<std::ptrdiff_t>(row) * xrgb->pitch);
                    for (int column = 0; column < xrgb->w; ++column) {
                        capture->pixels[static_cast<std::size_t>(row) * xrgb->w +
                                        column] = source[column] & 0x00ffffffu;
                    }
                }
                SDL_DestroySurface(xrgb);
            }
            SDL_DestroySurface(read);
        }
    }

    SDL_RenderPresent(renderer_);
    // SDL queues events for the window it wraps; MFC is the one handling
    // them, so SDL's copies are dropped.
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    evict_to_budget();
}

} // namespace creatures1::platform
