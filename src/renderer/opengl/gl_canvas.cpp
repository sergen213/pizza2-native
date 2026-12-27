#define GL_GLEXT_PROTOTYPES // declarations only, for decltype; every call goes through Api
#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include "core/log.h"
#include "renderer/canvas_core.h"

namespace pc2::render {
namespace {
using log::Cat;

constexpr const char* kVertexSource =
    #include "sprite.vert.glsl.inc"
    ;
constexpr const char* kFragmentSource =
    #include "sprite.frag.glsl.inc"
    ;

constexpr GLenum gl_format(BlockFormat f) { return f == BlockFormat::Bc1 ? GL_COMPRESSED_RGB_S3TC_DXT1_EXT : GL_COMPRESSED_RGBA_BPTC_UNORM; }

constexpr int kSlots = 3; // frames whose streaming memory may still be read
constexpr int kStreamUnit = int(kImageSlots);

#define CORE_FUNCTIONS(X) \
    X(GetString) X(GetIntegerv) X(GetStringi) X(Enable) X(Disable) X(BlendFuncSeparate) X(Viewport) X(ClearColor) X(Clear) \
    X(GenTextures) X(DeleteTextures) X(BindTexture) X(ActiveTexture) X(TexImage2D) X(TexSubImage2D) X(TexParameteri) \
    X(GenerateMipmap) X(PixelStorei) X(ReadPixels) X(TexBuffer) X(GetError) \
    X(GenBuffers) X(DeleteBuffers) X(BindBuffer) X(BufferData) X(BufferSubData) X(MapBufferRange) \
    X(GenFramebuffers) X(DeleteFramebuffers) X(BindFramebuffer) X(FramebufferTexture2D) X(CheckFramebufferStatus) \
    X(CreateShader) X(ShaderSource) X(CompileShader) X(GetShaderiv) X(GetShaderInfoLog) X(DeleteShader) \
    X(CreateProgram) X(AttachShader) X(LinkProgram) X(GetProgramiv) X(GetProgramInfoLog) X(DeleteProgram) X(UseProgram) \
    X(GetUniformLocation) X(Uniform1i) X(Uniform2f) \
    X(GenVertexArrays) X(DeleteVertexArrays) X(BindVertexArray) X(EnableVertexAttribArray) X(VertexAttribPointer) \
    X(VertexAttribIPointer) X(VertexAttribDivisor) X(DrawArraysInstanced) \
    X(FenceSync) X(ClientWaitSync) X(DeleteSync) X(GenQueries) X(DeleteQueries) X(BeginQuery) X(EndQuery) \
    X(GetQueryObjectuiv) X(GetQueryObjectui64v)
#define OPTIONAL_FUNCTIONS(X) X(BufferStorage) X(DebugMessageCallback) X(GetGraphicsResetStatus) X(TexStorage2D) X(CompressedTexSubImage2D)

struct Api {
#define X(n) decltype(&::gl##n) n = nullptr;
    CORE_FUNCTIONS(X) OPTIONAL_FUNCTIONS(X)
#undef X
    const char* load() { // returns the first missing function
#define X(n) if (!(n = reinterpret_cast<decltype(n)>(SDL_GL_GetProcAddress("gl" #n)))) return "gl" #n;
        CORE_FUNCTIONS(X)
#undef X
        return nullptr;
    }
    template <class F> static void optional(F& f, bool available, const char* name) {
        f = available ? reinterpret_cast<F>(SDL_GL_GetProcAddress(name)) : nullptr;
    }
};

struct GlImage final : Image {
    GLuint texture = 0, framebuffer = 0;
    uint64_t bytes = 0;
};

struct Chunk {
    GLuint buffer = 0, view = 0; // view: the same memory as a texture of 32-bit words
    std::byte* data = nullptr;   // persistent mapping, or host memory that is sent before use
    size_t size = 0, used = 0, sent = 0; // size 0: given back, the entry is free
    uint64_t frame = 0;          // the last one that needed it
};

class GlCanvas final : public CanvasCore {
public:
    explicit GlCanvas(SDL_Window* window) : window_(window) {}
    ~GlCanvas() override;
    bool init(bool vsync, std::string& error);
    void resize() override {} // the default framebuffer follows the window
    void set_vsync(bool on) override {
        activate();
        if (!SDL_GL_SetSwapInterval(on ? 1 : 0)) log::warn(Cat::Renderer, "vsync {} was refused: {}", on, SDL_GetError());
    }

protected:
    std::unique_ptr<Image> make_image(int w, int h, int levels, Use) override;
    void release_image(std::unique_ptr<Image>) override;
    Stream stream(size_t bytes) override;
    void copy_to_image(Image&, int level, Rect, const Stream&) override;
    void clear_image(Image&) override;
    void build_mips(Image&) override;
    void render(const Pass&) override;
    void submit() override;
    bool begin_present(int& w, int& h) override;
    void end_present(const Pass&) override;
    bool read_image(Image&, uint32_t* rgba) override;
    void window_size(int& w, int& h) const override { SDL_GetWindowSizeInPixels(window_, &w, &h); }

private:
    struct Slot {
        GLsync done = nullptr;
        GLuint query = 0;
        bool timed = false;
        std::vector<uint32_t> chunks;
    };
    // Other code in the process may have made its own context current.
    void activate() const { if (SDL_GL_GetCurrentContext() != context_) SDL_GL_MakeCurrent(window_, context_); }
    bool build_program(std::string& error);
    bool start();
    void send(Chunk&);
    void destroy(Chunk&);
    void draw_pass(const Pass&, GLuint framebuffer, bool bottom_up);
    bool still_there();
    static void GLAPIENTRY on_message(GLenum, GLenum type, GLuint, GLenum, GLsizei, const GLchar* text, const void* user);

