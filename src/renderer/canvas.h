#pragma once
// Backend-neutral 2D canvas implemented by the Vulkan and OpenGL renderers.
//
// The guest game composes 16-bit surfaces in software. The host mirrors every guest surface that reaches
// the screen as a GPU "layer" of guest-size x scale pixels, so original pixels and higher-resolution
// replacement art can be composited in the game's own drawing order. All methods run on the main thread.
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>
#include "core/block_format.h"
#include "core/config.h"

struct SDL_Window;

namespace pc2 {
using TextureId = uint32_t; // 0 = none
using LayerId = uint32_t;   // 0 = none

struct Rect { int x = 0, y = 0, w = 0, h = 0; };
struct RectF { float x = 0, y = 0, w = 0, h = 0; };

// Values are display-referred and never converted: blending happens on them directly, as the game's own blitter does.
// 16-bit channels widen to round(v * 255 / max). Textures take straight alpha and are stored premultiplied, so filtered
// sprite edges carry no colour from transparent texels.
enum class PixelFormat { RGB565, XRGB1555, BGRA8, RGBA8, Grey8 /* textures only, always opaque; a byte on the card, too, where the others take four */ };
// s = texel * tint, a = its alpha, d = destination. Layers always stay opaque.
//   Opaque    s over black, alpha ignored (upload images without an alpha channel with alpha 255)
//   Alpha     s * a + d * (1 - a)
//   Additive  s * a + d
//   Multiply  d * (s * a + 1 - a)
enum class Blend { Opaque, Alpha /* straight alpha */, Additive, Multiply };

struct SpriteDraw {
    TextureId texture = 0;   // 0 draws a solid colour
    RectF source;            // texels; negative w/h mirrors. Filtering never reads outside it
    RectF dest;              // guest pixels; may be fractional. Covers the layer pixels whose centres are inside
    Rect clip;               // guest pixels; w == 0 means no clip
    uint32_t color = 0xffffffff; // RGBA8 little-endian tint, multiplied with the texel
    Blend blend = Blend::Alpha;
    bool linear = true;      // trilinear when the texture has mipmaps; false = nearest texel
};

struct PresentQuad {         // one piece of the final picture, in window pixels
    LayerId layer = 0;       // exactly one of layer/texture is set
    TextureId texture = 0;
    RectF source;            // guest pixels for layers, texels for textures
    RectF dest;              // window pixels, origin top left
    // Nearest: point sampling. Smooth: exact pixel coverage, which is sharp bilinear when enlarging and a box filter
    // when reducing. Integer: largest whole multiple of the source that fits dest, centred (see present_rect).
    Filter filter = Filter::Smooth;
    Blend blend = Blend::Opaque;
};

// Where the quad really ends up in the window: dest, except for Filter::Integer. Map the mouse through this.
RectF present_rect(const PresentQuad&);

struct RendererStats {
    std::string backend, device;
    double gpu_ms = 0;           // latest finished frame, between two present() calls
    double waited_ms = 0;        // in the last present(), for the screen
    uint64_t uploaded_bytes = 0; // pixel data of the last frame
    uint32_t draws = 0;          // draw calls of the last frame
    uint64_t texture_bytes = 0;  // all images now alive
    uint64_t memory_bytes = 0;   // of the card; 0 = unknown
    uint32_t largest_texture = 0; // side in pixels; 0 = unknown
    uint32_t api_errors = 0;     // Vulkan validation or OpenGL debug errors (PC2_VK_VALIDATION=1, PC2_GL_DEBUG=1)
};

class Canvas {
public:
    virtual ~Canvas() = default;
    virtual TextureId create_texture(int w, int h, PixelFormat, bool mipmaps) = 0;
    virtual void update_texture(TextureId, Rect, const void* pixels, size_t stride) = 0; // parts never written are transparent
    virtual void destroy_texture(TextureId) = 0;
    // A finished picture in blocks, a quarter (BC7) or an eighth (BC1) of the size of RGBA8: all mipmap levels from the full size down to 1x1 one after the
    // other without gaps, each level (w + 3) / 4 * ((h + 3) / 4) blocks. It cannot be updated. 0 = the card has no room or does not know the format.
    virtual TextureId create_compressed_texture(int /*w*/, int /*h*/, BlockFormat, std::span<const std::byte> /*levels*/) { return 0; }
    virtual bool takes_blocks(BlockFormat) const { return false; }

    virtual LayerId create_layer(int guest_w, int guest_h, int scale) = 0; // cleared to opaque black
    virtual void destroy_layer(LayerId) = 0;
    // Replaces guest pixels (alpha ignored); expanded to the layer's scale with point sampling, or with a ringing-free
    // bicubic filter when smooth is set. The filter sees only this rectangle, so upload connected areas in one piece.
    virtual void upload_layer(LayerId, Rect, const void* pixels, size_t stride, PixelFormat, bool smooth) = 0;
    virtual void copy_layer(LayerId dst, int dx, int dy, LayerId src, Rect src_rect) = 0; // dst may equal src
    virtual void draw(LayerId dst, std::span<const SpriteDraw>) = 0;

    // Clears to black, draws in order, swaps. Vsync paces only a visible window: hidden, minimised or covered, this may
    // return at once or take up to 0.1 s, so limit the frame rate yourself as well.
    virtual void present(std::span<const PresentQuad>) = 0;
    virtual void resize() = 0;                               // window pixel size changed (also noticed by present)
    virtual void set_vsync(bool) = 0;
    // RGBA8 of the last present. The quads are composed again, so call it before drawing the next frame.
    virtual std::vector<uint32_t> read_window(int& w, int& h) = 0;
    virtual std::vector<uint32_t> read_layer(LayerId, int& w, int& h) = 0;       // RGBA8 at layer resolution
    virtual RendererStats stats() const = 0;
    // The GPU device is gone. Every call is now a no-op: destroy the canvas, create a new one and upload again.
    virtual bool lost() const = 0;
};

// SDL window flags the backend needs, then construction. Auto tries Vulkan and falls back to OpenGL; the
// caller must recreate the window when a backend with other flags is tried, so use create_window_and_canvas.
struct WindowRequest { std::string title; int w = 1280, h = 720; WindowMode mode = WindowMode::Windowed; int display = 0; bool vsync = true; bool hidden = false; };
struct WindowCanvas {
    SDL_Window* window = nullptr; // owned by the caller; destroy the canvas first
    std::unique_ptr<Canvas> canvas;
    std::string error;            // null canvas: why nothing works. With a canvas: why Auto did not use Vulkan, or empty
};
WindowCanvas create_window_and_canvas(const WindowRequest&, Backend);
// Borderless covers the display at desktop resolution; Fullscreen asks for exclusive use of the desktop mode.
void set_window_mode(SDL_Window*, WindowMode, int display);
} // namespace pc2
