#pragma once
// Everything the two backends share: ids, clipping, batching, hazards between draws and updates. A backend supplies
// images, streaming memory and the execution of a Pass.
#include <chrono>
#include <array>
#include <cstddef>
#include <optional>
#include "renderer/canvas.h"

namespace pc2::render {
// Per-instance vertex data; must match shaders/sprite.vert.
struct Instance {
    float rect[4];   // target pixels, whole numbers: x0, y0, x1, y1
    float map[4];    // texel = map.xy + target pixel centre * map.zw
    float bounds[4]; // texels that may be read
    uint32_t tint;
    uint32_t mode;   // slot:4 kind:3 blend:2 stream format:2 unused:1 last mip level:4
    uint32_t extent[2]; // image width, height; or stream word offset, words per row
};
static_assert(sizeof(Instance) == 64);

enum class Kind : uint32_t { Solid, Nearest, Linear, Area, Stream, StreamSmooth };

constexpr uint32_t kImageSlots = 15; // plus the pixel stream: 16 units, the minimum both APIs guarantee
constexpr size_t kChunkBytes = 4u << 20; // larger pictures are sent in pieces of this size
constexpr uint64_t kIdleFrames = 300;    // what a rare large update needed is given back after so many frames without use

struct Image {
    virtual ~Image() = default;
    int w = 0, h = 0, levels = 1;
    std::optional<BlockFormat> blocks;      // compressed; never updated
    int scale = 1;                          // layers: pixels per guest pixel
    PixelFormat format = PixelFormat::RGBA8; // what update_texture() is given; storage is always premultiplied
    bool defined = false;                   // has contents (or a pending clear)
    bool stale_mips = false;
    uint64_t pass = 0, batch = 0;           // last pass / batch that reads it
    uint32_t slot = 0;                      // in that batch
};

enum class Use { Texture, Grey, Bc7, Bc1, Target };
constexpr std::optional<BlockFormat> blocks_of(Use u) { return u == Use::Bc7 ? std::optional(BlockFormat::Bc7) : u == Use::Bc1 ? std::optional(BlockFormat::Bc1) : std::nullopt; }

struct Stream { std::byte* data = nullptr; uint32_t buffer = 0, offset = 0; }; // buffer 0 = allocation failed

struct Batch {
    uint32_t first = 0, count = 0;
    uint32_t stream = 0; // Stream::buffer read by its instances, 0 = none
    uint32_t image_count = 0;
    std::array<Image*, kImageSlots> images;
};

struct Pass {
    Image* target = nullptr; // null = the window
    int w = 0, h = 0;
    bool clear = false;      // to opaque black
    std::vector<Instance> instances;
    std::vector<Batch> batches;
};

struct Span { int x0, y0, x1, y1; }; // half-open pixel box

template <class T> class Pool { // ids carry a generation so that a stale id finds nothing
public:
    uint32_t add(std::unique_ptr<T> item) {
        uint32_t index;
        if (free_.empty()) { index = uint32_t(entries_.size()); entries_.emplace_back(); }
        else { index = free_.back(); free_.pop_back(); }
        entries_[index].item = std::move(item);
        return entries_[index].generation << 20 | (index + 1);
    }
    T* find(uint32_t id) const {
        const uint32_t index = (id & 0xfffff) - 1;
        return index < entries_.size() && entries_[index].generation == id >> 20 ? entries_[index].item.get() : nullptr;
    }
    std::unique_ptr<T> take(uint32_t id) {
        if (!find(id)) return nullptr;
        Entry& e = entries_[(id & 0xfffff) - 1];
        e.generation = (e.generation + 1) & 0xfff;
        free_.push_back((id & 0xfffff) - 1);
        return std::move(e.item);
    }
    template <class F> void drain(F&& f) {
        for (Entry& e : entries_) if (e.item) f(std::move(e.item));
        entries_.clear();
        free_.clear();
    }
private:
    struct Entry { std::unique_ptr<T> item; uint32_t generation = 0; };
    std::vector<Entry> entries_;
    std::vector<uint32_t> free_;
};

class CanvasCore : public Canvas {
public:
    TextureId create_texture(int w, int h, PixelFormat, bool mipmaps) final;
    void update_texture(TextureId, Rect, const void* pixels, size_t stride) final;
    void destroy_texture(TextureId) final;
    TextureId create_compressed_texture(int w, int h, BlockFormat, std::span<const std::byte> levels) final;
    bool takes_blocks(BlockFormat f) const final { return takes_[size_t(f)]; }
    LayerId create_layer(int guest_w, int guest_h, int scale) final;
    void destroy_layer(LayerId) final;
    void upload_layer(LayerId, Rect, const void* pixels, size_t stride, PixelFormat, bool smooth) final;
    void copy_layer(LayerId dst, int dx, int dy, LayerId src, Rect src_rect) final;
    void draw(LayerId dst, std::span<const SpriteDraw>) final;
    void present(std::span<const PresentQuad>) final;
    std::vector<uint32_t> read_window(int& w, int& h) final;
    std::vector<uint32_t> read_layer(LayerId, int& w, int& h) final;
    RendererStats stats() const final { return stats_; }
    bool lost() const final { return lost_; }

protected:
    // Returns null when the image does not fit the device or its memory.
    virtual std::unique_ptr<Image> make_image(int w, int h, int levels, Use) = 0;
    virtual void release_image(std::unique_ptr<Image>) = 0; // after the GPU is done with it
    virtual Stream stream(size_t bytes) = 0;                // write-only memory, valid until the frame is submitted
    virtual void copy_to_image(Image&, int level, Rect, const Stream&) = 0; // rows without gaps; compressed images: whole blocks
    virtual void clear_image(Image&) = 0;                   // to transparent black
    virtual void build_mips(Image&) = 0;
    virtual void render(const Pass&) = 0;                   // into pass.target
    virtual void submit() = 0;                              // ends the frame without presenting
    virtual bool begin_present(int& w, int& h) = 0;         // false: nothing can be shown now
    virtual void end_present(const Pass&) = 0;              // renders to the window, submits and swaps
    virtual bool read_image(Image&, uint32_t* rgba) = 0;
    virtual void window_size(int& w, int& h) const = 0;