    SDL_Window* window_;
    SDL_GLContext context_ = nullptr;
    Api gl_;
    GLuint program_ = 0, vao_ = 0, scratch_framebuffer_ = 0;
    GLint pixel_to_ndc_ = -1;
    GLint max_size_ = 0, max_words_ = 0;
    Slot slots_[kSlots];
    int slot_index_ = 0;
    uint64_t frame_ = 0;
    bool recording_ = false;
    std::vector<Chunk> chunks_;
    std::vector<uint32_t> free_chunks_;
};

void GLAPIENTRY GlCanvas::on_message(GLenum, GLenum type, GLuint, GLenum severity, GLsizei, const GLchar* text, const void* user) {
    if (type == GL_DEBUG_TYPE_ERROR) ++const_cast<GlCanvas*>(static_cast<const GlCanvas*>(user))->stats_.api_errors;
    if (type == GL_DEBUG_TYPE_ERROR) log::write(log::Level::Error, Cat::Renderer, text);
    else if (severity != GL_DEBUG_SEVERITY_NOTIFICATION) log::write(log::Level::Debug, Cat::Renderer, text);
}

bool GlCanvas::init(bool vsync, std::string& error) {
    context_ = SDL_GL_CreateContext(window_);
    if (!context_) { error = SDL_GetError(); return false; }
    if (const char* missing = gl_.load()) { error = std::format("the OpenGL driver lacks {}", missing); return false; }
    GLint major = 0, minor = 0, count = 0;
    gl_.GetIntegerv(GL_MAJOR_VERSION, &major);
    gl_.GetIntegerv(GL_MINOR_VERSION, &minor);
    if (major * 10 + minor < 33) { error = std::format("OpenGL {}.{} is older than 3.3", major, minor); return false; }
    bool storage = major * 10 + minor >= 44, debug = major * 10 + minor >= 43, robust = major * 10 + minor >= 45;
    bool bptc = major * 10 + minor >= 42, texture_storage = bptc, s3tc = false;
    gl_.GetIntegerv(GL_NUM_EXTENSIONS, &count);
    for (GLint i = 0; i < count; ++i) {
        const auto* name = reinterpret_cast<const char*>(gl_.GetStringi(GL_EXTENSIONS, GLuint(i)));
        storage |= !std::strcmp(name, "GL_ARB_buffer_storage");
        debug |= !std::strcmp(name, "GL_KHR_debug");
        robust |= !std::strcmp(name, "GL_KHR_robustness");
        bptc |= !std::strcmp(name, "GL_ARB_texture_compression_bptc");
        s3tc |= !std::strcmp(name, "GL_EXT_texture_compression_s3tc") || !std::strcmp(name, "GL_EXT_texture_compression_dxt1");
        texture_storage |= !std::strcmp(name, "GL_ARB_texture_storage");
    }
    if (const char* off = std::getenv("PC2_GL_NO_PERSISTENT"); off && *off == '1') storage = false;
    Api::optional(gl_.BufferStorage, storage, "glBufferStorage");
    Api::optional(gl_.DebugMessageCallback, debug, "glDebugMessageCallback");
    Api::optional(gl_.GetGraphicsResetStatus, robust, "glGetGraphicsResetStatus");
    Api::optional(gl_.TexStorage2D, texture_storage, "glTexStorage2D");
    Api::optional(gl_.CompressedTexSubImage2D, texture_storage, "glCompressedTexSubImage2D");
    const bool blocks = gl_.TexStorage2D && gl_.CompressedTexSubImage2D;
    takes_[size_t(BlockFormat::Bc7)] = blocks && bptc;
    takes_[size_t(BlockFormat::Bc1)] = blocks && s3tc;
    if (const char* wanted = std::getenv("PC2_GL_DEBUG"); wanted && *wanted == '1' && gl_.DebugMessageCallback) {
        gl_.Enable(GL_DEBUG_OUTPUT);
        gl_.Enable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
        gl_.DebugMessageCallback(on_message, this);
    }
    gl_.GetIntegerv(GL_MAX_TEXTURE_SIZE, &max_size_);
    stats_.largest_texture = uint32_t(max_size_);
    gl_.GetIntegerv(GL_MAX_TEXTURE_BUFFER_SIZE, &max_words_);
    if (size_t(max_words_) < kChunkBytes / 4) { error = "the OpenGL driver's buffer textures are too small"; return false; }
    if (!build_program(error)) return false;

    gl_.GenVertexArrays(1, &vao_);
    gl_.BindVertexArray(vao_);
    for (GLuint a = 0; a < 5; ++a) {
        gl_.EnableVertexAttribArray(a);
        gl_.VertexAttribDivisor(a, 1);
    }
    gl_.GenFramebuffers(1, &scratch_framebuffer_);
    for (Slot& s : slots_) gl_.GenQueries(1, &s.query);
    gl_.Disable(GL_DITHER);
    gl_.Disable(GL_DEPTH_TEST);
    gl_.Disable(GL_CULL_FACE);
    gl_.Disable(GL_FRAMEBUFFER_SRGB);
    gl_.Enable(GL_BLEND);
    gl_.BlendFuncSeparate(GL_ONE, GL_SRC1_COLOR, GL_ZERO, GL_ONE);
    gl_.ClearColor(0, 0, 0, 1);
    set_vsync(vsync);
    stats_.backend = "opengl";
    stats_.device = std::format("{}, {}", reinterpret_cast<const char*>(gl_.GetString(GL_RENDERER)),
                                reinterpret_cast<const char*>(gl_.GetString(GL_VERSION)));
    return true;
}

bool GlCanvas::build_program(std::string& error) {
    char text[2048] = "";
    GLint ok = 0;
    program_ = gl_.CreateProgram();
    for (const auto& [stage, source] : {std::pair{GLenum(GL_VERTEX_SHADER), kVertexSource}, {GLenum(GL_FRAGMENT_SHADER), kFragmentSource}}) {
        const GLuint shader = gl_.CreateShader(stage);
        gl_.ShaderSource(shader, 1, &source, nullptr);
        gl_.CompileShader(shader);
        gl_.GetShaderiv(shader, GL_COMPILE_STATUS, &ok);
        if (!ok) gl_.GetShaderInfoLog(shader, sizeof text, nullptr, text);
        gl_.AttachShader(program_, shader);
        gl_.DeleteShader(shader);
        if (!ok) { error = std::format("the OpenGL driver refused a shader: {}", text); return false; }
    }
    gl_.LinkProgram(program_);
    gl_.GetProgramiv(program_, GL_LINK_STATUS, &ok);
    if (!ok) {
        gl_.GetProgramInfoLog(program_, sizeof text, nullptr, text);
        error = std::format("the OpenGL driver refused the shader program: {}", text);
        return false;
    }
    gl_.UseProgram(program_);
    pixel_to_ndc_ = gl_.GetUniformLocation(program_, "pixel_to_ndc");
    for (int i = 0; i < int(kImageSlots); ++i) gl_.Uniform1i(gl_.GetUniformLocation(program_, std::format("images[{}]", i).c_str()), i);
    gl_.Uniform1i(gl_.GetUniformLocation(program_, "pixels"), kStreamUnit);
    return true;
}

GlCanvas::~GlCanvas() {
    if (!context_) return;
    activate();
    if (vao_) { // otherwise init() failed before anything but the program was created
        drop_images();
        for (Slot& s : slots_) {
            if (s.done) gl_.DeleteSync(s.done);
            gl_.DeleteQueries(1, &s.query);
        }
        for (Chunk& c : chunks_) if (c.size) destroy(c);
        gl_.DeleteFramebuffers(1, &scratch_framebuffer_);
        gl_.DeleteVertexArrays(1, &vao_);
    }
    if (program_) gl_.DeleteProgram(program_);
    SDL_GL_DestroyContext(context_);
}

// ---------------------------------------------------------------------------------------------------- images and memory

std::unique_ptr<Image> GlCanvas::make_image(int w, int h, int levels, Use use) {
    if (std::max(w, h) > max_size_) {
        log::error(Cat::Renderer, "an image of {}x{} exceeds the limit of {}", w, h, max_size_);
        return nullptr;
    }
    activate();
    auto i = std::make_unique<GlImage>();
    i->w = w;
    i->h = h;
    i->levels = levels;
    while (gl_.GetError() != GL_NO_ERROR) {}
    gl_.GenTextures(1, &i->texture);
    gl_.ActiveTexture(GL_TEXTURE0);
    gl_.BindTexture(GL_TEXTURE_2D, i->texture);
    gl_.BindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    const auto blocks = blocks_of(use);
    const bool grey = use == Use::Grey;
    if (blocks) gl_.TexStorage2D(GL_TEXTURE_2D, levels, gl_format(*blocks), w, h);
    for (int level = 0; level < levels; ++level) {
        const int lw = std::max(w >> level, 1), lh = std::max(h >> level, 1);
        if (!blocks) gl_.TexImage2D(GL_TEXTURE_2D, level, grey ? GL_R8 : GL_RGBA8, lw, lh, 0, grey ? GL_RED : GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        i->bytes += blocks ? (uint64_t(lw) + 3) / 4 * ((uint64_t(lh) + 3) / 4) * block_bytes(*blocks) : uint64_t(lw) * uint64_t(lh) * (grey ? 1 : 4);
    }
    if (grey) for (const GLenum to : {GL_TEXTURE_SWIZZLE_G, GL_TEXTURE_SWIZZLE_B}) gl_.TexParameteri(GL_TEXTURE_2D, to, GL_RED);
    if (grey) gl_.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_A, GL_ONE);
    gl_.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, levels - 1);
    gl_.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, levels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    gl_.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl_.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl_.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    bool ok = gl_.GetError() == GL_NO_ERROR;
    if (ok && use == Use::Target) {
        gl_.GenFramebuffers(1, &i->framebuffer);
        gl_.BindFramebuffer(GL_FRAMEBUFFER, i->framebuffer);
        gl_.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, i->texture, 0);
        ok = gl_.CheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    }
    stats_.texture_bytes += i->bytes;
    if (!ok) {
        log::error(Cat::Renderer, "no memory for an image of {}x{}", w, h);
        release_image(std::move(i));
        return nullptr;
    }
    return i;
}

