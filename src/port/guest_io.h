#pragma once
#include <cstring>
#include "runtime/internal.h"
#include "sim/stream.h"

namespace pc2::port {
// The original returns float and double in st(0). Call take_float() right after the call, give_float() last in a handler.
inline double take_float() { double v; asm volatile("fstpl %0" : "=m"(v)); return v; }
inline void give_float(double v) { asm volatile("fldl %0" : : "m"(v)); }
inline uint32_t float_bits(float v) { uint32_t w; std::memcpy(&w, &v, 4); return w; }
inline float float_argument(uint32_t w) { float v; std::memcpy(&v, &w, 4); return v; }

// Memory of the calling thread that original code can reach, for results through pointers: the far end of its stack.
template <class T> T& scratch(uint32_t offset = 0) { return guest::ref<T>(guest::current()->stack_base + 0x1000 + offset); }
constexpr uint32_t kScratchBytes = 0x1000;

// The original's file streams.
class FileWriter final : public sim::Writer {
public:
    explicit FileWriter(guest::addr stream) : stream_(stream) {}
    void write(const void* from, uint32_t bytes) override {
        const bool reachable = reinterpret_cast<uintptr_t>(from) < guest::kArenaEnd;
        if (!reachable) std::memcpy(&scratch<uint8_t>(), from, bytes); // values, never bigger than the scratch memory
        guest::thiscall(0x54cc2b, stream_, {guest::to_guest(reachable ? from : &scratch<uint8_t>()), bytes});
    }
private:
    guest::addr stream_;
};
class FileReader final : public sim::Reader {
public:
    explicit FileReader(guest::addr stream) : stream_(stream) {}
    void read(void* to, uint32_t bytes) override {
        const bool reachable = reinterpret_cast<uintptr_t>(to) < guest::kArenaEnd;
        guest::thiscall(0x54cbc1, stream_, {guest::to_guest(reachable ? to : &scratch<uint8_t>()), bytes});
        if (!reachable) std::memcpy(to, &scratch<uint8_t>(), bytes);
    }
    void fail() override { // ios::setstate(badbit)
        using guest::ref;
        const guest::addr ios = stream_ + ref<uint32_t>(ref<guest::addr>(stream_) + 4);
        const bool locked = ref<int32_t>(ios + 0x34) < 0;
        if (locked) guest::call(0x54d35c, {ios + 0x38});
        ref<uint32_t>(ios + 8) = 4;
        if (locked) guest::call(0x54d367, {ios + 0x38});
    }
private:
    guest::addr stream_;
};
} // namespace pc2::port
