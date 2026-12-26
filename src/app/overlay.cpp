#include "app/overlay.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <utility>

namespace pc2::app {
namespace {
constexpr int kLine = 11;
std::string ascii(std::string_view s) {
    static constexpr std::pair<std::string_view, std::string_view> letters[] = {
        {"ä", "ae"}, {"ö", "oe"}, {"ü", "ue"}, {"Ä", "Ae"}, {"Ö", "Oe"}, {"Ü", "Ue"}, {"ß", "ss"}, {"ç", "c"}, {"Ç", "C"}, {"ş", "s"}, {"Ş", "S"}, {"ğ", "g"}, {"Ğ", "G"}, {"ı", "i"}, {"İ", "I"},
        {"é", "e"}, {"è", "e"}, {"ê", "e"}, {"á", "a"}, {"à", "a"}, {"â", "a"}, {"í", "i"}, {"ì", "i"}, {"ó", "o"}, {"ò", "o"}, {"ô", "o"}, {"ú", "u"}, {"ù", "u"}, {"ñ", "n"},
        {"’", "'"}, {"‘", "'"}, {"“", "\""}, {"”", "\""}, {"„", "\""}, {"–", "-"}, {"—", "-"}, {"…", "..."}, {"€", "EUR"}, {"\u00a0", " "}};
    std::string out;
    while (!s.empty()) {
        if (static_cast<unsigned char>(s[0]) < 0x80) { out += s[0]; s.remove_prefix(1); continue; }
        const auto known = std::ranges::find_if(letters, [&](const auto& l) { return s.starts_with(l.first); });
        if (known != std::end(letters)) { out += known->second; s.remove_prefix(known->first.size()); continue; }
        do s.remove_prefix(1); while (!s.empty() && (s[0] & 0xc0) == 0x80);
    }
    return out;
}
} // namespace
std::vector<std::string> wrap(std::string_view text, size_t columns) {
    std::vector<std::string> out;
    const std::string all = ascii(text);
    for (std::string_view rest = all; !rest.empty();) {
        size_t end = rest.size() <= columns ? rest.size() : rest.rfind(' ', columns);
        if (end == rest.npos || end == 0) end = columns;
        out.emplace_back(rest.substr(0, end));
        rest.remove_prefix(end);
        rest.remove_prefix(std::min(rest.find_first_not_of(' '), rest.size()));
    }
    return out;
}
Overlay::~Overlay() { SDL_DestroyRenderer(renderer_); SDL_DestroySurface(surface_); }
void Overlay::release(Canvas& c) { if (texture_) c.destroy_texture(texture_); texture_ = 0; }
void Overlay::update(Canvas& canvas, const std::vector<std::string>& lines, const std::vector<float>& ms) {
    if (!surface_) {
        surface_ = SDL_CreateSurface(width_, height_, SDL_PIXELFORMAT_RGBA32);
        renderer_ = SDL_CreateSoftwareRenderer(surface_);
    }
    if (!renderer_) return;
    if (!texture_) texture_ = canvas.create_texture(width_, height_, PixelFormat::RGBA8, false);
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 170);
    SDL_RenderClear(renderer_);
    SDL_SetRenderDrawColor(renderer_, 255, 255, 255, 255);
    float y = 6;
    for (const auto& l : lines) { SDL_RenderDebugText(renderer_, 6, y, ascii(l).c_str()); y += kLine; }
    used_height_ = ms.empty() ? std::min(int(y) + 3, height_) : height_;
    const size_t n = std::min(ms.size(), size_t(width_ - 12));
    for (size_t i = 0; i < n; ++i) {
        const float v = ms[ms.size() - n + i], h = std::min(v * 2, 50.f);
        SDL_SetRenderDrawColor(renderer_, v > 17 ? 255 : 90, v > 34 ? 60 : 220, 90, 255);
        SDL_RenderLine(renderer_, 6 + float(i), float(height_ - 6) - h, 6 + float(i), float(height_ - 6));
    }
    SDL_RenderPresent(renderer_);
    canvas.update_texture(texture_, {0, 0, width_, height_}, surface_->pixels, size_t(surface_->pitch));
}
PresentQuad Overlay::quad(double x, double y, double scale) const {
    PresentQuad q;
    q.texture = texture_;
    q.source = {0, 0, float(width_), float(used_height_)};
    q.dest = {float(x), float(y), float(width_ * scale), float(used_height_ * scale)};
    q.blend = Blend::Alpha;
    q.filter = Filter::Nearest;
    return q;
}
} // namespace pc2::app
