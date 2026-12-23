#pragma once
#include <string>
#include <vector>
#include "renderer/canvas.h"

struct SDL_Surface;
struct SDL_Renderer;
namespace pc2::app {
// Developer overlay: text lines and a frame-time graph, drawn in software with SDL's debug font and shown as one texture.
class Overlay {
public:
    ~Overlay();
    void update(Canvas&, const std::vector<std::string>& lines, const std::vector<float>& frame_ms);
    PresentQuad quad(double scale) const;
    TextureId texture() const { return texture_; }
    void release(Canvas&);
private:
    SDL_Surface* surface_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    TextureId texture_ = 0;
};
} // namespace pc2::app
