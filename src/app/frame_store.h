#pragma once
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <vector>
#include "game/game.h"

namespace pc2::app {
// Latest complete guest picture (RGB565). The guest thread stores, the main thread takes; neither waits for the other
// longer than one copy.
struct Picture { std::vector<uint16_t> pixels; int width = 0, height = 0; uint64_t sequence = 0; game::View view; };

class FrameStore {
public:
    // Returns false when the pixels equal the previous picture, so unchanged frames are not counted as content.
    bool store(const uint16_t* pixels, int w, int h, int pitch, const game::View& = {});
    // Swaps the newest picture into out if it is newer than out.sequence.
    bool take(Picture& out);
    uint64_t stored() const { return stored_; }   // presents by the game
    uint64_t changed() const { return changed_; } // presents with different content
    bool wait_change(uint64_t after_changed, std::chrono::milliseconds);
private:
    std::mutex mutex_;
    std::condition_variable cv_;
    Picture latest_;
    std::atomic<uint64_t> stored_{0}, changed_{0};
};
} // namespace pc2::app
