#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_opengl.h>
#include <gtest/gtest.h>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <random>
#include "core/log.h"
#include "reference.h"

using namespace pc2;
using namespace pc2::test;

// The linker sends the renderer's calls of SDL_GL_SwapWindow here (--wrap). After the swap the buffer is no longer defined.
static Picture g_window_buffer{0, 0};
extern "C" bool __real_SDL_GL_SwapWindow(SDL_Window*);
extern "C" bool __wrap_SDL_GL_SwapWindow(SDL_Window* window) {
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(window, &w, &h);
    Picture upside_down(w, h);
    const auto bind = reinterpret_cast<PFNGLBINDFRAMEBUFFERPROC>(SDL_GL_GetProcAddress("glBindFramebuffer"));
    bind(GL_FRAMEBUFFER, 0);
    reinterpret_cast<decltype(&glReadPixels)>(SDL_GL_GetProcAddress("glReadPixels"))(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, upside_down.px.data());
    g_window_buffer = Picture(w, h);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) g_window_buffer.at(x, y) = upside_down.at(x, h - 1 - y) | 0xff000000u;
    return __real_SDL_GL_SwapWindow(window);
}

namespace {
struct Mode { const char* name; Backend backend; const char* env; };
constexpr Mode kModes[] = {{"Vulkan", Backend::Vulkan, nullptr},
                           {"VulkanRenderPasses", Backend::Vulkan, "PC2_VK_RENDER_PASSES"},
                           {"OpenGL", Backend::OpenGL, nullptr},
                           {"OpenGLNoPersistent", Backend::OpenGL, "PC2_GL_NO_PERSISTENT"}};
void PrintTo(const Mode& m, std::ostream* out) { *out << m.name; }

WindowCanvas open_canvas(const Mode& mode, WindowRequest request) {
    if (mode.env) setenv(mode.env, "1", 1);
    WindowCanvas out = create_window_and_canvas(request, mode.backend);
    if (mode.env) unsetenv(mode.env);
    return out;
}
void close(WindowCanvas& c) {
    c.canvas.reset();
    if (c.window) SDL_DestroyWindow(c.window);
    c.window = nullptr;
}
void pump() { SDL_Event e; while (SDL_PollEvent(&e)) {} }

std::map<std::string, WindowCanvas>& canvases() { static std::map<std::string, WindowCanvas> all; return all; }

int distance(uint32_t a, uint32_t b) {
    int worst = 0;
    for (int s = 0; s < 32; s += 8) worst = std::max(worst, std::abs(int(a >> s & 255) - int(b >> s & 255)));
    return worst;
}
::testing::AssertionResult same(const std::vector<uint32_t>& got, int w, int h, const Picture& want, int tolerance) {
    if (w != want.w || h != want.h) return ::testing::AssertionFailure() << "size " << w << "x" << h << ", expected " << want.w << "x" << want.h;
    size_t wrong = 0, first = 0;
    int worst = 0;
    for (size_t i = 0; i < got.size(); ++i) {
        const int d = distance(got[i], want.px[i]);
        worst = std::max(worst, d);
        if (d > tolerance && !wrong++) first = i;
    }
    if (!wrong) return ::testing::AssertionSuccess();
    char text[200];
    std::snprintf(text, sizeof text, "%zu of %zu pixels differ by more than %d (worst %d); first at %zu,%zu: %08x, expected %08x", wrong,
                  got.size(), tolerance, worst, first % size_t(w), first / size_t(w), got[first], want.px[first]);
    return ::testing::AssertionFailure() << text;
}

struct Noise {
    std::mt19937 rng{12345};
    int in(int lo, int hi) { return std::uniform_int_distribution(lo, hi)(rng); }
    float real(float lo, float hi) { return std::uniform_real_distribution(lo, hi)(rng); }
    uint32_t color() { return uint32_t(rng()) | 0xff000000u; }
    std::vector<uint8_t> bytes(size_t n) { std::vector<uint8_t> v(n); for (auto& b : v) b = uint8_t(rng()); return v; }
};

class CanvasTest : public ::testing::TestWithParam<Mode> {
protected:
    void SetUp() override {
        WindowCanvas& c = canvases()[GetParam().name]; // shared by all tests of a backend
        if (!c.canvas) c = open_canvas(GetParam(), {.title = "canvas test", .w = 640, .h = 480});
        const char* session = std::getenv("PC2_HEADLESS_ID");
        if (!c.canvas && GetParam().backend == Backend::Vulkan && session && !std::strcmp(session, "offscreen"))
            GTEST_SKIP() << "SDL's offscreen driver needs VK_EXT_headless_surface: " << c.error;
        ASSERT_TRUE(c.canvas) << c.error;
        canvas = c.canvas.get();
        window = c.window;
        errors = canvas->stats().api_errors;
        memory = canvas->stats().texture_bytes;
    }
    void TearDown() override {
        if (!canvas) return;
        EXPECT_EQ(canvas->stats().api_errors, errors) << "validation or debug errors, see the log";
        EXPECT_FALSE(canvas->lost());
    }
    ::testing::AssertionResult layer_is(LayerId id, const Layer& want, int tolerance = 0) {
        int w, h;
        const auto got = canvas->read_layer(id, w, h);
        return same(got, w, h, want.picture, tolerance);
    }
    // A layer and its model, filled with the same noise.
    LayerId noisy_layer(Layer& model) {
        const int w = model.picture.w / model.scale, h = model.picture.h / model.scale;
        const LayerId id = canvas->create_layer(w, h, model.scale);
        const auto px = noise.bytes(size_t(w * h * 4));
        canvas->upload_layer(id, {0, 0, w, h}, px.data(), size_t(w * 4), PixelFormat::RGBA8, false);
        model.upload({0, 0, w, h}, px.data(), size_t(w * 4), PixelFormat::RGBA8, false);
        return id;
    }
    Canvas* canvas = nullptr;
    SDL_Window* window = nullptr;
    uint32_t errors = 0;
    uint64_t memory = 0;
    Noise noise;
};
INSTANTIATE_TEST_SUITE_P(Backends, CanvasTest, ::testing::ValuesIn(kModes), [](const auto& i) { return std::string(i.param.name); });

TEST_P(CanvasTest, NewLayerIsOpaqueBlack) {
    const LayerId id = canvas->create_layer(33, 17, 3);
    EXPECT_TRUE(layer_is(id, Layer(33, 17, 3)));
    canvas->destroy_layer(id);
}

TEST_P(CanvasTest, UploadsEvery16BitColour) {
    std::vector<uint16_t> all(65536);
    for (size_t i = 0; i < all.size(); ++i) all[i] = uint16_t(i);
    for (const PixelFormat format : {PixelFormat::RGB565, PixelFormat::XRGB1555}) {
        const LayerId id = canvas->create_layer(256, 256, 1);
        Layer model(256, 256, 1);
        canvas->upload_layer(id, {0, 0, 256, 256}, all.data(), 512, format, false);
        model.upload({0, 0, 256, 256}, all.data(), 512, format, false);
        EXPECT_TRUE(layer_is(id, model));
        canvas->destroy_layer(id);
    }
}

TEST_P(CanvasTest, UploadsPartsOfEachFormatAtEachScale) {
    for (int scale = 1; scale <= 5; ++scale) {
        Layer model(61, 47, scale);
        const LayerId id = canvas->create_layer(61, 47, scale);
        for (int i = 0; i < 40; ++i) {
            const auto format = PixelFormat(i % 4);
            const Rect r{noise.in(-10, 60), noise.in(-10, 46), noise.in(1, 30), noise.in(1, 30)}; // often partly outside
            const size_t stride = size_t(r.w * pixel_size(format) + noise.in(0, 3) * 2);
            const auto px = noise.bytes(stride * size_t(r.h));
            canvas->upload_layer(id, r, px.data(), stride, format, false);
            model.upload(r, px.data(), stride, format, false);
        }
        EXPECT_TRUE(layer_is(id, model)) << "scale " << scale;
        canvas->destroy_layer(id);
    }
}

TEST_P(CanvasTest, SmoothUploadsMatchTheBicubicModel) {
    for (const int scale : {2, 3, 4}) {
        Layer model(64, 48, scale);
        const LayerId id = canvas->create_layer(64, 48, scale);
        const Rect r{5, 3, 50, 40};
        const auto px = noise.bytes(100 * 40);
        canvas->upload_layer(id, r, px.data(), 100, PixelFormat::RGB565, true);
        model.upload(r, px.data(), 100, PixelFormat::RGB565, true);
        EXPECT_TRUE(layer_is(id, model, 1)) << "scale " << scale;
        canvas->destroy_layer(id);
    }
}

TEST_P(CanvasTest, TextureUpdatesKeepTheirPlaceInTheDrawingOrder) {
    Layer model(200, 100, 2);
    const LayerId id = canvas->create_layer(200, 100, 2);
    std::vector<TextureId> ids;
    std::vector<Texture> models;
    for (int i = 0; i < 40; ++i) { // more than one batch can hold
        const auto format = PixelFormat(i % 4);
        ids.push_back(canvas->create_texture(16, 12, format, false));
        models.emplace_back(16, 12, format, false);
    }
    for (int i = 0; i < 400; ++i) {
        const size_t t = size_t(noise.in(0, 39));
        if (i % 3 == 0) { // some are drawn before their first (partial) update and must be transparent there
            const Rect r{noise.in(0, 8), noise.in(0, 6), noise.in(1, 8), noise.in(1, 6)};
            const size_t stride = size_t(r.w * pixel_size(models[t].format));
            auto px = noise.bytes(stride * size_t(r.h));
            if (pixel_size(models[t].format) == 4) for (size_t a = 3; a < px.size(); a += 4) px[a] = px[a] & 1 ? 255 : 0;
            canvas->update_texture(ids[t], r, px.data(), stride);
            models[t].update(r, px.data(), stride);
        }
        const SpriteDraw d{.texture = ids[t], .source = {0, 0, 16, 12}, .dest = {float(noise.in(-8, 195)), float(noise.in(-8, 95)), 16, 12}, .linear = false};
        canvas->draw(id, {&d, 1});
        model.draw(d, &models[t]);
    }
    EXPECT_TRUE(layer_is(id, model));
    for (const TextureId t : ids) canvas->destroy_texture(t);
    canvas->destroy_layer(id);
}

TEST_P(CanvasTest, ClipsMirrorsAndFractionalPlacesAreExact) {
    Texture texture(37, 29, PixelFormat::BGRA8, false);
    const TextureId t = canvas->create_texture(37, 29, PixelFormat::BGRA8, false);
    auto px = noise.bytes(37 * 29 * 4);
    for (size_t a = 3; a < px.size(); a += 4) px[a] = px[a] & 1 ? 255 : 0;
    canvas->update_texture(t, {0, 0, 37, 29}, px.data(), 37 * 4);
    texture.update({0, 0, 37, 29}, px.data(), 37 * 4);
    for (const int scale : {1, 3, 4}) {
        Layer model(160, 120, scale);
        const LayerId id = canvas->create_layer(160, 120, scale);
        std::vector<SpriteDraw> draws;
        for (int i = 0; i < 300; ++i) {
            SpriteDraw d{.texture = i % 10 ? t : 0, .source = {float(noise.in(0, 20)), float(noise.in(0, 15)), float(noise.in(1, 17)), float(noise.in(1, 14))},
                         .dest = {noise.real(-20, 160), noise.real(-20, 120), noise.real(0.2f, 60), noise.real(0.2f, 60)}, .linear = false};
            if (!d.texture) d.color = noise.color();
            if (i % 4 == 1) d.source.x += d.source.w, d.source.w = -d.source.w;
            if (i % 5 == 1) d.source.y += d.source.h, d.source.h = -d.source.h;
            if (i % 3 == 0) d.clip = {noise.in(-10, 150), noise.in(-10, 110), noise.in(1, 50), noise.in(0, 50)};
            if (i % 7 == 0) d.blend = Blend::Opaque;
            draws.push_back(d);
            model.draw(d, d.texture ? &texture : nullptr);
        }
        canvas->draw(id, draws);
        EXPECT_TRUE(layer_is(id, model)) << "scale " << scale;
        canvas->destroy_layer(id);
    }
    canvas->destroy_texture(t);
}

TEST_P(CanvasTest, BlendsTintedTranslucentSprites) {
    Texture texture(256, 64, PixelFormat::RGBA8, false);
    const TextureId t = canvas->create_texture(256, 64, PixelFormat::RGBA8, false);
    const auto px = noise.bytes(256 * 64 * 4);
    canvas->update_texture(t, {0, 0, 256, 64}, px.data(), 1024);
    texture.update({0, 0, 256, 64}, px.data(), 1024);
    for (const Blend blend : {Blend::Opaque, Blend::Alpha, Blend::Additive, Blend::Multiply})
        for (const uint32_t tint : {0xffffffffu, 0x80ffffffu, 0xc04080ffu}) {
            Layer model(256, 128, 1);
            const LayerId id = noisy_layer(model);
            const SpriteDraw draws[] = {{.texture = t, .source = {0, 0, 256, 64}, .dest = {0, 0, 256, 64}, .color = tint, .blend = blend, .linear = false},
                                        {.dest = {10, 70, 200, 40}, .color = tint, .blend = blend}};
            canvas->draw(id, draws);
            model.draw(draws[0], &texture);
            model.draw(draws[1], nullptr);
            // Blend units may quantise both factors to 8 bits before the sum (observed on NVIDIA), hence 2.
            EXPECT_TRUE(layer_is(id, model, blend == Blend::Opaque ? 1 : 2)) << "blend " << int(blend) << " tint " << std::hex << tint;
            canvas->destroy_layer(id);
        }
    canvas->destroy_texture(t);
}

TEST_P(CanvasTest, MinifiedAndEnlargedArtMatchesTheTrilinearModel) {
    Texture texture(128, 128, PixelFormat::RGBA8, true);
    const TextureId t = canvas->create_texture(128, 128, PixelFormat::RGBA8, true);
    std::vector<uint32_t> px(128 * 128);
    for (int y = 0; y < 128; ++y) // smooth, because hardware weights have only 8 bits
        for (int x = 0; x < 128; ++x)
            px[size_t(y * 128 + x)] = pack({0.5 + 0.5 * std::sin(x * 0.2), y / 127.0, 0.5 + 0.5 * std::cos((x + y) * 0.15), 0.5 + 0.5 * std::sin(y * 0.1)});
    canvas->update_texture(t, {0, 0, 128, 128}, px.data(), 512);
    texture.update({0, 0, 128, 128}, px.data(), 512);
    Layer model(400, 300, 1);
    const LayerId id = noisy_layer(model);
    std::vector<SpriteDraw> draws;
    float x = 0;
    for (const float size : {128.f, 100.f, 64.f, 45.5f, 32.f, 9.f}) {
        draws.push_back({.texture = t, .source = {0, 0, 128, 128}, .dest = {x, 0, size, size}});
        draws.push_back({.texture = t, .source = {32, 16, 64, 80}, .dest = {x, 140, size, size}}); // part of a sheet
        x += size + 1;
    }
    draws.push_back({.texture = t, .source = {40, 40, 20, 5}, .dest = {200, 60, 190, 50}});
    canvas->draw(id, draws);
    for (const auto& d : draws) model.draw(d, &texture);
    EXPECT_TRUE(layer_is(id, model, 3));
    canvas->destroy_texture(t);
    canvas->destroy_layer(id);
}

TEST_P(CanvasTest, ScaledSpriteEdgesNeverShowTheColourKey) {
    // A green disc on transparent magenta, over blue: red anywhere would be a halo, and darkness a wrong blend space.
    std::vector<uint32_t> px(64 * 64);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) px[size_t(y * 64 + x)] = std::hypot(x - 31.5, y - 31.5) < 25 ? 0xff00ff00u : 0x00ff00ffu;
    for (const bool mipmaps : {false, true}) {
        const TextureId t = canvas->create_texture(64, 64, PixelFormat::RGBA8, mipmaps);
        canvas->update_texture(t, {0, 0, 64, 64}, px.data(), 256);
        const LayerId id = canvas->create_layer(300, 200, 1);
        std::vector<SpriteDraw> draws{{.dest = {0, 0, 300, 200}, .color = 0xffff0000u}};
        for (const float size : {170.f, 64.f, 40.3f, 17.f, 6.f}) draws.push_back({.texture = t, .source = {0, 0, 64, 64}, .dest = {300 - size, 100 - size / 2, size, size}});
        canvas->draw(id, draws);
        int w, h, partial = 0;
        for (const uint32_t c : canvas->read_layer(id, w, h)) {
            ASSERT_EQ(c & 255, 0u);
            ASSERT_NEAR(int(c >> 8 & 255) + int(c >> 16 & 255), 255, 2);
            partial += (c >> 8 & 255) > 20 && (c >> 8 & 255) < 235;
        }
        EXPECT_GT(partial, 300); // the edges are filtered at all
        canvas->destroy_texture(t);
        canvas->destroy_layer(id);
    }
}

