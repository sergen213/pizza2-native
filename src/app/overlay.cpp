#include "app/overlay.h"
#include <SDL3/SDL.h>
#include <algorithm>

namespace pc2::app {
namespace { constexpr int kW = 400, kH = 200; }
Overlay::~Overlay() { SDL_DestroyRenderer(renderer_); SDL_DestroySurface(surface_); }
void Overlay::release(Canvas& c) { if (texture_) c.destroy_texture(texture_); texture_ = 0; }
void Overlay::update(Canvas& canvas, const std::vector<std::string>& lines, const std::vector<float>& ms) {
    if (!surface_) {
        surface_ = SDL_CreateSurface(kW, kH, SDL_PIXELFORMAT_RGBA32);
        renderer_ = SDL_CreateSoftwareRenderer(surface_);
    }
    if (!renderer_) return;
    if (!texture_) texture_ = canvas.create_texture(kW, kH, PixelFormat::RGBA8, false);
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 170);
    SDL_RenderClear(renderer_);
    SDL_SetRenderDrawColor(renderer_, 255, 255, 255, 255);
    float y = 6;
    for (const auto& l : lines) { SDL_RenderDebugText(renderer_, 6, y, l.c_str()); y += 11; }
    const size_t n = std::min<size_t>(ms.size(), kW - 12);
    for (size_t i = 0; i < n; ++i) {
        const float v = ms[ms.size() - n + i], h = std::min(v * 2, 50.f);
        SDL_SetRenderDrawColor(renderer_, v > 17 ? 255 : 90, v > 34 ? 60 : 220, 90, 255);
        SDL_RenderLine(renderer_, 6 + float(i), kH - 6 - h, 6 + float(i), kH - 6);
    }
    SDL_RenderPresent(renderer_);
    canvas.update_texture(texture_, {0, 0, kW, kH}, surface_->pixels, size_t(surface_->pitch));
}
PresentQuad Overlay::quad(double scale) const {
    PresentQuad q;
    q.texture = texture_;
    q.source = {0, 0, kW, kH};
    q.dest = {float(8 * scale), float(8 * scale), float(kW * scale), float(kH * scale)};
    q.blend = Blend::Alpha;
    q.filter = Filter::Nearest;
    return q;
}
} // namespace pc2::app