void GlCanvas::release_image(std::unique_ptr<Image> image) { // the driver keeps it alive for queued work
    activate();
    auto& i = static_cast<GlImage&>(*image);
    if (i.framebuffer) gl_.DeleteFramebuffers(1, &i.framebuffer);
    gl_.DeleteTextures(1, &i.texture);
    stats_.texture_bytes -= i.bytes;
}

bool GlCanvas::start() {
    if (lost_) return false;
    activate();
    if (recording_) return true;
    Slot& s = slots_[slot_index_ = (slot_index_ + 1) % kSlots];
    if (s.done) {
        GLenum r = GL_TIMEOUT_EXPIRED;
        for (int second = 0; second < 10 && r == GL_TIMEOUT_EXPIRED; ++second)
            r = gl_.ClientWaitSync(s.done, GL_SYNC_FLUSH_COMMANDS_BIT, 1'000'000'000);
        gl_.DeleteSync(s.done);
        s.done = nullptr;
        if (r == GL_TIMEOUT_EXPIRED || r == GL_WAIT_FAILED) {
            log::error(Cat::Renderer, "the GPU did not finish a frame within 10 s");
            lost_ = true;
            return false;
        }
    }
    if (s.timed) {
        GLuint ready = 0;
        gl_.GetQueryObjectuiv(s.query, GL_QUERY_RESULT_AVAILABLE, &ready);
        GLuint64 ns = 0;
        if (ready) gl_.GetQueryObjectui64v(s.query, GL_QUERY_RESULT, &ns);
        if (ready) stats_.gpu_ms = double(ns) * 1e-6;
    }
    ++frame_;
    for (uint32_t c : s.chunks) {
        chunks_[c].used = chunks_[c].sent = 0;
        chunks_[c].frame = frame_;
        free_chunks_.push_back(c);
    }
    s.chunks.clear();
    std::erase_if(free_chunks_, [this](uint32_t c) {
        if (frame_ - chunks_[c].frame <= kIdleFrames) return false;
        destroy(chunks_[c]);
        return true;
    });
    gl_.BeginQuery(GL_TIME_ELAPSED, s.query);
    s.timed = true;
    recording_ = true;
    return true;
}

void GlCanvas::destroy(Chunk& c) {
    gl_.DeleteTextures(1, &c.view);
    gl_.DeleteBuffers(1, &c.buffer);
    if (!gl_.BufferStorage) delete[] c.data;
    c = {};
}

Stream GlCanvas::stream(size_t bytes) {
    if (!start()) return {};
    Slot& s = slots_[slot_index_];
    if (s.chunks.empty() || chunks_[s.chunks.back()].used + bytes > chunks_[s.chunks.back()].size) {
        // The one used last, so that the others stay idle and can be given back.
        const auto it = std::ranges::find_if(free_chunks_.rbegin(), free_chunks_.rend(), [&](uint32_t c) { return chunks_[c].size >= bytes; });
        if (it != free_chunks_.rend()) {
            s.chunks.push_back(*it);
            free_chunks_.erase(std::next(it).base());
        } else {
            Chunk c;
            c.size = std::max(bytes, kChunkBytes);
            if (c.size / 4 > size_t(max_words_)) { log::error(Cat::Renderer, "an upload of {} bytes is too large", bytes); return {}; }
            gl_.GenBuffers(1, &c.buffer);
            gl_.BindBuffer(GL_TEXTURE_BUFFER, c.buffer);
            if (gl_.BufferStorage) {
                const GLbitfield flags = GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;
                gl_.BufferStorage(GL_TEXTURE_BUFFER, GLsizeiptr(c.size), nullptr, flags);
                c.data = static_cast<std::byte*>(gl_.MapBufferRange(GL_TEXTURE_BUFFER, 0, GLsizeiptr(c.size), flags));
            } else {
                gl_.BufferData(GL_TEXTURE_BUFFER, GLsizeiptr(c.size), nullptr, GL_STREAM_DRAW);
                c.data = new std::byte[c.size];
            }
            if (!c.data) {
                log::error(Cat::Renderer, "no streaming memory");
                gl_.DeleteBuffers(1, &c.buffer);
                return {};
            }
            gl_.GenTextures(1, &c.view);
            gl_.ActiveTexture(GLenum(GL_TEXTURE0 + kStreamUnit));
            gl_.BindTexture(GL_TEXTURE_BUFFER, c.view);
            gl_.TexBuffer(GL_TEXTURE_BUFFER, GL_R32UI, c.buffer);
            const auto entry = std::ranges::find(chunks_, size_t(0), &Chunk::size);
            s.chunks.push_back(uint32_t(entry - chunks_.begin()));
            if (entry == chunks_.end()) chunks_.push_back(c);
            else *entry = c;
        }
    }
    Chunk& c = chunks_[s.chunks.back()];
    const Stream out{c.data + c.used, s.chunks.back() + 1, uint32_t(c.used)};
    c.used = std::min(c.size, (c.used + bytes + 63) & ~size_t(63));
    return out;
}

void GlCanvas::send(Chunk& c) {
    if (gl_.BufferStorage || c.sent == c.used) return;
    gl_.BindBuffer(GL_TEXTURE_BUFFER, c.buffer);
    gl_.BufferSubData(GL_TEXTURE_BUFFER, GLintptr(c.sent), GLsizeiptr(c.used - c.sent), c.data + c.sent);
    c.sent = c.used;
}

void GlCanvas::copy_to_image(Image& image, int level, Rect r, const Stream& s) {
    Chunk& c = chunks_[s.buffer - 1];
    send(c);
    gl_.ActiveTexture(GL_TEXTURE0);
    gl_.BindTexture(GL_TEXTURE_2D, static_cast<GlImage&>(image).texture);
    gl_.BindBuffer(GL_PIXEL_UNPACK_BUFFER, c.buffer);
    const auto* from = reinterpret_cast<const void*>(uintptr_t(s.offset));
    if (image.blocks) gl_.CompressedTexSubImage2D(GL_TEXTURE_2D, level, r.x, r.y, r.w, r.h, gl_format(*image.blocks), (r.w + 3) / 4 * ((r.h + 3) / 4) * GLsizei(block_bytes(*image.blocks)), from);
    else if (image.format == PixelFormat::Grey8) {
        gl_.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
        gl_.TexSubImage2D(GL_TEXTURE_2D, level, r.x, r.y, r.w, r.h, GL_RED, GL_UNSIGNED_BYTE, from);
        gl_.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
    } else gl_.TexSubImage2D(GL_TEXTURE_2D, level, r.x, r.y, r.w, r.h, GL_RGBA, GL_UNSIGNED_BYTE, from);
    gl_.BindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
}

void GlCanvas::clear_image(Image& image) {
    if (!start()) return;
    gl_.BindFramebuffer(GL_FRAMEBUFFER, scratch_framebuffer_);
    gl_.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, static_cast<GlImage&>(image).texture, 0);
    gl_.ClearColor(0, 0, 0, 0);
    gl_.Clear(GL_COLOR_BUFFER_BIT);
    gl_.ClearColor(0, 0, 0, 1);
    gl_.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
    image.defined = true;
}