TEST_P(CanvasTest, CopiesBetweenLayers) {
    for (const auto& [from, to] : {std::pair{2, 2}, {1, 3}, {4, 2}, {3, 1}}) {
        Layer src_model(50, 40, from), dst_model(60, 30, to);
        const LayerId src = noisy_layer(src_model), dst = noisy_layer(dst_model);
        for (int i = 0; i < 12; ++i) {
            const Rect r{noise.in(-10, 45), noise.in(-10, 35), noise.in(1, 40), noise.in(1, 40)};
            const int dx = noise.in(-15, 55), dy = noise.in(-15, 25);
            canvas->copy_layer(dst, dx, dy, src, r);
            dst_model.copy(dx, dy, src_model, r);
        }
        EXPECT_TRUE(layer_is(dst, dst_model, from > to ? 1 : 0)) << from << " to " << to;
        EXPECT_TRUE(layer_is(src, src_model));
        canvas->destroy_layer(src);
        canvas->destroy_layer(dst);
    }
}

TEST_P(CanvasTest, OverlappingCopiesWithinOneLayer) {
    Layer model(80, 60, 2);
    const LayerId id = noisy_layer(model);
    const int moves[][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {7, 5}, {-7, 3}, {30, -20}, {0, 0}};
    for (const auto& m : moves) {
        const Rect r{10, 8, 60, 45};
        canvas->copy_layer(id, r.x + m[0], r.y + m[1], id, r);
        model.copy(r.x + m[0], r.y + m[1], model, r);
        const SpriteDraw d{.dest = {float(noise.in(0, 70)), float(noise.in(0, 50)), 9, 9}, .color = noise.color()};
        canvas->draw(id, {&d, 1}); // interleaved with ordinary draws
        model.draw(d, nullptr);
    }
    canvas->copy_layer(id, 20, 0, id, {0, 0, 80, 60}); // scrolling the whole layer
    model.copy(20, 0, model, {0, 0, 80, 60});
    EXPECT_TRUE(layer_is(id, model));
    canvas->destroy_layer(id);
}

