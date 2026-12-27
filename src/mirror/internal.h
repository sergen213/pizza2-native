#pragma once
// Shared by the recorder (guest threads), the replay (worker thread) and the player (main thread).
#include <array>
#include <condition_variable>
#include <mutex>
#include <span>
#include "mirror/art.h"
#include "mirror/mirror.h"

namespace pc2::mirror {
struct Box { // half-open
    int l = 0, t = 0, r = 0, b = 0;
    int w() const { return r - l; }
    int h() const { return b - t; }
    bool empty() const { return r <= l || b <= t; }
    Box operator&(const Box& o) const { return {std::max(l, o.l), std::max(t, o.t), std::min(r, o.r), std::min(b, o.b)}; }
    Box moved(int dx, int dy) const { return {l + dx, t + dy, r + dx, b + dy}; }
    bool contains(const Box& o) const { return o.l >= l && o.t >= t && o.r <= r && o.b <= b; }
    Rect rect() const { return {l, t, w(), h()}; }
};

// Pixels copied out of guest memory. Filled by the recorder, decoded once by the replay.
struct Image {
    int w = 0, h = 0;
    uint8_t flags = 0, bpp = 0;                 // formats::PixelFlags
    bool glyph = false;                         // bytes are .fnt data
    bool sprite = false;                        // drawn by 0x53a780, not as a picture
    bool passing = false;                       // made for one frame: the outline of somebody behind a building
    uint16_t key = 0;
    uint32_t guest = 0;                         // where the pixels were, for diagnostics and re-reading
    std::vector<uint8_t> bytes;
    bool palette_565 = false;
    std::array<uint16_t, 256> palette{};
    std::vector<uint8_t> bgr;                   // the palette before a runtime recolouring, 256 triples
    int recolour = -1;                          // 0x48ce70 variant
    std::shared_ptr<Image> upright;             // the image this is a rotated copy of