    void drop_images(); // a backend's destructor calls this while its device still exists

    RendererStats stats_;
    struct ScreenWait { // around a call that may wait for the screen
        explicit ScreenWait(RendererStats& s) : stats(s) {}
        ~ScreenWait() { stats.waited_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begins).count(); }
        RendererStats& stats;
        const std::chrono::steady_clock::time_point begins = std::chrono::steady_clock::now();
    };
    RendererStats frame_;       // counters of the frame being recorded
    size_t streamed_ = 0;       // bytes of streaming memory used by it
    bool lost_ = false;
    bool takes_[2] = {};        // the device samples it, by BlockFormat

private:
    void begin(Image& target);
    void flush();
    void limit_stream();
    template <class F> bool send(Image&, int level, Rect, int row_height, size_t row_bytes, F fill);
    void prepare_source(Image&);
    void quad(Image* image, const Stream* pixels, uint32_t row_words, RectF source, RectF dest, Span clip,
              uint32_t tint, Blend, Kind, PixelFormat = PixelFormat::RGB565);
    void window_quads(std::span<const PresentQuad>);
    void end_frame();

    Pool<Image> textures_, layers_;
    std::unique_ptr<Image> scratch_; // for copies within one layer
    uint64_t scratch_idle_ = 0;      // frames since the last one
    Pass pass_;
    uint64_t pass_serial_ = 1, batch_serial_ = 0;
    std::vector<PresentQuad> last_present_;
    int window_w_ = 0, window_h_ = 0;
};

// Expands to premultiplied RGBA8, packed rows.
void convert_pixels(PixelFormat, const void* src, size_t stride, int w, int h, uint32_t* dst);
constexpr int bytes_per_pixel(PixelFormat f) { return f == PixelFormat::Grey8 ? 1 : f == PixelFormat::RGB565 || f == PixelFormat::XRGB1555 ? 2 : 4; }

// The window must have been created for the API in question.
std::unique_ptr<Canvas> make_vulkan_canvas(SDL_Window*, bool vsync, bool allow_software, std::string& error);
std::unique_ptr<Canvas> make_opengl_canvas(SDL_Window*, bool vsync, std::string& error);
} // namespace pc2::render
