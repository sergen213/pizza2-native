// Native functions behind numbers, threads, memory and waiting.
#include "runtime/guest.h"
#include "runtime/heap_check.h"
#include "runtime/internal.h"
#include "runtime/sync.h"
#include <chrono>
#include <gtest/gtest.h>
#include <thread>
#include <vector>
using namespace pc2::guest;
namespace {
constexpr addr kFunction = 0x401000, kOther = 0x401020, kNobody = 0x401040;
// Runs a handler on a new thread of the game and returns the exit code of the thread.
uint32_t run(Handler handler, uint32_t param = 0) {
    std::string error;
    static const bool begun = begin(error);
    EXPECT_TRUE(begun) << error;
    const uint32_t thread = create_thread(make_thunk("test", handler, 4), param, 0, false, nullptr);
    EXPECT_EQ(wait_objects({&thread, 1}, false, 5000), 0u);
    const uint32_t code = handles().as<ThreadObject>(thread)->exit_code();
    handles().close(thread);
    return code;
}
void add(Call& c) { c.r.eax = c.r.ecx + c.args[0]; }
int32_t mix(int32_t a, uint64_t b, double c, const char* s) { return a + int32_t(b >> 32) + int32_t(c * 2) + s[0]; }
} // namespace

TEST(Runtime, FunctionsAreCalledByNumber) {
    EXPECT_TRUE(replace_function(kFunction, "add", {}, add, 4));
    EXPECT_FALSE(replace_function(kFunction, "again", {}, add, 4));
    EXPECT_EQ(run([](Call& c) { c.r.eax = thiscall(kFunction, 30, {c.args[0]}); }, 12), 42u);
}
TEST(Runtime, HooksOnOneFunctionChain) {
    static addr original, inner;
    replace_function(kOther, "add", {}, add, 4);
    original = hook(kOther, "double", [](Call& c) { c.r.eax = 2 * thiscall(original, c.r.ecx, {c.args[0]}); }, 4);
    inner = hook(kOther, "plus one", [](Call& c) { c.r.eax = 1 + thiscall(inner, c.r.ecx, {c.args[0]}); }, 4);
    EXPECT_EQ(run([](Call& c) { c.r.eax = thiscall(kOther, 30, {3}); }), 67u);
}
// Handlers pass on the addresses of their arguments and of memory below them; calls further in must not touch either.
TEST(Runtime, ArgumentsStayWhileInnerCallsRun) {
    static addr sum;
    sum = make_thunk("sum", [](Call& c) {
        if (c.args[0]) c.r.eax = call(sum, {c.args[0] - 1, c.args[1] + 1, to_guest(&c.args[1])}) + c.args[1];
        else c.r.eax = ref<uint32_t>(c.args[2]);
    }, 12);
    EXPECT_EQ(run([](Call& c) { c.r.eax = call(sum, {3, 10, 0}); }), 10u + 11 + 12 + 12);
}
TEST(Runtime, ArgumentsOfMixedWidth) {
    static addr f, text;
    f = stdcall_thunk<mix>("mix");
    text = 0;
    EXPECT_EQ(run([](Call& c) {
        uint64_t d;
        const double v = 2.5;
        std::memcpy(&d, &v, 8);
        text = pc2::guest::strdup("A");
        c.r.eax = call(f, {100, 0, 7, uint32_t(d), uint32_t(d >> 32), text});
    }), uint32_t(100 + 7 + 5 + 'A'));
}
TEST(Runtime, AThreadEndsInsideOfCalls) {
    static addr quits;
    quits = make_thunk("quits", [](Call& c) { exit_thread(c.args[0]); }, 4);
    EXPECT_EQ(run([](Call& c) { call(quits, {77}); c.r.eax = 1; }), 77u);
}
TEST(Runtime, HeapReusesAndPreserves) {
    init_memory();
    std::vector<addr> all;
    for (uint32_t n : {1u, 16u, 17u, 1000u, 1024u, 1025u, 5000u, 70000u, 1048576u, 1048577u, 9000000u}) {
        const addr a = alloc(n); ASSERT_NE(a, 0u); EXPECT_EQ(a % 16, 0u); EXPECT_EQ(alloc_size(a), n);
        std::memset(ptr(a), int(n), n); all.push_back(a);
    }
    addr b = alloc(100); std::memset(ptr(b), 7, 100);
    b = realloc(b, 3000000); EXPECT_EQ(ref<uint8_t>(b + 99), 7); EXPECT_EQ(ref<uint8_t>(b + 100), 0);
    free(b);
    for (addr a : all) free(a);
    const addr again = alloc(5000); EXPECT_EQ(ref<uint8_t>(again + 4999), 0);
    if constexpr (!heap_check::kOn) { EXPECT_EQ(again, all[6]); }    // the checked heap waits before it uses memory again
}
#ifdef PC2_CHECKED_HEAP
TEST(Runtime, CheckedHeapClosesWhatBelongsToNoBlock) {
    init_memory();
    for (uint32_t n : {1u, 13u, 100u, 5000u, 1048570u, 3000000u}) {
        const addr a = alloc(n);
        EXPECT_FALSE(__asan_region_is_poisoned(ptr(a), n)) << n;
        EXPECT_TRUE(__asan_address_is_poisoned(ptr(a + n))) << n;
        EXPECT_TRUE(__asan_address_is_poisoned(ptr(a - 1))) << n;
        free(a);
        EXPECT_TRUE(__asan_address_is_poisoned(ptr(a))) << n;
        EXPECT_TRUE(__asan_address_is_poisoned(ptr(a + n - 1))) << n;
    }
    const addr pages = alloc_pages(0x10000);
    EXPECT_FALSE(__asan_region_is_poisoned(ptr(pages), 0x10000));
    free_pages(pages, 0x10000);
    EXPECT_TRUE(__asan_address_is_poisoned(ptr(pages)));
}
#endif
TEST(Runtime, WaitMultipleAndAutoReset) {
    const uint32_t a = handles().add(new EventObject(false, false)), b = handles().add(new EventObject(true, true));
    const uint32_t hs[] = {a, b};
    EXPECT_EQ(wait_objects(hs, false, 0), 1u);
    EXPECT_EQ(wait_objects(hs, true, 10), kWaitTimeout);
    std::thread later([&] { std::this_thread::sleep_for(std::chrono::milliseconds(20)); handles().as<EventObject>(a)->set(); });
    EXPECT_EQ(wait_objects(hs, true, 2000), 0u);
    later.join();
    const uint32_t only[] = {a};
    EXPECT_EQ(wait_objects(only, false, 0), kWaitTimeout); // consumed
    EXPECT_TRUE(handles().close(a)); EXPECT_FALSE(handles().close(a)); handles().close(b);
}
// Ends the game, so nothing runs after it in this process; ctest gives every test its own.
TEST(RuntimeEnd, AMissingFunctionIsNamed) {
    std::string error;
    ASSERT_TRUE(begin(error)) << error;
    const uint32_t thread = create_thread(make_thunk("test", [](Call&) { call(kNobody); }, 4), 0, 0, false, nullptr);
    EXPECT_NE(thread, 0u);
    uint32_t code = 0;
    for (int i = 0; i < 1000 && !has_exited(&code); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    EXPECT_EQ(code, kMissingFunction);
    EXPECT_NE(missing_function().find("0x401040"), std::string::npos) << missing_function();
    handles().close(thread);
}
