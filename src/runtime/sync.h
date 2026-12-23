#pragma once
// Kernel objects behind guest handles: events, threads, files. One lock and one condition variable serve all
// waits; the game has a handful of threads, and this makes WaitForMultipleObjects exact and simple.
#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <span>
#include <vector>

namespace pc2::guest {
class Object {
public:
    virtual ~Object() = default;
    void retain() { refs_.fetch_add(1); }
    void release() { if (refs_.fetch_sub(1) == 1) delete this; }
    virtual bool waitable() const { return false; }
    // Both run under the global wait lock.
    virtual bool signaled() const { return true; }
    virtual void acquired() {}
private:
    std::atomic<int> refs_{1};
};

class EventObject final : public Object {
public:
    EventObject(bool manual, bool initial) : manual_(manual), set_(initial) {}
    void set();
    void reset();
    bool waitable() const override { return true; }
    bool signaled() const override { return set_; }
    void acquired() override { if (!manual_) set_ = false; }
private:
    const bool manual_;
    bool set_;
};

class ThreadObject final : public Object {
public:
    explicit ThreadObject(bool suspended) : suspended_(suspended ? 1 : 0) {}
    uint32_t id = 0;
    uint32_t resume();          // previous suspend count
    void wait_resumed();
    void finish(uint32_t code);
    uint32_t exit_code() const;
    bool waitable() const override { return true; }
    bool signaled() const override { return done_; }
private:
    int suspended_;
    bool done_ = false;
    uint32_t code_ = 0x103;     // STILL_ACTIVE
};

class HandleTable {
public:
    uint32_t add(Object*);                 // takes over the caller's reference
    bool close(uint32_t handle);
    Object* get(uint32_t handle);          // retained, or nullptr
    template <class T> struct Held {
        T* p = nullptr;
        Held(T* q) : p(q) {}
        Held(const Held&) = delete;
        ~Held() { if (p) p->release(); }
        T* operator->() const { return p; }
        explicit operator bool() const { return p; }
    };
    template <class T> Held<T> as(uint32_t handle) {
        Object* o = get(handle);
        T* t = dynamic_cast<T*>(o);
        if (o && !t) o->release();
        return Held<T>(t);
    }
private:
    std::mutex mutex_;
    std::vector<Object*> slots_;
    std::vector<uint32_t> free_;
};
HandleTable& handles();

constexpr uint32_t kWaitTimeout = 0x102, kWaitFailed = 0xffffffff;
// Returns the index of the object that ended the wait (0 for wait-all), kWaitTimeout or kWaitFailed. timeout_ms == ~0 waits forever.
uint32_t wait_objects(std::span<const uint32_t> handles, bool all, uint32_t timeout_ms);
void wake_all_waiters();
} // namespace pc2::guest