TEST_P(CanvasTest, DrawsBetweenLayersKeepTheirOrder) { // back buffer to primary and back, as the game does
    Layer a(64, 48, 2), b(64, 48, 2);
    const LayerId ia = noisy_layer(a), ib = noisy_layer(b);
    for (int i = 0; i < 30; ++i) {
        const SpriteDraw d{.dest = {float(noise.in(0, 60)), float(noise.in(0, 40)), 12, 12}, .color = noise.color()};
        const Rect r{noise.in(0, 40), noise.in(0, 30), 20, 15};
        const int x = noise.in(0, 40), y = noise.in(0, 30);
        canvas->draw(i % 2 ? ia : ib, {&d, 1});
        canvas->copy_layer(i % 2 ? ib : ia, x, y, i % 2 ? ia : ib, r);
        (i % 2 ? a : b).draw(d, nullptr);
        (i % 2 ? b : a).copy(x, y, i % 2 ? a : b, r);
    }
    EXPECT_TRUE(layer_is(ia, a));
    EXPECT_TRUE(layer_is(ib, b));
    canvas->destroy_layer(ia);
    canvas->destroy_layer(ib);
}

TEST_P(CanvasTest, PresentsLayersAndTexturesThroughEachFilter) {
    Layer big(100, 60, 4), small(100, 60, 1);
    const LayerId big_id = noisy_layer(big), small_id = noisy_layer(small);
    Texture cursor(32, 32, PixelFormat::RGBA8, false);
    const TextureId cursor_id = canvas->create_texture(32, 32, PixelFormat::RGBA8, false);
    const auto px = noise.bytes(32 * 32 * 4);
    canvas->update_texture(cursor_id, {0, 0, 32, 32}, px.data(), 128);
    cursor.update({0, 0, 32, 32}, px.data(), 128);
    int w, h;
    SDL_GetWindowSizeInPixels(window, &w, &h);
    for (const Filter filter : {Filter::Nearest, Filter::Smooth, Filter::Integer})
        for (const RectF dest : {RectF{0, 0, float(w), float(h)}, RectF{20, 30, 550, 330}, RectF{13, 7, 361, 216.6f}, RectF{5, 5, 90, 54}}) {
            const PresentQuad quads[] = {{.layer = big_id, .source = {0, 0, 100, 60}, .dest = dest, .filter = filter},
                                         {.layer = small_id, .source = {10, 10, 50, 30}, .dest = {300, 200, 220, 131}, .filter = filter},
                                         {.texture = cursor_id, .source = {0, 0, 32, 32}, .dest = {40, 50, 48, 48}, .filter = filter, .blend = Blend::Alpha}};
            pump();
            canvas->present(quads);
            int got_w, got_h;
            const auto got = canvas->read_window(got_w, got_h);
            Picture want(w, h, 0xff000000u);
            present(want, quads[0], big.picture, 4);
            present(want, quads[1], small.picture, 1);
            present(want, quads[2], cursor.levels[0], 1);
            EXPECT_TRUE(same(got, got_w, got_h, want, filter == Filter::Nearest ? 1 : 2)) << "filter " << int(filter) << " dest " << dest.w;
        }
    canvas->destroy_texture(cursor_id);
    canvas->destroy_layer(big_id);
    canvas->destroy_layer(small_id);
}