void GlCanvas::build_mips(Image& image) {
    if (!start()) return;
    gl_.ActiveTexture(GL_TEXTURE0);
    gl_.BindTexture(GL_TEXTURE_2D, static_cast<GlImage&>(image).texture);
    gl_.GenerateMipmap(GL_TEXTURE_2D);
}

// ---------------------------------------------------------------------------------------------------- frames

void GlCanvas::draw_pass(const Pass& pass, GLuint framebuffer, bool bottom_up) {
    gl_.BindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    if (pass.clear) gl_.Clear(GL_COLOR_BUFFER_BIT);
    if (pass.batches.empty()) return;
    const Stream s = stream(pass.instances.size() * sizeof(Instance));
    if (!s.data) return;
    if (bottom_up) {
        const float h = float(pass.h);
        auto* out = reinterpret_cast<Instance*>(s.data);
        for (Instance i : pass.instances) {
            i.rect[1] = h - i.rect[1];
            i.rect[3] = h - i.rect[3];
            i.map[1] += h * i.map[3];
            i.map[3] = -i.map[3];
            *out++ = i;
        }
    } else {
        std::memcpy(s.data, pass.instances.data(), pass.instances.size() * sizeof(Instance));
    }
    for (uint32_t c : slots_[slot_index_].chunks) send(chunks_[c]);
    gl_.Viewport(0, 0, pass.w, pass.h);
    gl_.Uniform2f(pixel_to_ndc_, 2.f / float(pass.w), 2.f / float(pass.h));
    gl_.BindBuffer(GL_ARRAY_BUFFER, chunks_[s.buffer - 1].buffer);
    for (const Batch& b : pass.batches) {
        for (uint32_t n = 0; n < b.image_count; ++n) {
            gl_.ActiveTexture(GL_TEXTURE0 + n);
            gl_.BindTexture(GL_TEXTURE_2D, static_cast<GlImage*>(b.images[n])->texture);
        }
        if (b.stream) {
            gl_.ActiveTexture(GLenum(GL_TEXTURE0 + kStreamUnit));
            gl_.BindTexture(GL_TEXTURE_BUFFER, chunks_[b.stream - 1].view);
        }
        const size_t base = s.offset + b.first * sizeof(Instance);
        const auto at = [base](size_t member) { return reinterpret_cast<const void*>(base + member); };
        gl_.VertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(Instance), at(offsetof(Instance, rect)));
        gl_.VertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(Instance), at(offsetof(Instance, map)));
        gl_.VertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(Instance), at(offsetof(Instance, bounds)));
        gl_.VertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Instance), at(offsetof(Instance, tint)));
        gl_.VertexAttribIPointer(4, 3, GL_UNSIGNED_INT, sizeof(Instance), at(offsetof(Instance, mode)));
        gl_.DrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, GLsizei(b.count));
    }
}

