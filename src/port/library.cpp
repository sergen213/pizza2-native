// The functions of the C library and other small helpers that native code still calls by their number. With the original program its own run: both sides
// share their memory and open files.
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <vector>
#include "port/guest_io.h"
#include "port/startup.h"
#include "port/system.h"
#include "sim/host.h"
#include "sim/random.h"
#include "win32/internal.h"

namespace pc2::port {
using namespace guest;
namespace {
constexpr addr kCreateFile = 0x55c098, kSetFilePointer = 0x55c0a4, kCloseHandle = 0x55c0a8, kWriteFile = 0x55c124, kReadFile = 0x55c12c, kDeleteFile = 0x55c134;

// ---- files: through the system's functions, which replace a saved game only when it is complete -----------------------------------------------
class File {
public:
    static std::unique_ptr<File> open(addr path, bool writes) {
        constexpr uint32_t kRead = 0x80000000, kWrite = 0x40000000, kShared = 3, kOnlyExisting = 3, kNew = 2, kNormal = 0x80, kFailed = uint32_t(-1);
        const uint32_t handle = system_call(kCreateFile, {path, writes ? kWrite : kRead, kShared, 0, writes ? kNew : kOnlyExisting, kNormal, 0});
        return handle == kFailed ? nullptr : std::unique_ptr<File>(new File(handle, writes));
    }
    ~File() {
        flush();
        system_call(kCloseHandle, {handle_});
        guest::free(buffer_);
    }
    File(const File&) = delete;
    File& operator=(const File&) = delete;

