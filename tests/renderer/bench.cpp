// CPU and GPU time per presented frame under the expected load. Run it through scripts/headless.sh:
//   scripts/headless.sh --size 3840x2160 build/.../pc2_renderer_bench [frames]
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>
#include "core/log.h"
#include "renderer/canvas.h"

using namespace pc2;
using Clock = std::chrono::steady_clock;

namespace {
constexpr int kGuestW = 1066, kGuestH = 600, kScale = 4, kTextures = 400, kSprites = 3000;

double percentile(std::vector<double> v, double p) {
    std::ranges::sort(v);
    return v[size_t(p * double(v.size() - 1))];
}

struct Scene {
    const char* name;
    int sprites;
    bool upload, smooth, copies;
};

bool run(Backend backend, int frames) {
    WindowCanvas c = create_window_and_canvas({.title = "bench", .mode = WindowMode::Borderless, .vsync = false}, backend);
    if (!c.canvas) {
        std::printf("%s: %s\n", backend == Backend::Vulkan ? "vulkan" : "opengl", c.error.c_str());
        return false;
    }
    SDL_SyncWindow(c.window);
    Canvas& canvas = *c.canvas;
    std::mt19937 rng(1);
    std::vector<uint32_t> art(256 * 256);
    for (size_t i = 0; i < art.size(); ++i) art[i] = uint32_t(rng()) | (i % 256 > 20 && i % 256 < 236 ? 0xff000000u : 0);
    std::vector<TextureId> textures;
    for (int i = 0; i < kTextures; ++i) { // 4x art of 64x64 guest pixels
        textures.push_back(canvas.create_texture(256, 256, PixelFormat::BGRA8, true));
        canvas.update_texture(textures.back(), {0, 0, 256, 256}, art.data(), 1024);
    }
    const LayerId back = canvas.create_layer(kGuestW, kGuestH, kScale), primary = canvas.create_layer(kGuestW, kGuestH, kScale);
    std::vector<uint16_t> guest(size_t(kGuestW * kGuestH));
    for (auto& v : guest) v = uint16_t(rng());
    std::vector<SpriteDraw> sprites;
    for (int i = 0; i < kSprites; ++i)
        sprites.push_back({.texture = textures[rng() % kTextures], .source = {0, 0, 256, 256},
                           .dest = {float(rng() % kGuestW), float(rng() % kGuestH), 40, 40},
                           .clip = {0, 0, kGuestW, i % 2 ? kGuestH : kGuestH - 100}, .blend = i % 8 ? Blend::Alpha : Blend::Multiply});
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(c.window, &w, &h);
    const RendererStats info = canvas.stats();
    std::printf("%s (%s), window %dx%d, layers %dx%d, %.0f MB of images\n", info.backend.c_str(), info.device.c_str(), w, h, kGuestW * kScale,
                kGuestH * kScale, double(info.texture_bytes) / 1e6);
    std::printf("  %-44s %9s %9s %9s %9s %6s\n", "", "CPU ms", "CPU p99", "GPU ms", "frame ms", "draws");
    const Scene scenes[] = {{"present only", 0, false, false, false},
                            {"full guest upload", 0, true, false, false},
                            {"full guest upload, smooth", 0, true, true, false},
                            {"full-screen copy + scroll", 0, false, false, true},
                            {"3000 sprites", kSprites, false, false, false},
                            {"upload + 3000 sprites + copies", kSprites, true, false, true}};
    for (const Scene& s : scenes) {
        std::vector<double> cpu, gpu;
        const auto start = Clock::now();
        for (int i = 0; i < frames + 20; ++i) {
            SDL_Event e;
            while (SDL_PollEvent(&e)) {}
            const auto t0 = Clock::now();
            if (s.upload) canvas.upload_layer(back, {0, 0, kGuestW, kGuestH}, guest.data(), kGuestW * 2, PixelFormat::RGB565, s.smooth);
            if (s.sprites) canvas.draw(back, sprites);
            if (s.copies) {
                canvas.copy_layer(back, 0, 0, back, {2, 0, kGuestW - 2, kGuestH});
                canvas.copy_layer(primary, 0, 0, back, {0, 0, kGuestW, kGuestH});
            }
            const auto t1 = Clock::now();
            const PresentQuad q{.layer = s.copies ? primary : back, .source = {0, 0, kGuestW, kGuestH}, .dest = {0, 0, float(w), float(h)}};
            canvas.present({&q, 1});
            if (i < 20) continue; // warm up
            cpu.push_back(std::chrono::duration<double, std::milli>(Clock::now() - t0).count());
            gpu.push_back(canvas.stats().gpu_ms);
            (void)t1;
        }
        const double total = std::chrono::duration<double, std::milli>(Clock::now() - start).count() / (frames + 20);
        std::printf("  %-44s %9.3f %9.3f %9.3f %9.3f %6u\n", s.name, percentile(cpu, 0.5), percentile(cpu, 0.99), percentile(gpu, 0.5), total,
                    canvas.stats().draws);
    }
    c.canvas.reset();
    SDL_DestroyWindow(c.window);
    return true;
}
} // namespace

int main(int argc, char** argv) {
    const int frames = argc > 1 ? std::atoi(argv[1]) : 300;
    log::set_level(log::Level::Warn);
    const bool vulkan = run(Backend::Vulkan, frames), opengl = run(Backend::OpenGL, frames);
    SDL_Quit();
    return vulkan && opengl ? 0 : 1;
}
