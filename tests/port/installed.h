#pragma once
// Compares a part as it is installed: both copies of the game call the same addresses; in one of them the native functions
// of the part are in place. So arguments, results and the calls between functions are tested as well.
#include "compare.h"
#include <cstring>
#include "port/guest_io.h"
#include "port/map.h"
#include "port/replacement.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/lock.h"
#include "sim/map.h"

namespace pc2::live {
struct StillPorts final : port::MapPorts {
    uint32_t game_ms() override { return guest::call(guest::ref<guest::addr>(0x55c294)); }  // stands still in the copies
};
class Installed {
    template <class Run> auto alone(const Run& run) const {
        // No other thread may be inside these when the copies start: they would wait for ever.
        std::vector<sim::Lock*> locks{&guest::ref<sim::Lock>(guest::ref<guest::addr>(guest::ref<guest::addr>(0x57c5e0) + 0x1c8))}; // of all windows
        if (guest::ref<guest::addr>(0x57c670)) locks.insert(locks.end(), {&sim::game().figures_lock(), &sim::game().drawing_lock(), &ports_->map_lock()}); // not in the main menu
        locks.insert(locks.end(), {&ports_->animation_lock(), &ports_->frames_lock(), &sim::host().list_lock()});
        for (sim::Lock* l : locks) l->enter();
        std::vector<void*> searches;                // for ways, one on every map
        const sim::List& maps = ports_->library().maps();
        for (int32_t i = 0; i < maps.count; ++i) searches.push_back(maps.at<sim::Map>(i)->path_section());
        for (void* s : searches) sim::host().enter(s);
        const auto result = run();
        for (void* s : searches) sim::host().leave(s);
        for (sim::Lock* l : locks) l->leave();
        return result;
    }
public:
    // Installs the part and takes it out again. Call it once per process, before the first comparison.
    explicit Installed(void (*install)()) {
        static StillPorts ports;                    // parts call the native maps
        sim::set_map_ports(ports);
        ports_ = &ports;
        const std::vector<uint8_t> before(guest::ptr<uint8_t>(kCode), guest::ptr<uint8_t>(kCodeEnd));
        install();
        sim::set_map_ports(ports);                  // a part may have set its own
        for (guest::addr a = kCode; a < kCodeEnd; ++a) {
            const uint8_t old = before[a - kCode], now = guest::ref<uint8_t>(a);
            if (old == now) continue;
            changes_.push_back({a, now});
            guest::ref<uint8_t>(a) = old;
        }
    }
    void ignore_scratch(CompareOptions& o) const {
        for (port::MapPorts* const p : {static_cast<port::MapPorts*>(ports_), &port::map_ports()}) {    // the original has these things on its stack
            o.ignore.emplace_back(p->scratch(), p->kScratchBytes);
            o.ignore.emplace_back(p->stream_buffer(), 1u << 16);
        }
    }
    void use() const { for (const auto& c : changes_) guest::ref<uint8_t>(c.at) = c.value; }
    Comparison compare(const std::function<uint32_t()>& run, CompareOptions o = {}) const {
        ignore_scratch(o);
        return alone([&] { return live::compare(run, [&] { use(); return run(); }, o); });
    }
    // See live::unset_fields().
    std::vector<std::pair<guest::addr, uint32_t>> unset_fields(const std::function<uint32_t()>& run, const std::vector<InnerFunction>& inner) const {
        return alone([&] { return live::unset_fields(run, inner); });
    }
private:
    static constexpr guest::addr kCode = 0x401000, kCodeEnd = 0x55c000;
    struct Change { guest::addr at; uint8_t value; };
    std::vector<Change> changes_;
    StillPorts* ports_;
};

// Also the functions that stay original in the game for speed.
inline void install_all(std::span<const port::Replacement> functions) {
    for (const auto& f : functions) port::replace(f.function, f.name, f.expected, f.handler, f.arg_bytes);
}

// The original's file streams, as memory: what is written can be read again. For Compare::replace, both take 8 bytes.
struct Stream {
    static constexpr guest::addr kWrite = 0x54cc2b, kRead = 0x54cbc1;
    static inline std::vector<uint8_t> bytes;
    static inline size_t read_at;
    static void write(guest::Call& c) { const auto* p = guest::ptr<uint8_t>(c.args[0]); bytes.insert(bytes.end(), p, p + c.args[1]); c.r.eax = c.r.ecx; }
    static void read(guest::Call& c) { std::memcpy(guest::ptr(c.args[0]), &bytes.at(read_at), c.args[1]); read_at += c.args[1]; c.r.eax = c.r.ecx; }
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
