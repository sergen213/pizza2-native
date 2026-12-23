#include "runtime/sync.h"
#include "runtime/guest.h"
#include <condition_variable>
#include <utility>

namespace pc2::guest {
namespace {
std::mutex g_wait_mutex;
std::condition_variable g_wait_cv;
} // namespace

void EventObject::set() { { std::lock_guard l(g_wait_mutex); set_ = true; } g_wait_cv.notify_all(); }
void EventObject::reset() { std::lock_guard l(g_wait_mutex); set_ = false; }

uint32_t ThreadObject::resume() {
    uint32_t before;
    { std::lock_guard l(g_wait_mutex); before = uint32_t(suspended_); if (suspended_) --suspended_; }
    g_wait_cv.notify_all();
    return before;
}
void ThreadObject::wait_resumed() { std::unique_lock l(g_wait_mutex); g_wait_cv.wait(l, [&] { return suspended_ == 0 || has_exited(); }); }
void ThreadObject::finish(uint32_t code) { { std::lock_guard l(g_wait_mutex); done_ = true; code_ = code; } g_wait_cv.notify_all(); }
uint32_t ThreadObject::exit_code() const { std::lock_guard l(g_wait_mutex); return code_; }

uint32_t HandleTable::add(Object* o) {
    std::lock_guard l(mutex_);
    uint32_t i;
    if (!free_.empty()) { i = free_.back(); free_.pop_back(); slots_[i] = o; }
    else { i = uint32_t(slots_.size()); slots_.push_back(o); }
    return 0x40 + i * 4;
}
bool HandleTable::close(uint32_t h) {
    Object* o;
    {
        std::lock_guard l(mutex_);
        const uint32_t i = (h - 0x40) / 4;
        if (h < 0x40 || (h & 3) || i >= slots_.size() || !slots_[i]) return false;
        o = std::exchange(slots_[i], nullptr);
        free_.push_back(i);
    }
    o->release();
    return true;
}
Object* HandleTable::get(uint32_t h) {
    std::lock_guard l(mutex_);
    const uint32_t i = (h - 0x40) / 4;
    if (h < 0x40 || (h & 3) || i >= slots_.size() || !slots_[i]) return nullptr;
    slots_[i]->retain();
    return slots_[i];
}
HandleTable& handles() { static HandleTable t; return t; }

uint32_t wait_objects(std::span<const uint32_t> hs, bool all, uint32_t timeout_ms) {
    std::vector<std::unique_ptr<Object, void (*)(Object*)>> objects;
    for (uint32_t h : hs) {
        objects.emplace_back(handles().get(h), [](Object* o) { if (o) o->release(); });
        if (!objects.back() || !objects.back()->waitable()) return kWaitFailed;
    }
    uint32_t result = kWaitTimeout;
    const auto ready = [&] {
        if (has_exited()) return true;
        if (all) {
            for (auto& o : objects) if (!o->signaled()) return false;
            for (auto& o : objects) o->acquired();
            result = 0;
            return true;
        }
        for (uint32_t i = 0; i < objects.size(); ++i)
            if (objects[i]->signaled()) { objects[i]->acquired(); result = i; return true; }
        return false;
    };
    std::unique_lock l(g_wait_mutex);
    if (timeout_ms == ~0u) g_wait_cv.wait(l, ready);
    else g_wait_cv.wait_for(l, std::chrono::milliseconds(timeout_ms), ready);
    return result;
}
void wake_all_waiters() { { std::lock_guard l(g_wait_mutex); } g_wait_cv.notify_all(); }
} // namespace pc2::guest
