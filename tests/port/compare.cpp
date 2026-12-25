#include "compare.h"
#include <algorithm>
#include <bitset>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <format>
#include <span>
#include <sstream>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include "game/internal.h"
#include "runtime/internal.h"
#include "runtime/sync.h"
#include "sound_recorder.h"

namespace pc2::live {
namespace fs = std::filesystem;
namespace {
constexpr guest::addr kData = 0x563000, kDataEnd = 0x587000, kPage = 0x1000;
constexpr size_t kKept = 65536, kShown = 24;
constexpr guest::addr kTimeGetTime = 0x55c294, kSound = 0x57ba0c;
constexpr uint32_t kFrozenMs = 100'000'000;
uint32_t frozen_time() { return kFrozenMs; }

struct Shared { // between this process and the copies
    std::atomic<int> state[2];
    uint32_t result[2];
    Comparison::Outcome outcome;
    size_t different_bytes, shown, unset_fields;
    char crash[1024];
    uint32_t sounds[2];                                     // Recorder::hash
    char sound_text[2][8192];                               // the first ones, by line
    bool hung;                                              // the crash is the end that we made to a copy that hung
    struct { guest::addr at; uint32_t original, native; char where[64]; } list[kKept];
};

std::vector<guest::addr> present_pages(pid_t pid) {
    std::vector<guest::addr> out;
    const int fd = open(std::format("/proc/{}/pagemap", pid).c_str(), O_RDONLY | O_CLOEXEC);
    std::vector<uint64_t> map(0x10000);
    const auto scan = [&](guest::addr from, guest::addr to) {
        for (uint64_t a = from; a < to; a += map.size() * kPage) {
            const size_t n = std::min<uint64_t>(map.size(), (to - a) / kPage);
            const ssize_t got = pread(fd, map.data(), n * 8, off_t(a / kPage * 8));
            for (ssize_t i = 0; i < got / 8; ++i) if (map[size_t(i)] >> 62) out.push_back(guest::addr(a + uint64_t(i) * kPage));
        }
    };
    scan(kData, kDataEnd);
    scan(guest::kArenaBase, guest::kArenaEnd);
    close(fd);
    return out;
}
bool read_page(pid_t pid, guest::addr a, uint8_t* to) {
    const iovec local{to, kPage}, remote{guest::ptr(a), kPage};
    return process_vm_readv(pid, &local, 1, &remote, 1, 0) == ssize_t(kPage);
}
// The heap block that holds a, from the headers of runtime/memory.cpp. Block contents may imitate a header; good enough for a hint.
void describe(guest::addr a, char (&out)[64]) {
    out[0] = 0;
    if (a < guest::kArenaBase) return;
    for (guest::addr h = a & ~15u; h >= guest::kArenaBase && a - h < (1u << 20); h -= 16) {
        const auto* w = guest::ptr<uint32_t>(h);
        if (w[2] != 0xa110ca7e && w[2] != 0xdeadf4ee) continue;
        if (a - h < 16) std::snprintf(out, sizeof out, "header of block %#x", h + 16);
        else if (a - h - 16 < w[0]) std::snprintf(out, sizeof out, "%s block %#x+%#x, %#x bytes", w[2] == 0xa110ca7e ? "heap" : "free", h + 16, a - h - 16, w[0]);
        return;
    }
}

// A fork shares the position in open files with its parent; reads of one copy would move the other's.
void own_files() {
    std::vector<int> all;
    for (const auto& e : fs::directory_iterator("/proc/self/fd")) all.push_back(std::atoi(e.path().filename().c_str()));
    for (const int fd : all) {
        struct stat info;
        if (fstat(fd, &info) != 0 || !S_ISREG(info.st_mode)) continue;
        const int mode = fcntl(fd, F_GETFL) & (O_ACCMODE | O_APPEND);
        const int own = open(std::format("/proc/self/fd/{}", fd).c_str(), mode | O_CLOEXEC);
        if (own < 0) continue;
        lseek(own, lseek(fd, 0, SEEK_CUR), SEEK_SET);
        dup2(own, fd);
        close(own);
    }
}
Shared* g_shared;                                      // of the copy that runs
int g_which;
constexpr int kFinished = 1, kCrashed = 2;
pid_t start_copy(Shared& s, int which, const std::function<uint32_t()>& run) {
    const pid_t pid = fork();
    if (pid) return pid;
    own_files();
    guest::ref<guest::addr>(kTimeGetTime) = guest::stdcall_thunk<frozen_time>("timeGetTime");
    game::stop_game_time(int64_t(kFrozenMs) * 1'000'000); // the same for native code
    g_shared = &s;
    g_which = which;
    guest::set_crash_hook([](const char* report) {
        std::snprintf(g_shared->crash, sizeof g_shared->crash, "%s", report);
        g_shared->state[g_which] = kCrashed;
    });
    // The sounds are only written down, by native and by original code in the same way.
    g_record = {};
    sim::set_sound_ports(g_ports);
    if (const guest::addr sound = guest::ref<guest::addr>(kSound)) guest::ref<sim::Sound>(sound).device() = original_engine();
    s.result[which] = run();
    s.sounds[which] = g_record.hash.value();
    std::snprintf(s.sound_text[which], sizeof s.sound_text[which], "%s", g_record.text.c_str());
    s.state[which] = kFinished;
    for (;;) pause();
}
bool finished(Shared& s, int which, pid_t pid, int timeout_ms) {
    const std::atomic<int>& state = s.state[which];
    for (const auto end = clock::now() + ms(timeout_ms); clock::now() < end; usleep(200)) {
        if (state) return state == kFinished;
        if (waitpid(pid, nullptr, WNOHANG) == pid) return false;
    }
    if (!state) {                                           // hangs: the crash report says where
        s.hung = true;
        kill(pid, SIGSEGV);
        for (int i = 0; i < 1000 && !state; ++i) usleep(500);
    }
    return state == kFinished;
}
// Leaves a pattern on the guest's stack below the caller.
void dirty_stack(uint32_t p) {
    static const guest::addr nothing = guest::make_thunk("nothing", [](guest::Call&) {}, 0);
    guest::call(nothing, {p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p,
                          p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p, p});
}
uint32_t g_pattern;
constexpr size_t kInner = 4;
guest::addr g_inner[kInner];
uint32_t g_inner_arguments[kInner];
template <size_t I> void inner_call(guest::Call& c) {
    dirty_stack(g_pattern);
    // The arguments are at the caller's place; the original reads as many as it needs.
    std::array<uint32_t, 8> a{};
    std::copy_n(c.args, g_inner_arguments[I], a.begin());
    switch (g_inner_arguments[I]) {
    case 2: c.r.eax = guest::thiscall(g_inner[I], c.r.ecx, {a[0], a[1]}); break;
    case 4: c.r.eax = guest::thiscall(g_inner[I], c.r.ecx, {a[0], a[1], a[2], a[3]}); break;
    case 5: c.r.eax = guest::thiscall(g_inner[I], c.r.ecx, {a[0], a[1], a[2], a[3], a[4]}); break;
    case 6: c.r.eax = guest::thiscall(g_inner[I], c.r.ecx, {a[0], a[1], a[2], a[3], a[4], a[5]}); break;
    default: std::abort(); // add the case when a test needs it
    }
}
constexpr guest::Handler kInnerCalls[kInner] = {inner_call<0>, inner_call<1>, inner_call<2>, inner_call<3>};
// The original once more, over other leftovers on the stack than before. The hooks exist only in the copy that runs it.
uint32_t run_over(uint32_t pattern, const std::function<uint32_t()>& original, const std::vector<InnerFunction>& inner) {
    static const std::function<uint32_t()>* run;
    run = &original;
    const guest::addr nested = guest::make_thunk("nested", [](guest::Call& c) { c.r.eax = (*run)(); }, 0);
    const uint32_t p = g_pattern = pattern;
    for (size_t i = 0; i < std::min(inner.size(), kInner); ++i) {
        g_inner_arguments[i] = inner[i].arg_bytes / 4;
        g_inner[i] = guest::hook(inner[i].at, "inner", kInnerCalls[i], inner[i].arg_bytes, inner[i].prologue_bytes);
    }
    dirty_stack(p);
    return p ? guest::call(nested, {p, p, p}) : guest::call(nested, {p, p, p, p, p, p, p, p, p});
}

// Our own replacement of the film library keeps a 64-bit pointer in the object that it gives to the game. The two copies use the host's heap in
// different ways, and the 32-bit program can do nothing with it.
bool is_host_pointer(const uint8_t* page, uint32_t at) {
    uint64_t v;
    std::memcpy(&v, page + at, 8);
    // The kernel places memory anywhere in the last TiB below the stack: now and then it begins with 0x7e. The first heap lies behind this program.
    const uint64_t begin = v >> 40;
    return begin == 0x7f || begin == 0x7e || begin == 0x56 || begin == 0x55;
}

// The heap of the original's C library. A page of it has a mark near both ends, and blocks without a gap between the marks. Every block has its
// size at its begin and at its end, plus 1 while it is used. A free one also begins with its two neighbours in a list; what follows is left
// over from earlier owners. Nobody owns it, and native code, which needs fewer or other blocks for a moment, leaves something else there.
class FreeMemory {
public:
    explicit FreeMemory(const uint8_t* page) {
        constexpr uint32_t kFirstMark = 0x08, kFirstBlock = 0x0c, kLastMark = kPage - 4, kMark = 0xffffffff, kSmallest = 16;
        constexpr uint32_t kLinks = 12, kTail = 4;              // with the size before them; the size behind
        const auto word = [page](uint32_t at) { uint32_t v; std::memcpy(&v, page + at, 4); return v; };
        if (word(kFirstMark) != kMark || word(kLastMark) != kMark) return;
        std::bitset<kPage / 4> unowned;
        uint32_t at = kFirstBlock;
        while (at < kLastMark) {
            const uint32_t tag = word(at), size = tag & ~1u;
            if (size < kSmallest || size % kSmallest || size > kLastMark - at || word(at + size - kTail) != tag) return;    // it only looked like such a page
            if (tag == size) for (uint32_t i = at + kLinks; i < at + size - kTail; i += 4) unowned.set(i / 4);
            at += size;
        }
        unowned_ = unowned;
    }
    bool contains(uint32_t at) const { return unowned_[at / 4]; }
private:
    std::bitset<kPage / 4> unowned_;
};

using Places = std::vector<std::pair<guest::addr, uint32_t>>;
// Runs both, each in a copy, and lists the differences.
void run_both(Shared& s, const std::function<uint32_t()>& first, const std::function<uint32_t()>& second, const Places& ignore, int timeout_ms) {
    const size_t unset_fields = s.unset_fields;
    std::memset(static_cast<void*>(&s), 0, sizeof s);
    s.unset_fields = unset_fields;
    const pid_t a = start_copy(s, 0, first), b = start_copy(s, 1, second);
    s.outcome = !finished(s, 0, a, timeout_ms) ? Comparison::Outcome::OriginalFailed :
                !finished(s, 1, b, timeout_ms) ? Comparison::Outcome::NativeFailed : Comparison::Outcome::Equal;
    if (s.outcome == Comparison::Outcome::Equal) { // both have finished; now the results count
        std::vector<guest::addr> pages = present_pages(a), more = present_pages(b), all;
        std::ranges::set_union(pages, more, std::back_inserter(all));
        alignas(8) static uint8_t pa[kPage], pb[kPage];
        bool readable = true;
        for (const guest::addr page : all) {
            if (!read_page(a, page, pa) || !read_page(b, page, pb)) { readable = false; break; }
            if (!std::memcmp(pa, pb, kPage)) continue;
            const FreeMemory free_in_a(pa), free_in_b(pb);
            for (uint32_t i = 0; i < kPage; i += 4) {
                uint32_t x, y;
                std::memcpy(&x, pa + i, 4); std::memcpy(&y, pb + i, 4);
                if (x == y || std::ranges::any_of(ignore, [&](auto r) { return page + i + 3 >= r.first && page + i < r.first + r.second; })) continue;
                if (is_host_pointer(pa, i & ~7u) && is_host_pointer(pb, i & ~7u)) continue;
                if (free_in_a.contains(i) && free_in_b.contains(i)) continue;
                for (int k = 0; k < 4; ++k) s.different_bytes += pa[i + uint32_t(k)] != pb[i + uint32_t(k)];
                if (s.shown == kKept) continue;
                auto& d = s.list[s.shown++];
                d.at = page + i; d.original = x; d.native = y;
                describe(d.at, d.where);
            }
        }
        if (!readable) s.outcome = Comparison::Outcome::NoStart;
        else if (s.different_bytes || s.result[0] != s.result[1] || s.sounds[0] != s.sounds[1]) s.outcome = Comparison::Outcome::Different;
    }
    for (const pid_t p : {a, b}) { kill(p, SIGKILL); waitpid(p, nullptr, 0); }
}
// Runs in a copy that has only one thread, so everything here starts from the same state: the search for unset fields as well, whose
// places would be somewhere else a moment later.
void judge(Shared& s, const std::function<uint32_t()>& original, const std::function<uint32_t()>& native, const CompareOptions& o) {
    const guest::Thread* t = guest::current();
    Places ignore = o.ignore, unset;
    ignore.emplace_back(t->stack_base, t->stack_size);
    if (o.unset) for (const uint32_t pattern : {0x5a5a5a5au, 0u}) {
        run_both(s, original, [&] { return run_over(pattern, original, *o.unset); }, ignore, o.timeout_ms);
        if (s.outcome != Comparison::Outcome::Equal && s.outcome != Comparison::Outcome::Different) return;
        for (size_t i = 0; i < s.shown; ++i) unset.emplace_back(s.list[i].at, 4);
    }
    std::ranges::sort(unset);
    unset.erase(std::ranges::unique(unset).begin(), unset.end());
    s.unset_fields = unset.size();
    ignore.insert(ignore.end(), unset.begin(), unset.end());
    run_both(s, original, native, ignore, o.timeout_ms);
}
std::function<void()> g_work;
constexpr size_t kJump = 5;
std::map<guest::addr, std::array<uint8_t, kJump>> g_recorders;
} // namespace

std::ostream& operator<<(std::ostream& out, const Comparison& c) {
    constexpr const char* kNames[] = {"equal", "different", "the original did not finish", "the native function did not finish", "the copies could not be compared"};
    out << kNames[int(c.outcome)] << std::format("; results {:#x} and {:#x}; {} different bytes", c.original_result, c.native_result, c.different_bytes);
    if (!c.crash.empty()) out << "\n  " << c.crash;
    if (!c.sounds.empty()) out << "\n  sounds: " << c.sounds;
    for (const Difference& d : std::span(c.differences).first(std::min(kShown, c.differences.size()))) out << std::format("\n  {:#010x}: original {:#010x} native {:#010x}  {}", d.at, d.original, d.native, d.where);
    return out;
}

namespace {
std::string first_difference(const char* original, const char* native) {
    std::istringstream a(original), b(native);
    for (std::string x, y;;) {
        const bool more_a = bool(std::getline(a, x)), more_b = bool(std::getline(b, y));
        if (!more_a && !more_b) return "behind the first ones";
        if (more_a != more_b || x != y) return std::format("original '{}', native '{}'", more_a ? x : "nothing", more_b ? y : "nothing");
    }
}
} // namespace
Comparison compare(const std::function<uint32_t()>& original, const std::function<uint32_t()>& native, const CompareOptions& o) {
    Comparison c;
    original_engine();                                      // both copies need it at the same place
    auto* const s = static_cast<Shared*>(mmap(nullptr, sizeof(Shared), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0));
    // Another thread may hold a lock at the moment of the fork; the copies then wait for ever. Try again.
    for (int attempt = 0; attempt < 6; ++attempt) {
        CompareOptions now = o;
        if (attempt < 4) now.timeout_ms = std::max(500, o.timeout_ms / 20); // most functions take milliseconds
        std::memset(static_cast<void*>(s), 0, sizeof *s);
        s->outcome = Comparison::Outcome::NoStart;
        const pid_t judge_pid = fork();
        if (judge_pid == 0) { judge(*s, original, native, now); _exit(0); }
        waitpid(judge_pid, nullptr, 0);
        c.outcome = s->outcome;
        if (c.outcome == Comparison::Outcome::Equal || c.outcome == Comparison::Outcome::Different || (*s->crash && !s->hung)) break;
    }
    c.original_result = s->result[0]; c.native_result = s->result[1]; c.different_bytes = s->different_bytes; c.unset_fields = s->unset_fields;
    c.crash = s->crash;
    if (s->sounds[0] != s->sounds[1]) c.sounds = first_difference(s->sound_text[0], s->sound_text[1]);
    for (size_t i = 0; i < s->shown; ++i) c.differences.push_back({s->list[i].at, s->list[i].original, s->list[i].native, s->list[i].where});
    munmap(s, sizeof *s);
    return c;
}

void Compare::SetUp() {
    if (!std::getenv("PC2_GAME_DIR")) GTEST_SKIP() << "PC2_GAME_DIR is not set";
    dir = fs::temp_directory_path() / ("pc2-port-" + std::to_string(getpid()));
    fs::create_directories(dir);
    game = new Game;
    game->start_game = [](const auto& o, auto& host, auto& e) { return original_program::start_game(o, false, host, e); };
    ASSERT_TRUE(game->start(std::getenv("PC2_GAME_DIR"), dir)) << game->error;
    ASSERT_TRUE(game->to_menu());
}
void Compare::TearDown() { if (!dir.empty()) { std::error_code ec; fs::remove_all(dir, ec); } }
void Compare::new_game() { ASSERT_TRUE(game->new_game()); game->pause(500); }
void Compare::load(const std::string& save) {
    const char* from = std::getenv("PC2_SAVE_DIR");
    const fs::path file = (from ? fs::path(from) : fs::path(std::getenv("PC2_GAME_DIR")).parent_path() / "saves-reference") / save;
    if (!fs::exists(file)) GTEST_SKIP() << file << " is missing";
    ASSERT_NO_FATAL_FAILURE(new_game());
    fs::create_directories(dir / "Save/Games");
    fs::copy_file(file, dir / "Save/Games/save_999.piz", fs::copy_options::overwrite_existing);
    game::request_quick_load(); // passes through the system view, 7, and ends in the city, 1
    ASSERT_TRUE(game->wait([&] { return game->view() == 7; }, 20'000)) << "the save was refused";
    ASSERT_TRUE(game->wait([&] { return game->view() == 1 && game->running(); }, 20'000)) << "the save was not loaded";
    game->pause(500);
}
void Compare::on_guest(const std::function<void()>& work) {
    g_work = work;
    const uint32_t thread = guest::create_thread(guest::make_thunk("work", [](guest::Call&) { g_work(); }, 4), 0, 0, false, nullptr);
    EXPECT_EQ(guest::wait_objects({&thread, 1}, false, 600'000), 0u);
    guest::handles().close(thread);
}
void Compare::replace(guest::addr function, guest::Handler handler, uint32_t arg_bytes) {
    const uint32_t distance = guest::make_thunk("test", handler, arg_bytes) - (function + 5);
    guest::ref<uint8_t>(function) = 0xe9;
    std::memcpy(guest::ptr<uint8_t>(function + 1), &distance, 4);
    std::memcpy(g_recorders[function].data(), guest::ptr(function), kJump);
}
void put_recorders_back() { for (const auto& [function, jump] : g_recorders) std::memcpy(guest::ptr(function), jump.data(), kJump); }
} // namespace pc2::live

int main(int argc, char** argv) {
    testing::InitGoogleTest(&argc, argv);
    const int result = RUN_ALL_TESTS();
    std::fflush(nullptr);
    _exit(result); // guest threads are still running
}