    uint32_t read(addr to, uint32_t bytes) {                // returns what there was
        uint32_t done = 0;
        while (done < bytes) {
            const uint32_t left = bytes - done, in_buffer = position_ - begin_;
            if (position_ >= begin_ && in_buffer < filled_) {
                const uint32_t n = std::min(left, filled_ - in_buffer);
                std::memcpy(ptr(to + done), ptr(buffer_ + in_buffer), n);
                done += n;
                position_ += n;
                continue;
            }
            const bool direct = left >= kBytes;
            const uint32_t n = transfer(kReadFile, position_, direct ? to + done : buffer_, direct ? left : kBytes);
            if (!n) break;
            if (direct) { done += n; position_ += n; }
            else { begin_ = position_; filled_ = n; }
        }
        return done;
    }
    bool write(addr from, uint32_t bytes) {
        if (position_ != begin_ + filled_ || filled_ + bytes > kBytes) {
            flush();
            begin_ = position_;
        }
        if (bytes > kBytes) works_ &= transfer(kWriteFile, position_, from, bytes) == bytes;
        else {
            std::memcpy(ptr(buffer_ + filled_), ptr(from), bytes);
            filled_ += bytes;
        }
        position_ += bytes;
        if (bytes > kBytes) begin_ = position_;
        return works_;
    }
    void seek(uint32_t position) { position_ = position; }
    uint32_t position() const { return position_; }
    uint32_t size() { return system_call(kSetFilePointer, {handle_, 0, 0, kFromEnd}); }
private:
    static constexpr uint32_t kBytes = 1u << 16, kFromBegin = 0, kFromEnd = 2;
    File(uint32_t handle, bool writes) : handle_(handle), writes_(writes), buffer_(alloc(kBytes, false)) {}
    uint32_t transfer(SystemFunction function, uint32_t position, addr memory, uint32_t bytes) {
        const StackMemory done(4);
        ref<uint32_t>(done.at()) = 0;
        system_call(kSetFilePointer, {handle_, position, 0, kFromBegin});
        return system_call(function, {handle_, memory, bytes, done.at(), 0}) ? ref<uint32_t>(done.at()) : 0;
    }
    void flush() {
        if (!writes_) return;
        if (filled_) works_ &= transfer(kWriteFile, begin_, buffer_, filled_) == filled_;
        filled_ = 0;
    }
    const uint32_t handle_;
    const bool writes_;
    const addr buffer_;
    uint32_t position_ = 0, begin_ = 0, filled_ = 0;        // the buffer has filled_ bytes of the file from begin_ on
    bool works_ = true;
};
// Open files by number, which starts at 1.
std::mutex g_mutex;
std::vector<std::unique_ptr<File>> g_files;
uint32_t keep(std::unique_ptr<File> f) {
    if (!f) return 0;
    const std::lock_guard lock(g_mutex);
    auto free = std::ranges::find_if(g_files, [](const auto& used) { return !used; });
    if (free == g_files.end()) free = g_files.emplace(g_files.end());
    *free = std::move(f);
    return uint32_t(free - g_files.begin()) + 1;
}
File& file(uint32_t number) {
    const std::lock_guard lock(g_mutex);
    return *g_files.at(number - 1);
}
void close(uint32_t number) {
    std::unique_ptr<File> f;
    if (number) {
        const std::lock_guard lock(g_mutex);
        f = std::move(g_files.at(number - 1));
    }
}

// ---- streams: only as much of the original's classes as native code looks at ------------------------------------------------------------------------
struct Stream {
    addr table;                                             // of offsets: the second one leads to the base
    uint32_t file;
    struct Base {
        addr table;                                         // the first function deletes the stream
        addr buffer;                                        // what it has at kHandle is -1 when the file could not be opened
        uint32_t state;
        uint32_t unused[10];
        int32_t is_shared;                                  // negative: with a lock
    } base;
};
static_assert(offsetof(Stream::Base, is_shared) == 0x34 && sizeof(Stream) <= 0x58);
constexpr uint32_t kFailed = 2, kHandle = 0x4c;
void create_stream(addr at, bool writes, addr path) {
    static const addr offsets = [] { const addr a = alloc(8); ref<uint32_t>(a + 4) = offsetof(Stream, base); return a; }();
    static const addr functions = [] {
        const addr a = alloc(4);
        ref<addr>(a) = make_thunk("delete stream", [](Call& c) {
            const addr stream = c.r.ecx - uint32_t(offsetof(Stream, base));
            close(ref<Stream>(stream).file);
            if (c.args[0] & 1) sim::host().release(ptr(stream));
            c.r.eax = c.r.ecx;
        }, 4);
        return a;
    }();
    static const addr opened = alloc(kHandle + 4), not_opened = [] { const addr a = alloc(kHandle + 4); ref<int32_t>(a + kHandle) = -1; return a; }();
    Stream& s = ref<Stream>(at);
    s = {};
    s.table = offsets;
    s.file = keep(File::open(path, writes));
    s.base.table = functions;
    s.base.buffer = s.file ? opened : not_opened;
    s.base.state = s.file ? 0 : kFailed;
}
Stream& stream(const Call& c) { return ref<Stream>(c.r.ecx); }
template <bool kWrites> void open_stream(Call& c) { create_stream(c.r.ecx, kWrites, c.args[0]); c.r.eax = c.r.ecx; }
void read_stream(Call& c) {
    Stream& s = stream(c);
    if (!s.base.state && file(s.file).read(c.args[0], c.args[1]) != c.args[1]) s.base.state = kFailed;
    c.r.eax = c.r.ecx;
}
void write_stream(Call& c) {
    Stream& s = stream(c);
    if (!s.base.state && !file(s.file).write(c.args[0], c.args[1])) s.base.state = kFailed;
    c.r.eax = c.r.ecx;
}
void position_of_stream(Call& c) { c.r.eax = stream(c).base.state ? uint32_t(-1) : file(stream(c).file).position(); }
void move_stream(Call& c) {
    if (!stream(c).base.state) file(stream(c).file).seek(c.args[0]);
    c.r.eax = c.r.ecx;
}

// ---- the rest ---------------------------------------------------------------------------------------------------------------------------------------
addr thread_data() {                                        // of the calling thread; native code wants the state of its random numbers
    constexpr uint32_t kRandomState = 0x14;
    thread_local const struct Data {
        addr at = alloc(kRandomState + 4);
        Data() { ref<uint32_t>(at + kRandomState) = sim::Random::kFirstState; }
        ~Data() { guest::free(at); }
    } data;
    return data.at;
}
void print(addr to, addr text, const uint32_t* arguments) { std::strcpy(ptr<char>(to), format(ptr<char>(text), arguments).c_str()); }

constexpr std::array<uint8_t, 5> kNothing{};                // there is no original to check
constexpr Replacement kFunctions[] = {
    {0x54e221, "new",                kNothing, [](Call& c) { c.r.eax = alloc(c.args[0]); }, 0, true},      // cleared: the original never sets some fields
    {0x54dd78, "delete",             kNothing, [](Call& c) { guest::free(c.args[0]); }, 0, true},
    {0x552398, "data of the thread", kNothing, [](Call& c) { c.r.eax = thread_data(); }, 0, true},
    {0x54f167, "start thread",       kNothing, [](Call& c) { c.r.eax = create_thread(c.args[0], c.args[2], c.args[1], false, nullptr); }, 0, true},
    // The game's class for a key of the registry. There is only one key: the settings.
    {0x4031b0, "open settings",  kNothing, [](Call& c) { c.r.eax = 1; }, 8, true},
    {0x4032e0, "close settings", kNothing, [](Call&) {}, 0, true},
    {0x403200, "read setting",   kNothing, [](Call& c) {      // (name, where to put the size): the caller deletes the value
        constexpr uint32_t kLargest = 0x1000;
        const addr value = alloc(kLargest);
        const uint32_t bytes = win32::read_setting(ptr<char>(c.args[0]), ptr(value), kLargest);
        if (!bytes) guest::free(value);
        ref<uint32_t>(c.args[1]) = bytes;
        c.r.eax = bytes ? value : 0;
    }, 8, true},
    {0x4032a0, "write setting",   kNothing, [](Call& c) { win32::write_setting(ptr<char>(c.args[0]), ptr(c.args[1]), c.args[2]); }, 12, true},
    {0x48e0a0, "nothing", kNothing, [](Call&) {}, 0, true},     // the compiler made one of all empty functions; the window "please wait" has it for its events
    {0x54de25, "call at the end", kNothing, [](Call& c) { c.r.eax = 0; }, 0, true},     // nothing outlives the process
    {0x54dd83, "sprintf",         kNothing, [](Call& c) { print(c.args[0], c.args[1], c.args + 2); }, 0, true},
    {0x54f084, "vsprintf",        kNothing, [](Call& c) { print(c.args[0], c.args[1], ptr<uint32_t>(c.args[2])); }, 0, true},

    {0x54dfe0, "open file",      kNothing, [](Call& c) { c.r.eax = keep(File::open(c.args[0], *ptr<char>(c.args[1]) == 'w')); }, 0, true},
    {0x54dee4, "close file",     kNothing, [](Call& c) { close(c.args[0]); c.r.eax = 0; }, 0, true},
    {0x54f613, "delete file",    kNothing, [](Call& c) { c.r.eax = system_call(kDeleteFile, {c.args[0]}) ? 0 : uint32_t(-1); }, 0, true},
    {0x54e978, "read file", kNothing, [](Call& c) { c.r.eax = file(c.args[3]).read(c.args[0], c.args[1] * c.args[2]) / std::max(c.args[1], 1u); }, 0, true},
    {0x54fb27, "write file",     kNothing, [](Call& c) { c.r.eax = file(c.args[3]).write(c.args[0], c.args[1] * c.args[2]) ? c.args[2] : 0; }, 0, true},
    {0x54e1f0, "read character", kNothing, [](Call& c) {
        const StackMemory character(1);
        c.r.eax = file(c.args[0]).read(character.at(), 1) ? ref<uint8_t>(character.at()) : uint32_t(-1);
    }, 0, true},
    {0x54ede0, "move in file", kNothing, [](Call& c) {
        File& f = file(c.args[0]);
        f.seek((c.args[2] == 0 ? 0 : c.args[2] == 1 ? f.position() : f.size()) + c.args[1]);
        c.r.eax = 0;
    }, 0, true},
    {0x54ec5d, "position in file", kNothing, [](Call& c) { c.r.eax = file(c.args[0]).position(); }, 0, true},

    {0x54cc99, "open stream to read",         kNothing, open_stream<false>, 16, true},
    {0x54d140, "open stream to write",        kNothing, open_stream<true>, 16, true},
    {0x54cbc1, "read stream",                 kNothing, read_stream, 8, true},
    {0x54cc2b, "write stream",                kNothing, write_stream, 8, true},
    {0x54d2dc, "position of stream to read",  kNothing, position_of_stream, 0, true},
    {0x54d272, "position of stream to write", kNothing, position_of_stream, 0, true},
    {0x54d20a, "move in stream",              kNothing, move_stream, 4, true},
};
} // namespace

std::string format(const char* text, const uint32_t* arguments) {
    std::string out;
    for (const char* at = text; *at;) {
        if (*at != '%') { out += *at++; continue; }
        std::string part(1, *at++);
        const auto take_number = [&] {
            if (*at == '*') { part += std::to_string(int32_t(*arguments++)); ++at; }
            else while (*at >= '0' && *at <= '9') part += *at++;
        };
        while (*at && std::strchr("-+ #0", *at)) part += *at++;
        take_number();
        if (*at == '.') { part += *at++; take_number(); }
        bool is_short = false, is_64 = false;
        if (std::strncmp(at, "I64", 3) == 0) { is_64 = true; at += 3; }
        else for (; *at == 'h' || *at == 'l'; ++at) is_short = *at == 'h';
        if (!*at) break;
        const char kind = *at++;
        const auto add = [&](const char* spec, auto value) {
            const std::string all = part + spec;
            const int length = std::snprintf(nullptr, 0, all.c_str(), value);
            const size_t before = out.size();
            out.resize(before + size_t(std::max(length, 0)) + 1);
            std::snprintf(&out[before], out.size() - before, all.c_str(), value);
            out.pop_back();
        };
        const char integer[] = {'l', 'l', kind, 0}, other[] = {kind, 0};
        switch (kind) {
        case '%': out += '%'; break;
        case 'c': add("c", int(*arguments++)); break;
        case 's': {
            const char* const s = ptr<char>(*arguments++);
            add("s", s ? s : "(null)");
            break;
        }
        case 'd': case 'i': case 'u': case 'x': case 'X': case 'o': {
            const bool is_signed = kind == 'd' || kind == 'i';
            uint64_t v = *arguments++;
            if (is_64) v |= uint64_t(*arguments++) << 32;
            else if (is_short) v = is_signed ? uint64_t(int64_t(int16_t(v))) : uint16_t(v);
            else if (is_signed) v = uint64_t(int64_t(int32_t(v)));
            add(integer, static_cast<unsigned long long>(v));
            break;
        }
        case 'f': case 'e': case 'E': case 'g': case 'G': {
            double v;
            std::memcpy(&v, arguments, sizeof v);
            arguments += 2;
            add(other, v);
            break;
        }
        default: out += part + kind; break;
        }
    }
    return out;
}
void install_library() { install(kFunctions); }
} // namespace pc2::port