TEST(PresentRect, IntegerFloorsAndCentres) {
    const RectF r = present_rect({.source = {0, 0, 800, 600}, .dest = {0, 0, 2560, 1440}, .filter = Filter::Integer});
    EXPECT_EQ(r.x, 480);
    EXPECT_EQ(r.y, 120);
    EXPECT_EQ(r.w, 1600);
    EXPECT_EQ(r.h, 1200);
    EXPECT_EQ(present_rect({.source = {0, 0, 800, 600}, .dest = {0, 0, 640, 480}, .filter = Filter::Integer}).w, 640); // cannot fit once
}

TEST_P(CanvasTest, SurvivesLongWorkWithoutPresenting) {
    const LayerId id = canvas->create_layer(1066, 600, 1);
    std::vector<uint32_t> px(1066 * 600);
    for (uint32_t i = 0; i < 60; ++i) { // 150 MB
        std::ranges::fill(px, 0xff000000u | i);
        canvas->upload_layer(id, {0, 0, 1066, 600}, px.data(), 1066 * 4, PixelFormat::RGBA8, false);
    }
    int w, h;
    const auto got = canvas->read_layer(id, w, h);
    EXPECT_EQ(got, px);
    canvas->destroy_layer(id);
}

TEST_P(CanvasTest, StaleAndForeignIdsAreIgnored) {
    const TextureId t = canvas->create_texture(8, 8, PixelFormat::RGBA8, false);
    const LayerId id = canvas->create_layer(20, 20, 1);
    const std::vector<uint32_t> red(64, 0xff0000ffu);
    canvas->update_texture(t, {0, 0, 8, 8}, red.data(), 32);
    SpriteDraw d{.texture = t, .source = {0, 0, 8, 8}, .dest = {0, 0, 8, 8}, .linear = false};
    canvas->draw(id, {&d, 1});
    canvas->destroy_texture(t); // still referenced by the recorded draw
    const TextureId other = canvas->create_texture(8, 8, PixelFormat::RGBA8, false);
    EXPECT_NE(other, t);
    canvas->update_texture(t, {0, 0, 8, 8}, red.data(), 32);
    d.dest.x = 10;
    canvas->draw(id, {&d, 1});
    canvas->copy_layer(id, 0, 10, 0xabcdef, {0, 0, 8, 8});
    int w, h;
    const auto got = canvas->read_layer(id, w, h);
    EXPECT_EQ(got[0], 0xff0000ffu);
    EXPECT_EQ(got[12], 0xff000000u);
    canvas->destroy_layer(id);
    EXPECT_TRUE(canvas->read_layer(id, w, h).empty());
    canvas->destroy_texture(other);
    EXPECT_EQ(canvas->create_texture(1 << 20, 8, PixelFormat::RGBA8, false), 0u);
    EXPECT_EQ(canvas->create_layer(65536, 65536, 1), 0u);
}

TEST_P(CanvasTest, FollowsResizeVsyncAndVisibility) {
    Layer model(80, 60, 2);
    const LayerId id = noisy_layer(model);
    const auto frame = [&](int frames) {
        for (int i = 0; i < frames; ++i) {
            pump();
            int w, h;
            SDL_GetWindowSizeInPixels(window, &w, &h);
            const PresentQuad q{.layer = id, .source = {0, 0, 80, 60}, .dest = {0, 0, float(w), float(h)}};
            canvas->present({&q, 1});
        }
    };
    const auto start = std::chrono::steady_clock::now();
    const int sizes[][2] = {{800, 600}, {333, 777}, {1280, 720}, {16, 16}, {640, 480}};
    for (const auto& s : sizes) {
        SDL_SetWindowSize(window, s[0], s[1]);
        frame(4);
        SDL_SyncWindow(window);
        canvas->resize();
        frame(4);
        int w, h, got_w, got_h;
        SDL_GetWindowSizeInPixels(window, &w, &h);
        const auto got = canvas->read_window(got_w, got_h);
        Picture want(w, h, 0xff000000u);
        present(want, {.layer = id, .source = {0, 0, 80, 60}, .dest = {0, 0, float(w), float(h)}}, model.picture, 2);
        EXPECT_TRUE(same(got, got_w, got_h, want, 2)) << s[0] << "x" << s[1];
    }
    for (const bool on : {false, true, false}) {
        canvas->set_vsync(on);
        frame(6);
    }
    SDL_HideWindow(window);
    frame(5);
    SDL_ShowWindow(window);
    SDL_SyncWindow(window);
    frame(5);
    set_window_mode(window, WindowMode::Borderless, 0);
    SDL_SyncWindow(window);
    frame(5);
    set_window_mode(window, WindowMode::Windowed, 0);
    SDL_SyncWindow(window);
    frame(5);
    canvas->set_vsync(true);
    EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::seconds(15));
    canvas->destroy_layer(id);
}

TEST_P(CanvasTest, MinimisedWindowDoesNotHang) {
    WindowCanvas c = open_canvas(GetParam(), {.title = "minimised", .w = 320, .h = 200});
    ASSERT_TRUE(c.canvas) << c.error;
    const LayerId id = c.canvas->create_layer(32, 20, 1);
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 30; ++i) {
        if (i == 5) SDL_MinimizeWindow(c.window);
        if (i == 20) SDL_RestoreWindow(c.window); // Wayland has no such request; the window stays minimised there
        if (i % 5 == 0) SDL_SyncWindow(c.window);
        pump();
        const SpriteDraw d{.dest = {float(i), 0, 1, 20}}; // work must keep reaching the layer
        c.canvas->draw(id, {&d, 1});
        const PresentQuad q{.layer = id, .source = {0, 0, 32, 20}, .dest = {0, 0, 320, 200}};
        c.canvas->present({&q, 1});
    }
    EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::seconds(6));
    int w, h;
    const auto got = c.canvas->read_layer(id, w, h);
    EXPECT_EQ(std::ranges::count(got, 0xffffffffu), 30 * 20);
    EXPECT_EQ(c.canvas->stats().api_errors, 0u);
    close(c);
}

