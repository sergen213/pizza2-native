#pragma once
// High-resolution mirror of the game's software drawing (docs/draw-hooks.md). Hooks on the drawing functions record
// what is drawn, in order, per destination; the main thread replays it on GPU layers at `scale` times the guest
// resolution, using replacement art where available. The original code always runs too, so guest state and pixel
// reads are unaffected, and anything the recorder cannot express is uploaded from the guest's own pixels.
#include <filesystem>
#include <string>
#include "renderer/canvas.h"

namespace pc2::mirror {
struct Options { std::filesystem::path art_dir; int screen_width = 800, screen_height = 600; bool verify = false; };
bool install(const Options&, std::string& error);     // before the game starts

// Guest thread: called by DirectDraw when the primary changed; publishes everything recorded so far as one frame.
void publish_frame(const uint16_t* pixels, int pitch);

struct Stats { uint64_t frames = 0, draws = 0, replaced = 0, uploads = 0, fallbacks = 0; double replay_ms = 0; std::string mismatch; };
// Main thread.
class Player {
public:
    Player(Canvas&, int scale);
    ~Player();
    LayerId update();                                 // replays newly published frames; returns the screen layer (0 = nothing yet)
    int scale() const;
    Stats stats() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace pc2::mirror
