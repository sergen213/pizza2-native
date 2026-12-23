#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>

namespace pc2::formats {
using Bytes = std::span<const uint8_t>;

// Bounds-checked little-endian cursor. A read past the end returns zero and clears ok; later reads keep failing,
// so a parser may check once after a group of fields.
class Reader {
public:
    explicit Reader(Bytes data) : data_(data) {}

    template <class T> T read() {
        T value{};
        if (const Bytes raw = take(sizeof(T)); ok_) std::memcpy(&value, raw.data(), sizeof(T));
        return value;
    }
    Bytes take(size_t count) {
        if (!ok_ || count > data_.size() - pos_) { ok_ = false; return {}; }
        const Bytes out = data_.subspan(pos_, count);
        pos_ += count;
        return out;
    }
    void skip(size_t count) { take(count); }
    size_t remaining() const { return data_.size() - pos_; }
    bool ok() const { return ok_; }

private:
    Bytes data_;
    size_t pos_ = 0;
    bool ok_ = true;
};

// Text in a fixed-size field, up to the first NUL. The bytes after it are uninitialised memory of the original tools.
inline std::string_view fixed_text(Bytes field) {
    if (field.empty()) return {};
    const auto* text = reinterpret_cast<const char*>(field.data());
    return {text, strnlen(text, field.size())};
}
} // namespace pc2::formats