    // Replay only.
    bool decoded = false, opaque = false;
    uint64_t hash = 0;                          // content hash, 0 = malformed
    uint64_t plain_hash = 0;                    // the same before recolouring
    uint64_t texture = 0;                       // texture cache key
    std::vector<uint16_t> px;                   // 565; pixels with 0 < level < 15 stay 555
    std::vector<uint8_t> level;                 // 0..15, empty when all pixels are opaque
};
using ImagePtr = std::shared_ptr<Image>;

struct Pixels { int w = 0, h = 0; std::vector<uint16_t> px; uint64_t texture = 0; };

struct Cmd {
    enum Op : uint8_t {
        Draw,       // image at x, y
        Glyph,      // coverage image at x, y in color (565) / tint (555)
        Fill,       // clip = color
        Patch,      // pixels at x, y; pixels equal to key are transparent when key >= 0
        Surface,    // surface `source` at x, y; color key in key (-1 = none); pixels = guest result when it is live
        Base,       // the destination's whole content is `pixels`, or color when null
        Capture,    // the destination becomes a copy of the w x h pixels at x, y of surface `source`
        Drop,       // the destination's memory is gone or unknown
        Cursor, CursorOff, // sprite cursor above the frame
        // Iso view only.
        Ground,     // city picture, view origin at x, y of it
        Marker,     // person placeholder: colour 0xffff where the image is
        Reveal,     // the image where the placeholder is still visible
    };
    Op op = Draw;
    uint32_t target = 0;                        // guest address of the destination's first pixel
    uint32_t source = 0;
    int x = 0, y = 0, w = 0, h = 0;
    int32_t key = -1;
    uint16_t color = 0, tint = 0;
    Box clip;
    ImagePtr image;
    std::shared_ptr<Pixels> pixels;
};

struct GroundUpdate {
    uint32_t picture = 0;                       // guest address of its pixels
    bool drop = false;                          // the picture was destroyed
    std::shared_ptr<Image> base;                // set once: the picture as shipped
    int x = 0, y = 0, w = 0, h = 0;             // baked area
    std::vector<uint8_t> index, shade;          // new pixels; shade 255 = unshaded
    std::shared_ptr<std::array<uint16_t, 256>> palette;
};

struct UiBatch {
    uint32_t frame = 0;
    int w = 0, h = 0;
    std::vector<Cmd> cmds;
    std::vector<uint16_t> picture;
    game::View view{};
    uint32_t redrawn = 0;                       // the last request_full_redraw() that was carried out
};
struct IsoBatch {
    uint32_t canvas = 0;                        // the 16-bit sprite it is composed into
    bool opens = false;                         // it is the first picture there: another view has opened
    int64_t began = 0;                          // game::town_drawing_began
    int zoom = 0, w = 0, h = 0;                 // screen pixels; draws are in buffer pixels, w << zoom
    std::vector<Cmd> cmds;
    std::vector<GroundUpdate> ground;
    std::vector<uint16_t> color;                // guest buffer sampled where the game samples it
    std::vector<uint8_t> light;
};

// ---- raster.cpp: the game's blitters at original size ----------------------------------------------
void decode(Image&);                            // fills px, level, hash; releases bytes
struct View { uint16_t* px; int w, h, pitch; };
void draw_image(const View&, const Image&, int x, int y, Box clip);
void draw_glyph(const View&, const Image&, int x, int y, Box clip, uint16_t color, uint16_t tint);
void draw_fill(const View&, Box, uint16_t color);
void draw_pixels(const View&, const uint16_t* px, int w, int h, int pitch, int x, int y, Box clip, int key);
// Iso view with every 1 << zoom-th pixel. mode: Draw, Marker or Reveal.
void draw_iso(const View&, const Image&, int x, int y, int zoom, Cmd::Op mode);
std::vector<Box> differences(const View& a, const uint16_t* b, int b_pitch, Box ignore); // 16-pixel tiles, merged
uint32_t rgba_565(uint16_t);

// ---- recorder.cpp ----------------------------------------------------------------------------------
void request_full_redraw();                     // any thread; the game redraws its whole screen once
uint32_t full_redraws();                        // how many were requested
void distrust(uint32_t guest_pixels);           // any thread; the next use reads the pixels again

// ---- replay.cpp ------------------------------------------------------------------------------------
using Handle = uint32_t;                        // textures and layers as the replay numbers them
struct GpuOp {
    enum Kind : uint8_t { CreateTexture, UpdateTexture, DestroyTexture, CreateLayer, DestroyLayer, Upload, Copy, Draw, Show } kind;
    Handle a = 0, b = 0;                        // Copy: a = destination, b = source
    Rect rect;                                  // CreateTexture/CreateLayer: w, h; Copy: source rectangle
    int x = 0, y = 0;                           // Copy: destination
    uint32_t first = 0, count = 0;              // Draw: range of Batch::sprites, texture fields hold handles
    PixelFormat format = PixelFormat::RGB565;
    size_t blocks = 0;                          // CreateTexture: data is this many bytes of blocks with all levels instead of pixels
    BlockFormat block_format = BlockFormat::Bc7;
    bool flag = false;                          // mipmaps, or smooth upload
    std::shared_ptr<const void> data; size_t stride = 0; // stride in bytes
};
struct Side { Handle texture = 0; RectF source, dest; };
struct Batch {
    bool reset = false;                         // everything created earlier is void
    bool new_layers = false;                    // all earlier layers are, the textures stay
    int64_t town_began = 0;                     // when the game began to draw its town or restaurant, if that is new; steady clock, ns
    int64_t ready = 0;                          // when this batch was complete
    std::vector<GpuOp> ops;
    std::vector<SpriteDraw> sprites;
    // State after a Show.
    bool shown = false;
    Handle screen = 0, cursor = 0;
    RectF cursor_source, cursor_dest;
    int w = 0, h = 0;
    game::View view;
    std::vector<Side> sides;
    int split = 0;                              // > 0: show the menu split, with these pieces
    bool live = false;
    std::vector<Side> scene, overlay;
    size_t loaded = 0;                          // bytes of art in it
};

bool start_replay(const Options&);
void replace_image(uint64_t hash, std::string file); // any thread; art for an image the index does not name
void submit(UiBatch&&);
void submit(IsoBatch&&);
bool replay_alive();
constexpr size_t kTextureBudget = (size_t(4) << 30) / 3; // bytes of cached textures with their mipmaps before the oldest are dropped, when the size of the card is unknown
struct Card {                                   // what the canvas takes
    bool blocks[2] = {};                        // by BlockFormat
    int side = 16384;                           // of the largest texture; every card with BC7 takes this
    bool takes(BlockFormat f) const { return blocks[size_t(f)]; }
};
// Main thread: a player starts with an empty canvas. ahead: art is loaded before it is needed.
void attach(int scale, bool wide_menu = false, size_t budget = kTextureBudget, bool ahead = true, Card = {});
void detach();
std::vector<Batch> take_batches();
Stats replay_stats();
void add_record_time(double ms, uint64_t draws, uint64_t uploads);
std::vector<uint16_t> take_buffer(size_t pixels); // recycled frame pictures
} // namespace pc2::mirror
