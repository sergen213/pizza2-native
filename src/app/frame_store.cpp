#include "app/frame_store.h"
#include <cstring>

namespace pc2::app {
bool FrameStore::store(const uint16_t* pixels, int w, int h, int pitch, const game::View& view) {
    ++stored_;
    std::lock_guard l(mutex_);
    const size_t row = size_t(w) * 2;
    bool different = latest_.width != w || latest_.height != h;
    const bool moved = latest_.view != view; // the same pixels can be shown differently after a scene change
    latest_.view = view;
    if (different) { latest_.pixels.assign(size_t(w) * size_t(h), 0); latest_.width = w; latest_.height = h; }
    for (int y = 0; y < h; ++y) {
        uint16_t* to = latest_.pixels.data() + size_t(y) * size_t(w);
        if (!different && std::memcmp(to, pixels + y * pitch, row) == 0) continue;
        different = true;
        std::memcpy(to, pixels + y * pitch, row);
    }
    if (!different && !moved) return false;
    latest_.sequence = ++changed_;
    cv_.notify_all();
    return true;
}
bool FrameStore::take(Picture& out) {
    std::lock_guard l(mutex_);
    if (latest_.sequence == out.sequence) return false;
    out.pixels = latest_.pixels; // same size after the first frame, so no allocation
    out.width = latest_.width; out.height = latest_.height; out.sequence = latest_.sequence; out.view = latest_.view;
    return true;
}
bool FrameStore::wait_change(uint64_t after, std::chrono::milliseconds t) {
    std::unique_lock l(mutex_);
    return cv_.wait_for(l, t, [&] { return latest_.sequence > after; });
}
} // namespace pc2::app
