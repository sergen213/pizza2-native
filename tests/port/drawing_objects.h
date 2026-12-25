#pragma once
// Surfaces and files to draw with, for the comparisons of the drawing functions.
#include "installed.h"
#include <set>
#include "port/drawing.h"
#include "port/port.h"
#include "port/recipes.h"
#include "sim/archives.h"
#include "sim/surface.h"

namespace pc2::live {
using guest::addr, guest::ptr, guest::ref, guest::thiscall, guest::to_guest, guest::call;

class DrawingCompare : public Compare {
protected:
    static constexpr addr kNew = 0x54e221, kDelete = 0x54dd78;
    static constexpr int32_t kWidth = 330, kHeight = 250, kViewPixelBytes = 3;
    static inline addr display, out;
    static inline addr surface, pixels;             // 16 bits for every pixel
    static inline addr view, view_pixels, changed;  // the view of a map, and what may change in it
    static inline addr results;                     // so that a difference tells which file it was
    static inline uint32_t result_count;
    static constexpr uint32_t kMostResults = 200'000;

    static void install() {
        port::set_system_ports();
        sim::set_drawing_ports(port::drawing_ports());
        install_all(port::drawing_functions());
        install_all(port::map_drawing_functions());
        port::connect_drawing();
    }
    static uint32_t arg(int32_t v) { return uint32_t(v); }
    static addr memory(uint32_t bytes) { const addr a = guest::alloc(bytes); std::memset(ptr(a), 0, bytes); return a; }
    static addr text(const std::string& s) { const addr a = memory(uint32_t(s.size()) + 1); std::memcpy(ptr(a), s.c_str(), s.size() + 1); return a; }
    static void prepare() {
        display = ref<addr>(0x57c5c8);
        out = memory(256);
        results = memory(4 * kMostResults);
        result_count = 0;
        pixels = memory(kWidth * kHeight * 2);
        surface = thiscall(0x539ea0, display);
        thiscall(0x539280, surface, {pixels, arg(kWidth), arg(kHeight), arg(kWidth * 2)});
        view_pixels = memory(kWidth * kHeight * kViewPixelBytes);
        view = thiscall(0x539ea0, display);
        thiscall(0x539280, view, {view_pixels, arg(kWidth), arg(kHeight), arg(kWidth * kViewPixelBytes * 2)});
        changed = thiscall(0x534d60, call(kNew, {24}), {arg(kWidth), arg(kHeight), 15});
        for (const sim::Rect r : {sim::Rect{0, 0, 90, 80}, {120, 10, 121, 240}, {100, 60, 300, 90}, {40, 100, 330, 250}, {0, 200, 60, 250}}) {
            ref<sim::Rect>(out) = r;
            thiscall(0x534e20, changed, {out});
        }
    }
    struct File { addr archives, name; };
    static std::vector<File> files(std::string_view ending) { // of both sets of archives
        std::vector<File> found;
        for (const addr slot : {0x57c5d8u, 0x57c5dcu}) {
            const auto& all = ref<sim::Archives>(ref<addr>(slot));
            std::set<std::string> names;                // without the directory: the game finds that by the ending
            for (int32_t i = 0; i < all.count; ++i)
                for (int32_t k = 0; k < *all.archives[i].count; ++k) {
                    const std::string_view name = all.archives[i].entries[k].name.get();
                    if (name.ends_with(ending)) names.emplace(name.substr(name.find_last_of('\\') + 1));
                }
            for (const std::string& n : names) found.push_back({ref<addr>(slot), text(n)});
        }
        return found;
    }
    // Native code reads files in other portions and never through copies on the game's heap. So the positions in the archives, the C library's
    // buffers and the counters of its locks differ. Results and all static memory of the game still count.
    static CompareOptions other_file_access(bool other_heap) {
        CompareOptions o;
        o.timeout_ms = 230'000;
        constexpr addr kFiles = 0x576788, kFilesEnd = 0x576a08, kLocks = 0x576e70, kHandles = 0x586c20;
        constexpr uint32_t kFileBytes = 0x20, kLockCount = 48, kSectionBytes = 24, kHandlesBytes = 0x480;
        for (const addr slot : {0x57c5d8u, 0x57c5dcu}) {
            auto& all = ref<sim::Archives>(ref<addr>(slot));
            o.ignore.emplace_back(to_guest(&all.lock), sizeof all.lock + sizeof all.open_files);
            o.ignore.emplace_back(to_guest(&all.last_position), 8);
        }
        for (addr f = kFiles; f < kFilesEnd; f += kFileBytes) if (ref<addr>(f + 8)) o.ignore.emplace_back(ref<addr>(f + 8), 0x1000);
        o.ignore.emplace_back(kFiles, kFilesEnd - kFiles);
        for (uint32_t i = 0; i < kLockCount; ++i) if (ref<addr>(kLocks + 4 * i)) o.ignore.emplace_back(ref<addr>(kLocks + 4 * i), kSectionBytes);
        o.ignore.emplace_back(ref<addr>(kHandles), kHandlesBytes);
        if (other_heap) {
            constexpr addr kHeap = 0x10000000;
            o.ignore.emplace_back(kHeap, results - kHeap);
            o.ignore.emplace_back(results + 4 * kMostResults, 0x20000000 - results - 4 * kMostResults);
        }
        return o;
    }
    static void result(uint32_t v) { if (result_count < kMostResults) ref<uint32_t>(results + 4 * result_count++) = v; }
    static uint32_t hash(addr at, size_t bytes) {   // fast: many surfaces
        uint64_t h = 14695981039346656037u, w = 0;
        const uint8_t* p = ptr<uint8_t>(at);
        for (; bytes >= 8; bytes -= 8, p += 8) { std::memcpy(&w, p, 8); h = (h ^ w) * 1099511628211u; h ^= h >> 29; }
        for (; bytes; --bytes) h = (h ^ *p++) * 1099511628211u;
        return uint32_t(h ^ h >> 32);
    }
    static void clear_surface() { std::memset(ptr(pixels), 0x55, size_t(kWidth) * kHeight * 2); }
    static uint32_t surface_hash() { return hash(pixels, size_t(kWidth) * kHeight * 2); }
    static void clear_view() {                      // colours, marks and all lights
        auto* const p = ptr<uint8_t>(view_pixels);
        for (int32_t i = 0; i < kWidth * kHeight; ++i) {
            const uint16_t colour = i % 5 == 0 ? 0xffff : uint16_t(i * 37);
            std::memcpy(p + i * kViewPixelBytes, &colour, 2);
            p[i * kViewPixelBytes + 2] = uint8_t(i * 7);
        }
    }
    static uint32_t view_hash() { return hash(view_pixels, size_t(kWidth) * kHeight * kViewPixelBytes); }
    static void clip(addr s, sim::Rect r) { thiscall(0x539660, s, {arg(r.left), arg(r.top), arg(r.right), arg(r.bottom)}); }
};
} // namespace pc2::live
