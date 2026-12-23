#pragma once
// .ani frame sets with their named movement sequences.
#include "formats/sprite.h"

namespace pc2::formats {
struct AnimationFrame {
    int width = 0, height = 0, x = 0, y = 0;
    Bytes data; // empty for frames the engine skips
};

struct AnimationSegment { int first = 0, last = 0, repeats = 0; bool ping_pong = false; };

struct AnimationSequence {
    std::string name;
    std::vector<AnimationSegment> segments; // played in order, first > last plays backwards
    double step_x = 0, step_y = 0;          // map pixels moved per frame
    int fps = 0;
};

struct Animation {
    int version = 0; // 0 = files without the version tag, else 1 or 2
    SpriteInfo info; // shared by all frames; size and position come from the frame
    std::vector<AnimationSequence> sequences;
    std::vector<AnimationFrame> frames;
    Colors colors;

    PixelView pixels(const AnimationFrame& f) const {
        PixelView v = pixel_view(info, f.data);
        v.width = f.width;
        v.height = f.height;
        return v;
    }
};

// The result points into the input.
std::optional<Animation> parse_animation(Bytes file, std::string& error);
} // namespace pc2::formats
