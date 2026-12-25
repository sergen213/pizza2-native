#pragma once
#include <algorithm>
#include "sim/archives.h"

namespace pc2::sim {
// A file of the archives, open as long as this exists.
class ArchiveFile {
public:
    ArchiveFile(Archives& a, const char* name) : archives_(a), file_(*name ? a.open(name) : nullptr) {}
    ~ArchiveFile() { if (file_) archives_.close(*file_); }
    ArchiveFile(const ArchiveFile&) = delete;
    explicit operator bool() const { return file_; }
    uint32_t bytes() const { return file_->bytes; }
    uint32_t position() const { return file_->position; }
    void seek(uint32_t position) { file_->position = std::min(position, file_->bytes); }
    void skip(uint32_t count) { seek(file_->position + count); }
    void read(void* to, uint32_t count) { archives_.read(static_cast<uint8_t*>(to), count, *file_); }
    template <class T> T get() { T value{}; read(&value, sizeof value); return value; }
private:
    Archives& archives_;
    OpenFile* const file_;
};
} // namespace pc2::sim