void GlCanvas::render(const Pass& pass) {
    if (start()) draw_pass(pass, static_cast<GlImage*>(pass.target)->framebuffer, false);
}

void GlCanvas::submit() {
    if (!recording_) return;
    activate();
    gl_.EndQuery(GL_TIME_ELAPSED);
    slots_[slot_index_].done = gl_.FenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    recording_ = false;
}

bool GlCanvas::still_there() {
    activate();
    if (!gl_.GetGraphicsResetStatus) return true;
    const GLenum status = gl_.GetGraphicsResetStatus();
    if (status == GL_NO_ERROR) return true;
    log::error(Cat::Renderer, "the OpenGL context was reset (0x{:x})", status);
    lost_ = true;
    return false;
}

bool GlCanvas::begin_present(int& w, int& h) {
    if (!still_there()) return false;
    window_size(w, h);
    if (SDL_GetWindowFlags(window_) & SDL_WINDOW_HIDDEN || w <= 0 || h <= 0) return false;
    return start();
}

void GlCanvas::end_present(const Pass& pass) {
    draw_pass(pass, 0, true);
    submit();
    const ScreenWait wait(stats_);
    if (!SDL_GL_SwapWindow(window_)) log::warn(Cat::Renderer, "swapping failed: {}", SDL_GetError());
}

bool GlCanvas::read_image(Image& image, uint32_t* rgba) {
    if (!start() || !still_there()) return false;
    gl_.BindFramebuffer(GL_FRAMEBUFFER, static_cast<GlImage&>(image).framebuffer);
    gl_.PixelStorei(GL_PACK_ALIGNMENT, 4);
    gl_.ReadPixels(0, 0, image.w, image.h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    return true;
}
} // namespace

std::unique_ptr<Canvas> make_opengl_canvas(SDL_Window* window, bool vsync, std::string& error) {
    auto canvas = std::make_unique<GlCanvas>(window);
    if (!canvas->init(vsync, error)) return nullptr;
    return canvas;
}
} // namespace pc2::render