TEST_P(CanvasTest, VsyncPacesAndACoveredWindowDoesNotHang) {
    const auto frames_ms = [&](int frames) {
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < frames; ++i) {
            pump();
            canvas->present({});
        }
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    };
    const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window));
    ASSERT_TRUE(mode);
    const char* session = std::getenv("PC2_HEADLESS_ID");
    if (mode->refresh_rate <= 0 || !session || !std::strcmp(session, "offscreen")) GTEST_SKIP() << "no real refresh rate here";
    const double period = 1000.0 / double(mode->refresh_rate);
    canvas->set_vsync(true);
    frames_ms(10);
    EXPECT_NEAR(frames_ms(60) / 60, period, period * 0.15);
    canvas->set_vsync(false);
    frames_ms(10);
    EXPECT_LT(frames_ms(60) / 60, period * 0.5);
    canvas->set_vsync(true);
    WindowCanvas cover = open_canvas(GetParam(), {.title = "cover", .mode = WindowMode::Borderless});
    ASSERT_TRUE(cover.canvas) << cover.error;
    SDL_SyncWindow(cover.window);
    for (int i = 0; i < 5; ++i) { pump(); cover.canvas->present({}); }
    const double covered = frames_ms(20);
    std::printf("covered: %.1f ms per frame\n", covered / 20);
    EXPECT_LT(covered, 20 * 110.0);
    close(cover);
    frames_ms(5);
}

TEST_P(CanvasTest, ReleasesAllMemory) {
    for (int i = 0; i < 50; ++i) {
        const TextureId t = canvas->create_texture(256, 256, PixelFormat::RGBA8, true);
        const LayerId id = canvas->create_layer(100, 100, 2);
        const uint32_t px = 0xffffffff;
        canvas->update_texture(t, {0, 0, 1, 1}, &px, 4);
        const SpriteDraw d{.texture = t, .source = {0, 0, 256, 256}, .dest = {0, 0, 100, 100}};
        canvas->draw(id, {&d, 1});
        canvas->destroy_texture(t);
        canvas->destroy_layer(id);
        canvas->present({});
    }
    for (int i = 0; i < 4; ++i) canvas->present({});
    EXPECT_LE(canvas->stats().texture_bytes, memory);
}

// A BC7 picture as create_compressed_texture() takes it, with noise in every mipmap level, and what its blocks decode to.
struct Compressed {
    std::vector<std::byte> bytes;
    Texture model; // premultiplied, as stored
    Compressed(Noise& noise, int w, int h) : model(w, h, PixelFormat::RGBA8, true) {
        for (Picture& level : model.levels)
            for (int y = 0; y < level.h; y += 4)
                for (int x = 0; x < level.w; x += 4) add_block(noise, level, x, y);
    }
    // Mode 6: two RGBA colours of 7 bits and a common lowest bit each, then a weight of 4 bits for each texel. The first weight has only 3.
    void add_block(Noise& noise, Picture& level, int left, int top) {
        constexpr int kWeights[] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};
        std::array<uint8_t, 16> block{};
        int at = 0;
        const auto put = [&](int value, int bits) { for (int i = 0; i < bits; ++i, ++at) block[size_t(at / 8)] = uint8_t(block[size_t(at / 8)] | (value >> i & 1) << (at % 8)); };
        int ends[4][2], lowest[2];
        for (int e = 0; e < 2; ++e) {
            const int alpha = noise.in(0, 3) ? noise.in(0, 127) : 127;
            for (int c = 0; c < 4; ++c) ends[c][e] = c == 3 ? alpha : noise.in(0, alpha); // no colour above its alpha: premultiplied
            lowest[e] = noise.in(0, 1);
        }
        put(1 << 6, 7);
        for (const auto& channel : ends) for (const int v : channel) put(v, 7);
        for (const int v : lowest) put(v, 1);
        for (int i = 0; i < 16; ++i) {
            const int index = noise.in(0, i ? 15 : 7), weight = kWeights[index], x = left + i % 4, y = top + i / 4;
            put(index, i ? 4 : 3);
            if (x >= level.w || y >= level.h) continue;
            uint32_t texel = 0;
            for (int c = 0; c < 4; ++c)
                texel |= uint32_t(((64 - weight) * (ends[c][0] << 1 | lowest[0]) + weight * (ends[c][1] << 1 | lowest[1]) + 32) >> 6) << c * 8;
            level.at(x, y) = texel;
        }
        const auto* b = reinterpret_cast<const std::byte*>(block.data());
        bytes.insert(bytes.end(), b, b + block.size());
    }
    // The largest level as an ordinary picture: straight alpha that premultiplies to the very same texels.
    TextureId as_rgba8(Canvas& canvas) const {
        Picture straight = model.levels[0];
        for (uint32_t& v : straight.px) {
            const uint32_t a = v >> 24;
            uint32_t out = a << 24;
            for (int s = 0; a && s < 24; s += 8) out |= ((v >> s & 255) * 255 + a / 2) / a << s;
            v = out;
        }
        const TextureId t = canvas.create_texture(straight.w, straight.h, PixelFormat::RGBA8, false);
        canvas.update_texture(t, {0, 0, straight.w, straight.h}, straight.px.data(), size_t(straight.w) * 4);
        return t;
    }
};

