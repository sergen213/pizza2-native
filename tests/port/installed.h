#pragma once
// Compares a part as it is installed: both copies of the game call the same addresses; in one of them the native functions
// of the part are in place. So arguments, results and the calls between functions are tested as well.
#include "compare.h"
#include <algorithm>
#include <cstring>
#include "port/guest_io.h"
#include "port/map.h"
#include "port/program_content.h"
#include "port/replacement.h"
#include "sim/archives.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/lock.h"
#include "sim/map.h"

namespace pc2::live {
struct StillPorts final : port::MapPorts {
    uint32_t game_ms() override { return guest::call(guest::ref<guest::addr>(0x55c294)); }  // stands still in the copies
};
class Installed {
public:
    // Prepares the part for the copies; the running game stays as it is. Call it once per process, before the first comparison.
    explicit Installed(void (*install)()) {
        static StillPorts ports;                    // parts call the native maps
        sim::set_map_ports(ports);
        ports_ = &ports;
        port::archive_in_program() = 0x587940;      // the same bytes, see compare_without_program; so pointers into it are the same, too
        collected_ = &changes_;
        guest::collect_code_changes(&changes_);
        install();
        guest::collect_code_changes(nullptr);
        collected_ = nullptr;
        sim::set_map_ports(ports);                  // a part may have set its own
    }
    // While parts are being installed: does a jump begin there, or will it in the copies?
    static bool is_replaced(guest::addr function) {
        return guest::ref<uint8_t>(function) == kJump || (collected_ && std::ranges::contains(*collected_, function, &guest::CodeChange::at));
    }
    void ignore_scratch(CompareOptions& o) const {
        o.ignore.emplace_back(0x57c638, 8);         // count_on_the_way(), 0x48c400, keeps two arguments here, for itself alone
        o.ignore.emplace_back(0x58073c, 16);        // Map::find_view_limits(): the original also stores the limits here, where nobody reads them
        for (port::MapPorts* const p : {static_cast<port::MapPorts*>(ports_), &port::map_ports()}) {    // the original has these things on its stack
            o.ignore.emplace_back(p->scratch(), p->kScratchBytes);
            o.ignore.emplace_back(p->stream_buffer(), 1u << 16);
        }
    }
    void use() const {
        for (const guest::CodeChange& c : changes_) std::memcpy(guest::ptr(c.at), c.bytes.data(), c.bytes.size());
        put_recorders_back();
    }
    Comparison compare(const std::function<uint32_t()>& run, const CompareOptions& o = {}) const { return compare(run, [&] { use(); return run(); }, o); }
    // The calls have to do something: nothing in their place must be noticed.
    Comparison compare_with_nothing(const std::function<uint32_t()>& run, const CompareOptions& o = {}) const { return compare(run, [] { return 0u; }, o); }
private:
    Comparison compare(const std::function<uint32_t()>& run, const std::function<uint32_t()>& other, CompareOptions o) const {
        ignore_scratch(o);
        // No other thread may be inside these when the copies start: they would wait for ever.
        std::vector<sim::Lock*> locks{&guest::ref<sim::Lock>(guest::ref<guest::addr>(guest::ref<guest::addr>(0x57c5e0) + 0x1c8))}; // of all windows
        if (guest::ref<guest::addr>(0x57c670)) locks.insert(locks.end(), {&sim::game().figures_lock(), &sim::game().drawing_lock(), &ports_->map_lock()}); // not in the main menu
        locks.insert(locks.end(), {&ports_->animation_lock(), &ports_->frames_lock(), &sim::host().list_lock()});
        for (sim::Lock* l : locks) l->enter();
        std::vector<void*> searches;                // for ways, one on every map
        const sim::List& maps = ports_->library().maps();
        for (int32_t i = 0; i < maps.count; ++i) searches.push_back(maps.at<sim::Map>(i)->path_section());
        for (void* s : searches) sim::host().enter(s);
        const Comparison c = live::compare(run, other, o);
        for (void* s : searches) sim::host().leave(s);
        for (sim::Lock* l : locks) l->leave();
        return c;
    }
    static constexpr uint8_t kJump = 0xe9;
    static inline const std::vector<guest::CodeChange>* collected_;
    std::vector<guest::CodeChange> changes_;
    StillPorts* ports_;
};

// Native code reads files in other portions than the original, so it takes the locks of the archives and of their files another number of times.
// A comparison ignores how often, and checks at the end of its calls that every one was also left.
struct ArchiveLocks {
    static void ignore(CompareOptions& o) { for (const uint32_t* const l : all()) o.ignore.emplace_back(guest::to_guest(l), uint32_t(sizeof sim::Lock::section)); }
    // A lock gives out numbers and serves them in order: when both counters are equal, nobody holds it.
    static bool are_free() { return std::ranges::all_of(all(), [](const uint32_t* l) { return l[4] == l[5]; }); }
private:
    static std::vector<const uint32_t*> all() {
        constexpr guest::addr kArchives = 0x57c5d8;
        // The C library has 20 files of its own, with locks in a table.
        constexpr guest::addr kFiles = 0x576788, kLocks = 0x576e70;
        constexpr uint32_t kFileBytes = 0x20, kFirstLock = 0x1c;
        const auto& archives = guest::ref<sim::Archives>(guest::ref<guest::addr>(kArchives));
        std::vector<const uint32_t*> locks{guest::ptr<uint32_t>(guest::to_guest(&archives.lock.section))};
        for (int32_t i = 0; i < archives.count; ++i)
            if (archives.archives[i].is_file) locks.push_back(guest::ptr<uint32_t>(guest::ref<guest::addr>(kLocks + 4 * (kFirstLock + (archives.archives[i].file - kFiles) / kFileBytes))));
        // And a table of open files, each with its lock.
        constexpr guest::addr kOpenFiles = 0x586c20;
        constexpr uint32_t kOpenFileBytes = 0x24, kLockOfOpenFile = 0x0c, kMostOpenFiles = 0x20;
        for (uint32_t i = 0; i < kMostOpenFiles; ++i) locks.push_back(guest::ptr<uint32_t>(guest::ref<guest::addr>(kOpenFiles) + i * kOpenFileBytes + kLockOfOpenFile));
        return locks;
    }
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
