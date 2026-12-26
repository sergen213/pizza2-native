#pragma once
#include "compare.h"
#include "sim/archives.h"

namespace pc2::live {
// Native code reads files in other portions and never through copies on the game's heap. So the positions in the archives, the C library's
// buffers and the counters of its locks differ. What was read still counts.
inline void ignore_file_access(CompareOptions& o) {
    using guest::addr, guest::ref;
    constexpr addr kFiles = 0x576788, kFilesEnd = 0x576a08, kLocks = 0x576e70, kHandles = 0x586c20;
    constexpr uint32_t kFileBytes = 0x20, kLockCount = 48, kSectionBytes = 24, kHandlesBytes = 0x480;
    for (const addr slot : {0x57c5d8u, 0x57c5dcu}) {
        if (!ref<addr>(slot)) continue;
        auto& all = ref<sim::Archives>(ref<addr>(slot));
        o.ignore.emplace_back(guest::to_guest(&all.lock), sizeof all.lock + sizeof all.open_files);
        o.ignore.emplace_back(guest::to_guest(&all.last_position), 8);
    }
    for (addr f = kFiles; f < kFilesEnd; f += kFileBytes) if (ref<addr>(f + 8)) o.ignore.emplace_back(ref<addr>(f + 8), 0x1000);
    o.ignore.emplace_back(kFiles, kFilesEnd - kFiles);
    for (uint32_t i = 0; i < kLockCount; ++i) if (ref<addr>(kLocks + 4 * i)) o.ignore.emplace_back(ref<addr>(kLocks + 4 * i), kSectionBytes);
    o.ignore.emplace_back(ref<addr>(kHandles), kHandlesBytes);
}
} // namespace pc2::live