TEST_P(CanvasTest, CompressedPicturesEqualTheSameOnesInRgba8) {
    if (!canvas->takes_blocks(BlockFormat::Bc7)) GTEST_SKIP() << "no BC7 here";
    for (const auto& [w, h] : {std::pair{64, 48}, {37, 29}, {130, 7}, {5, 3}, {1, 1}}) {
        SCOPED_TRACE(std::to_string(w) + "x" + std::to_string(h));
        const Compressed picture(noise, w, h);
        const TextureId bc7 = canvas->create_compressed_texture(w, h, BlockFormat::Bc7, picture.bytes), rgba = picture.as_rgba8(*canvas);
        ASSERT_TRUE(bc7);
        for (const bool linear : {false, true}) {
            Layer model(160, 120, 2);
            const LayerId ids[] = {noisy_layer(model), canvas->create_layer(160, 120, 2)};
            canvas->copy_layer(ids[1], 0, 0, ids[0], {0, 0, 160, 120});
            std::vector<SpriteDraw> draws;
            for (int i = 0; i < 80; ++i) {
                SpriteDraw d{.texture = bc7, .source = {0, 0, float(w), float(h)}, .dest = {noise.real(-20, 150), noise.real(-20, 110), 0, 0},
                             .blend = Blend(i % 4), .linear = linear};
                const float size = linear ? noise.real(1, 3) : noise.real(0.2f, 3); // only one of them has smaller levels
                d.dest.w = float(w) * size;
                d.dest.h = float(h) * size;
                if (i % 5 == 1) d.color = noise.color() & 0x80ffffffu;
                if (i % 3 == 1) d.source.x += d.source.w, d.source.w = -d.source.w;
                if (i % 7 == 1) d.source.y += d.source.h, d.source.h = -d.source.h;
                if (i % 2) d.clip = {noise.in(-10, 150), noise.in(-10, 110), noise.in(1, 60), noise.in(1, 60)};
                draws.push_back(d);
            }
            canvas->draw(ids[0], draws);
            if (!linear) {
                for (const SpriteDraw& d : draws) model.draw(d, &picture.model);
                EXPECT_TRUE(layer_is(ids[0], model, 2));
            }
            for (SpriteDraw& d : draws) d.texture = rgba;
            canvas->draw(ids[1], draws);
            int got_w, got_h;
            Picture want(320, 240);
            want.px = canvas->read_layer(ids[1], got_w, got_h);
            const auto got = canvas->read_layer(ids[0], got_w, got_h);
            EXPECT_TRUE(same(got, got_w, got_h, want, linear ? 1 : 0)) << "linear " << linear;
            for (const LayerId id : ids) canvas->destroy_layer(id);
        }
        for (const Filter filter : {Filter::Nearest, Filter::Smooth, Filter::Integer}) {
            Picture want;
            for (const TextureId t : {rgba, bc7}) {
                const PresentQuad quads[] = {{.texture = t, .source = {0, 0, float(w), float(h)}, .dest = {0, 0, 401, 300}, .filter = filter},
                                             {.texture = t, .source = {0, 0, float(w), float(h)}, .dest = {90, 50, 33, 21}, .filter = filter, .blend = Blend::Alpha}};
                pump();
                canvas->present(quads);
                int got_w, got_h;
                const auto got = canvas->read_window(got_w, got_h);
                if (t == bc7) { EXPECT_TRUE(same(got, got_w, got_h, want, 0)) << "filter " << int(filter); }
                want = Picture(got_w, got_h);
                want.px = got;
            }
        }
        canvas->destroy_texture(bc7);
        canvas->destroy_texture(rgba);
    }
}

TEST_P(CanvasTest, CompressedPicturesUseTheirOwnSmallerLevels) {
    if (!canvas->takes_blocks(BlockFormat::Bc7)) GTEST_SKIP() << "no BC7 here";
    for (const auto& [w, h] : {std::pair{128, 128}, {101, 59}, {90, 6}}) {
        const Compressed picture(noise, w, h);
        const TextureId t = canvas->create_compressed_texture(w, h, BlockFormat::Bc7, picture.bytes);
        ASSERT_TRUE(t);
        Layer model(400, 130, 1);
        const LayerId id = noisy_layer(model);
        float x = 0;
        for (const float size : {1.f, 0.7f, 0.5f, 0.3f, 0.25f, 0.1f, 0.01f}) {
            const SpriteDraw d{.texture = t, .source = {0, 0, float(w), float(h)}, .dest = {x, 0, std::max(float(w) * size, 1.f), std::max(float(h) * size, 1.f)}};
            canvas->draw(id, {&d, 1});
            model.draw(d, &picture.model);
            x += d.dest.w + 1;
        }
        EXPECT_TRUE(layer_is(id, model, 3)) << w << "x" << h;
        canvas->destroy_layer(id);
        canvas->destroy_texture(t);
    }
}

TEST_P(CanvasTest, GreyTexturesTakeAByteForEachTexel) {
    for (int i = 0; i < 4; ++i) canvas->present({});
    const uint64_t before = canvas->stats().texture_bytes;
    Texture texture(256, 128, PixelFormat::Grey8, true);
    const TextureId t = canvas->create_texture(256, 128, PixelFormat::Grey8, true);
    ASSERT_TRUE(t);
    EXPECT_LT(canvas->stats().texture_bytes, before + 256 * 128 * 2);
    const auto all = noise.bytes(256 * 128), part = noise.bytes(41 * 13);
    canvas->update_texture(t, {0, 0, 256, 128}, all.data(), 256);
    texture.update({0, 0, 256, 128}, all.data(), 256);
    canvas->update_texture(t, {7, 5, 39, 13}, part.data(), 41); // an odd width in longer rows
    texture.update({7, 5, 39, 13}, part.data(), 41);
    Layer model(300, 140, 1);
    const LayerId id = noisy_layer(model);
    for (const auto& [x, size, blend] : {std::tuple{3.f, 1.f, Blend::Multiply}, {40.f, 0.5f, Blend::Alpha}, {170.f, 0.25f, Blend::Multiply}}) {
        const SpriteDraw d{.texture = t, .source = {0, 0, 256, 128}, .dest = {x, 2, 256 * size, 128 * size}, .blend = blend};
        canvas->draw(id, {&d, 1});
        model.draw(d, &texture);
    }
    EXPECT_TRUE(layer_is(id, model, 3));
    canvas->destroy_layer(id);
    canvas->destroy_texture(t);
}

// Cards mix the two colours of a BC1 block each in its own way, by a few steps.
TEST_P(CanvasTest, OpaquePicturesInBc1HaveTheirLevelsAndColours) {
    if (!canvas->takes_blocks(BlockFormat::Bc1)) GTEST_SKIP() << "no BC1 here";
    for (const auto& [w, h] : {std::pair{128, 128}, {101, 59}, {2, 1}}) {
        Texture model(w, h, PixelFormat::RGBA8, true);
        std::vector<std::byte> bytes;
        for (Picture& level : model.levels)
            for (int y = 0; y < level.h; y += 4)
                for (int x = 0; x < level.w; x += 4) {
                    uint16_t ends[2] = {uint16_t(noise.in(1, 0xffff)), 0};
                    ends[1] = uint16_t(noise.in(0, ends[0] - 1));
                    const uint32_t both[] = {uint32_t(ends[0] | ends[1] << 16), noise.color()};
                    bytes.insert(bytes.end(), reinterpret_cast<const std::byte*>(both), reinterpret_cast<const std::byte*>(both + 2));
                    const auto wide = [](uint16_t c, int channel) { const int v = channel == 1 ? c >> 5 & 63 : c >> (channel ? 0 : 11) & 31; return channel == 1 ? v << 2 | v >> 4 : v << 3 | v >> 2; };
                    for (int i = 0; i < 16; ++i) {
                        if (x + i % 4 >= level.w || y + i / 4 >= level.h) continue;
                        const uint32_t index = both[1] >> 2 * i & 3;
                        constexpr int kShare[] = {3, 0, 2, 1};
                        uint32_t texel = 0xff000000u;
                        for (int c = 0; c < 3; ++c) texel |= uint32_t((wide(ends[0], c) * kShare[index] + wide(ends[1], c) * (3 - kShare[index]) + 1) / 3) << 8 * c;
                        level.at(x + i % 4, y + i / 4) = texel;
                    }
                }
        for (int i = 0; i < 4; ++i) canvas->present({});  // what was given back is gone
        const uint64_t before = canvas->stats().texture_bytes;
        EXPECT_EQ(canvas->create_compressed_texture(w, h, BlockFormat::Bc1, std::span(bytes).first(bytes.size() - 8)), 0u);
        const TextureId t = canvas->create_compressed_texture(w, h, BlockFormat::Bc1, bytes);
        ASSERT_TRUE(t);
        EXPECT_GE(canvas->stats().texture_bytes, before + bytes.size());
        Layer want(300, 130, 1);
        const LayerId id = noisy_layer(want);
        float x = 0;
        for (const float size : {1.f, 0.5f, 0.25f}) {
            const SpriteDraw d{.texture = t, .source = {0, 0, float(w), float(h)}, .dest = {x, 0, std::max(float(w) * size, 1.f), std::max(float(h) * size, 1.f)}};
            canvas->draw(id, {&d, 1});
            want.draw(d, &model);
            x += d.dest.w + 1;
        }
        EXPECT_TRUE(layer_is(id, want, 9)) << w << "x" << h;
        canvas->destroy_layer(id);
        canvas->destroy_texture(t);
    }
}

