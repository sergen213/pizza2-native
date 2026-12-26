#pragma once
#include <string>
#include <vector>
#include "renderer/canvas.h"

struct SDL_Surface;
struct SDL_Renderer;
namespace pc2::app {
// Text lines and, for developers, a frame-time graph, drawn in software with SDL's debug font and shown as one texture.
class Overlay {
public:
    static constexpr int kLetter = 8;                 // its width
    Overlay(int width, int height) : width_(width), height_(height) {}
    ~Overlay();
    void update(Canvas&, const std::vector<std::string>& lines, const std::vector<float>& frame_ms); // UTF-8; the font has only ASCII
    PresentQuad quad(double x, double y, double scale) const;
    int width() const { return width_; }
    int height() const { return used_height_; }       // without a graph only as high as the lines
    TextureId texture() const { return texture_; }
    void release(Canvas&);
private:
    int width_, height_, used_height_ = 0;
    SDL_Surface* surface_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    TextureId texture_ = 0;
};
std::vector<std::string> wrap(std::string_view text, size_t columns);
} // namespace pc2::app
