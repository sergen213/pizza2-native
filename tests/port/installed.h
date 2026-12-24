#pragma once
// Compares a part as it is installed: both copies of the game call the same addresses; in one of them the native functions
// of the part are in place. So arguments, results and the calls between functions are tested as well.
#include "compare.h"
#include <cstring>
#include "port/guest_io.h"

namespace pc2::live {
class Installed {
public:
    // Installs the part and takes it out again. Call it once per process, before the first comparison.
    explicit Installed(void (*install)()) {
        const std::vector<uint8_t> before(guest::ptr<uint8_t>(kCode), guest::ptr<uint8_t>(kCodeEnd));
        install();
        for (guest::addr a = kCode; a < kCodeEnd; ++a) {
            const uint8_t old = before[a - kCode], now = guest::ref<uint8_t>(a);
            if (old == now) continue;
            changes_.push_back({a, now});
            guest::ref<uint8_t>(a) = old;
        }
    }
    void use() const { for (const auto& c : changes_) guest::ref<uint8_t>(c.at) = c.value; }
    Comparison compare(const std::function<uint32_t()>& run, const CompareOptions& o = {}) const {
        return live::compare(run, [&] { use(); return run(); }, o);
    }
private:
    static constexpr guest::addr kCode = 0x401000, kCodeEnd = 0x55c000;
    struct Change { guest::addr at; uint8_t value; };
    std::vector<Change> changes_;
};

// Joins results into one number.
class Hash {
public:
    void add(uint32_t v) { value_ = (value_ ^ v) * 16777619; }
    void add(double v) { uint64_t w; std::memcpy(&w, &v, 8); add(uint32_t(w)); add(uint32_t(w >> 32)); }
    void add_bytes(const void* p, size_t n) { for (size_t i = 0; i < n; ++i) add(uint32_t(static_cast<const uint8_t*>(p)[i])); }
    uint32_t value() const { return value_; }
private:
    uint32_t value_ = 2166136261;
};

inline double float_call(guest::addr function, uint32_t self, std::initializer_list<uint32_t> args = {}) {
    guest::thiscall(function, self, args);
    return port::take_float();
}
inline void seed(uint32_t s) { guest::call(0x54f0d5, {s}); }    // the random numbers of the calling thread
} // namespace pc2::live