TEST_P(CanvasTest, LargePicturesArriveInOnePiece) { // they are sent in several
    constexpr int kW = 2501, kH = 2003;
    Texture model(kW, kH, PixelFormat::BGRA8, false);
    const auto px = noise.bytes(size_t(kW) * kH * 4);
    const TextureId t = canvas->create_texture(kW, kH, PixelFormat::BGRA8, false);
    canvas->update_texture(t, {0, 0, kW, kH}, px.data(), kW * 4);
    model.update({0, 0, kW, kH}, px.data(), kW * 4);
    canvas->update_texture(t, {3, 5, 2400, 1900}, px.data(), kW * 4);
    model.update({3, 5, 2400, 1900}, px.data(), kW * 4);
    const auto is = [&](TextureId texture, const Picture& want) {
        const LayerId id = canvas->create_layer(kW, kH, 1);
        const SpriteDraw d{.texture = texture, .source = {0, 0, kW, kH}, .dest = {0, 0, kW, kH}, .blend = Blend::Opaque, .linear = false};
        canvas->draw(id, {&d, 1});
        Layer layer(kW, kH, 1);
        for (size_t i = 0; i < want.px.size(); ++i) layer.picture.px[i] = want.px[i] | 0xff000000u;
        const auto result = layer_is(id, layer);
        canvas->destroy_layer(id);
        return result;
    };
    EXPECT_TRUE(is(t, model.levels[0]));
    canvas->destroy_texture(t);
    if (!canvas->takes_blocks(BlockFormat::Bc7)) return;
    const Compressed picture(noise, kW, kH);
    const TextureId bc7 = canvas->create_compressed_texture(kW, kH, BlockFormat::Bc7, picture.bytes);
    EXPECT_TRUE(is(bc7, picture.model.levels[0]));
    canvas->destroy_texture(bc7);
}

TEST_P(CanvasTest, CompressedPicturesAreCountedCheckedAndGivenBack) {
    if (!canvas->takes_blocks(BlockFormat::Bc7)) GTEST_SKIP() << "no BC7 here";
    const auto settled = [&] { for (int i = 0; i < 4; ++i) canvas->present({}); return canvas->stats().texture_bytes; };
    const uint64_t before = settled();
    const Compressed picture(noise, 250, 131);
    std::vector<std::byte> longer = picture.bytes;
    longer.resize(longer.size() + 16);
    EXPECT_EQ(canvas->create_compressed_texture(250, 131, BlockFormat::Bc7, longer), 0u);
    EXPECT_EQ(canvas->create_compressed_texture(250, 131, BlockFormat::Bc7, std::span(picture.bytes).first(picture.bytes.size() - 16)), 0u);
    EXPECT_EQ(canvas->create_compressed_texture(250, 131, BlockFormat::Bc7, {}), 0u);
    EXPECT_EQ(canvas->create_compressed_texture(0, 131, BlockFormat::Bc7, picture.bytes), 0u);
    EXPECT_EQ(settled(), before);
    const TextureId t = canvas->create_compressed_texture(250, 131, BlockFormat::Bc7, picture.bytes);
    ASSERT_TRUE(t);
    EXPECT_GE(canvas->stats().texture_bytes, before + picture.bytes.size());
    EXPECT_LT(canvas->stats().texture_bytes, before + 250 * 131 * 4);
    const std::vector<uint32_t> white(250 * 131, 0xffffffffu);
    canvas->update_texture(t, {0, 0, 250, 131}, white.data(), 1000); // cannot be updated
    Layer model(250, 131, 1);
    const LayerId id = canvas->create_layer(250, 131, 1);
    const SpriteDraw d{.texture = t, .source = {0, 0, 250, 131}, .dest = {0, 0, 250, 131}, .blend = Blend::Opaque, .linear = false};
    canvas->draw(id, {&d, 1});
    model.draw(d, &picture.model);
    EXPECT_TRUE(layer_is(id, model));
    canvas->destroy_layer(id);
    canvas->destroy_texture(t);
    EXPECT_EQ(settled(), before);
}

TEST_P(CanvasTest, TheHelperImageOfCopiesWithinALayerIsGivenBack) {
    canvas->set_vsync(false);
    const auto frames = [&](int count) { for (int i = 0; i < count; ++i) { pump(); canvas->present({}); } return canvas->stats().texture_bytes; };
    const uint64_t before = frames(310);
    Layer model(80, 60, 2);
    const LayerId id = noisy_layer(model);
    const uint64_t with_layer = frames(1);
    for (int i = 0; i < 2; ++i) { // works again after it was given back
        canvas->copy_layer(id, 5, 3, id, {0, 0, 70, 50});
        model.copy(5, 3, model, {0, 0, 70, 50});
        EXPECT_GT(frames(1), with_layer);
        EXPECT_EQ(frames(310), with_layer);
        EXPECT_TRUE(layer_is(id, model));
    }
    canvas->destroy_layer(id);
    EXPECT_EQ(frames(4), before);
    canvas->set_vsync(true);
}

// What OpenGL has put into the window's own buffer must equal the off-screen composition of read_window: Mesa once drew the pictures there upside
// down, but plain quads and the off-screen ones right. Each frame draws into a layer first, as the game does.
TEST_P(CanvasTest, TheBufferOfTheWindowIsWhatReadWindowReports) {
    if (GetParam().backend != Backend::OpenGL) GTEST_SKIP() << "Vulkan keeps the image of the window to itself";
    constexpr int kW = 160, kH = 100;
    const LayerId layer = canvas->create_layer(kW, kH, 1);
    const TextureId texture = canvas->create_texture(40, 30, PixelFormat::RGBA8, false);
    const auto image = noise.bytes(40 * 30 * 4);
    canvas->update_texture(texture, {0, 0, 40, 30}, image.data(), 40 * 4);
    for (int frame = 0; frame < 8; ++frame) {
        SCOPED_TRACE(frame);
        pump();
        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(window, &w, &h);
        const auto px = noise.bytes(kW * kH * 4);
        if (frame % 4 != 3) canvas->upload_layer(layer, {0, 0, kW, kH}, px.data(), kW * 4, PixelFormat::RGBA8, false);
        const auto filter = frame % 2 ? Filter::Smooth : Filter::Nearest;
        const PresentQuad quads[] = {{.layer = layer, .source = {10, 7, 120.5f, 80.25f}, .dest = {0, 0, float(w), float(h)}, .filter = filter},
                                     {.texture = texture, .source = {0, 0, 40, 30}, .dest = {float(w) - 95, 11, 80, 60}, .filter = filter, .blend = Blend::Alpha}};
        g_window_buffer = {};
        canvas->present(quads);
        ASSERT_EQ(g_window_buffer.w, w);
        int got_w = 0, got_h = 0;
        const auto got = canvas->read_window(got_w, got_h);
        EXPECT_TRUE(same(got, got_w, got_h, g_window_buffer, 1));
    }
    canvas->destroy_layer(layer);
    canvas->destroy_texture(texture);
}

// The compositor's own picture of a full-screen window must equal what read_window reports: proves the way through the
// swapchain, its format and its orientation, with values passed through unchanged.
TEST_P(CanvasTest, TheScreenShowsWhatReadWindowReports) {
    const char* session = std::getenv("PC2_HEADLESS_ID");
    if (!session || !std::strcmp(session, "offscreen") || std::system("command -v spectacle >/dev/null"))
        GTEST_SKIP() << "needs scripts/headless.sh with KWin and spectacle";
    WindowCanvas c = open_canvas(GetParam(), {.title = "full screen", .mode = WindowMode::Borderless}); // next to the shared one
    ASSERT_TRUE(c.canvas) << c.error;
    SDL_SyncWindow(c.window);
    const LayerId id = c.canvas->create_layer(320, 200, 2);
    std::vector<uint32_t> px(320 * 200);
    for (uint32_t y = 0; y < 200; ++y)
        for (uint32_t x = 0; x < 320; ++x) px[y * 320 + x] = 0xff000000u | (x * 4 / 5) | y << 8 | ((x ^ y) & 255) << 16;
    c.canvas->upload_layer(id, {0, 0, 320, 200}, px.data(), 1280, PixelFormat::RGBA8, false);
    const auto picture = std::filesystem::temp_directory_path() / (std::string("pc2-shot-") + session + ".png");
    int w = 0, h = 0;
    SDL_Process* shot = nullptr;
    const char* args[] = {PC2_HEADLESS_SCRIPT, "shot", picture.c_str(), nullptr};
    for (int i = 0; i < 1000; ++i) {
        pump();
        SDL_GetWindowSizeInPixels(c.window, &w, &h);
        const PresentQuad q{.layer = id, .source = {0, 0, 320, 200}, .dest = {0, 0, float(w), float(h)}};
        if (i % 2) c.canvas->upload_layer(id, {0, 0, 320, 200}, px.data(), 1280, PixelFormat::RGBA8, false); // the picture may come from a pass before or not
        c.canvas->present({&q, 1});
        if (i == 30) { ASSERT_TRUE(shot = SDL_CreateProcess(args, false)) << SDL_GetError(); }
        int status = 0;
        if (shot && SDL_WaitProcess(shot, false, &status)) { EXPECT_EQ(status, 0); break; }
        SDL_Delay(5);
    }
    SDL_DestroyProcess(shot);
    const auto got = c.canvas->read_window(w, h);
    SDL_Surface* loaded = SDL_LoadPNG(picture.c_str());
    ASSERT_TRUE(loaded) << SDL_GetError();
    SDL_Surface* rgba = SDL_ConvertSurface(loaded, SDL_PIXELFORMAT_RGBA32);
    Picture want(rgba->w, rgba->h);
    for (int y = 0; y < rgba->h; ++y) std::memcpy(&want.at(0, y), static_cast<uint8_t*>(rgba->pixels) + y * rgba->pitch, size_t(rgba->w) * 4);
    for (uint32_t& v : want.px) v |= 0xff000000u;
    SDL_DestroySurface(rgba);
    SDL_DestroySurface(loaded);
    std::filesystem::remove(picture);
    EXPECT_TRUE(same(got, w, h, want, 0));
    EXPECT_EQ(c.canvas->stats().api_errors, 0u);
    close(c);
}

TEST(Fallback, AutoUsesOpenGLWithoutAVulkanDriverAndSaysWhy) {
    const std::pair<const char*, std::string> saved[] = {{"VK_DRIVER_FILES", std::getenv("VK_DRIVER_FILES") ?: ""}, {"VK_ICD_FILENAMES", std::getenv("VK_ICD_FILENAMES") ?: ""}};
    for (const auto& [name, value] : saved) setenv(name, "/nonexistent.json", 1);
    WindowCanvas c = create_window_and_canvas({.title = "fallback", .hidden = true}, Backend::Auto);
    WindowCanvas none = create_window_and_canvas({.title = "fallback", .hidden = true}, Backend::Vulkan);
    for (const auto& [name, value] : saved) value.empty() ? unsetenv(name) : setenv(name, value.c_str(), 1);
    ASSERT_TRUE(c.canvas) << c.error;
    EXPECT_EQ(c.canvas->stats().backend, "opengl");
    EXPECT_NE(c.error.find("Vulkan: "), std::string::npos) << c.error;
    EXPECT_FALSE(none.canvas);
    EXPECT_FALSE(none.window);
    EXPECT_FALSE(none.error.empty());
    close(c);
}
} // namespace

int main(int argc, char** argv) {
    ::testing::InitGoogleTest(&argc, argv);
    if (GTEST_FLAG_GET(list_tests)) return RUN_ALL_TESTS();
    bool gpu = std::filesystem::exists("/dev/nvidiactl");
    std::error_code ec;
    for (const auto& node : std::filesystem::directory_iterator("/dev/dri", ec)) gpu |= node.path().filename().string().starts_with("renderD");
    if (!gpu && !std::getenv("PC2_TEST_SOFTWARE_GPU")) {
        std::puts("skipped: no GPU render node (set PC2_TEST_SOFTWARE_GPU=1 to test on a software renderer)");
        return 77;
    }
    setenv("PC2_VK_VALIDATION", "1", 0);
    setenv("PC2_GL_DEBUG", "1", 0);
    int result = RUN_ALL_TESTS();
    const auto& all = *::testing::UnitTest::GetInstance();
    if (!result && !all.successful_test_count() && all.skipped_test_count()) result = 77;
    for (auto& [name, c] : canvases()) close(c);
    SDL_Quit();
    return result;
}
