// Machine code below is written by hand for these tests; nothing comes from the game.
#include "runtime/guest.h"
#include "runtime/heap_check.h"
#include "runtime/internal.h"
#include "runtime/sync.h"
#include <array>
#include <chrono>
#include <gtest/gtest.h>
#include <thread>
#include <vector>
using namespace pc2::guest;
namespace {
uint32_t run(std::initializer_list<uint8_t> code, uint32_t param = 0) {
    init_memory(); init_thunks(); install_signal_handlers();
    const addr f = alloc_code(code.size());
    std::copy(code.begin(), code.end(), ptr<uint8_t>(f));
    const uint32_t h = create_thread(f, param, 0, false, nullptr);
    const uint32_t hs[] = {h};
    EXPECT_EQ(wait_objects(hs, false, 5000), 0u);
    const uint32_t code_out = handles().as<ThreadObject>(h)->exit_code();
    handles().close(h);
    return code_out;
}
void put(std::vector<uint8_t>& v, uint32_t x) { for (int i = 0; i < 4; ++i) v.push_back(uint8_t(x >> (8 * i))); }
uint32_t run(const std::vector<uint8_t>& code, uint32_t param = 0) {
    init_memory(); init_thunks(); install_signal_handlers();
    const addr f = alloc_code(code.size());
    std::copy(code.begin(), code.end(), ptr<uint8_t>(f));
    const uint32_t h = create_thread(f, param, 0, false, nullptr);
    const uint32_t hs[] = {h};
    EXPECT_EQ(wait_objects(hs, false, 5000), 0u);
    const uint32_t r = handles().as<ThreadObject>(h)->exit_code();
    handles().close(h);
    return r;
}
int32_t mix(int32_t a, uint64_t b, double c, const char* s) { return a + int32_t(b >> 32) + int32_t(c * 2) + s[0]; }
uint32_t callback_twice(uint32_t fn, uint32_t v) { return call(fn, {call(fn, {v})}); }
void quit(uint32_t code) { exit_thread(code); }
} // namespace

TEST(Runtime, ThreadParameterAndTeb) {
    // mov eax,[esp+4]; add eax,1; mov ecx,fs:[18h]; cmp ecx,fs:[18h]; ret 4
    EXPECT_EQ(run({0x8b, 0x44, 0x24, 0x04, 0x83, 0xc0, 0x01, 0x64, 0x8b, 0x0d, 0x18, 0, 0, 0, 0xc2, 4, 0}, 41), 42u);
}
TEST(Runtime, X87StartsWith53BitPrecision) {
    // sub esp,4; fnstcw [esp]; movzx eax,word [esp]; add esp,4; ret 4
    EXPECT_EQ(run({0x83, 0xec, 4, 0xd9, 0x3c, 0x24, 0x0f, 0xb7, 0x04, 0x24, 0x83, 0xc4, 4, 0xc2, 4, 0}), 0x27fu);
}
TEST(Runtime, StdcallArgumentsOfMixedWidth) {
    init_memory();
    const addr t = stdcall_thunk<mix>("mix");
    const addr s = pc2::guest::strdup("A");
    std::vector<uint8_t> c;
    uint64_t d; const double v = 2.5; std::memcpy(&d, &v, 8);
    for (uint32_t x : {uint32_t(s), uint32_t(d >> 32), uint32_t(d), 7u, 0u, 100u}) { c.push_back(0x68); put(c, x); }
    c.push_back(0xb8); put(c, t);                         // mov eax, thunk
    c.insert(c.end(), {0xff, 0xd0, 0xc2, 4, 0});          // call eax; ret 4  (balanced only if the thunk popped 24 bytes)
    EXPECT_EQ(run(c), uint32_t(100 + 7 + 5 + 'A'));
}
TEST(Runtime, NestedCallbacksPreserveRegisters) {
    init_memory();
    const addr t = stdcall_thunk<callback_twice>("callback_twice");
    const addr fn = alloc_code(16);
    const uint8_t body[] = {0x8b, 0x44, 0x24, 4, 0x8d, 0x04, 0x40, 0x31, 0xdb, 0xc2, 4, 0}; // eax = arg*3, trashes ebx on purpose
    std::copy(std::begin(body), std::end(body), ptr<uint8_t>(fn));
    std::vector<uint8_t> c{0x53, 0xbb}; put(c, 1000);     // push ebx; mov ebx,1000
    c.push_back(0x68); put(c, 5); c.push_back(0x68); put(c, fn);
    c.push_back(0xb8); put(c, t);
    c.insert(c.end(), {0xff, 0xd0, 0x01, 0xd8, 0x5b, 0xc2, 4, 0}); // call eax; add eax,ebx; pop ebx; ret 4
    EXPECT_EQ(run(c), 1045u);
}
TEST(Runtime, ExitThreadFromHandler) {
    init_memory();
    const addr t = stdcall_thunk<quit>("quit");
    std::vector<uint8_t> c{0x68}; put(c, 77); c.push_back(0xb8); put(c, t);
    c.insert(c.end(), {0xff, 0xd0, 0x0f, 0x0b});          // call eax; ud2 (must not be reached)
    EXPECT_EQ(run(c), 77u);
}
namespace { addr g_original; void doubled(Call& c) { c.r.eax = 2 * thiscall(g_original, c.r.ecx, {c.args[0]}); } }
TEST(Runtime, HookRunsOriginal) {
    init_memory(); init_thunks();
    const addr fn = alloc_code(32); // thiscall f(x) = ecx + x
    const uint8_t body[] = {0x8b, 0x44, 0x24, 4, 0x01, 0xc8, 0xc2, 4, 0};
    std::copy(std::begin(body), std::end(body), ptr<uint8_t>(fn));
    g_original = hook(fn, "f", &doubled, 4, 6);
    std::vector<uint8_t> c{0xb9}; put(c, 30); c.push_back(0x68); put(c, 3); c.push_back(0xb8); put(c, fn);
    c.insert(c.end(), {0xff, 0xd0, 0xc2, 4, 0});
    EXPECT_EQ(run(c), 66u);
}
namespace { addr g_inner; void plus_one(Call& c) { c.r.eax = 1 + thiscall(g_inner, c.r.ecx, {c.args[0]}); } }
TEST(Runtime, HooksOnOneFunctionChain) {
    init_memory(); init_thunks();
    const addr fn = alloc_code(32);
    const uint8_t body[] = {0x8b, 0x44, 0x24, 4, 0x01, 0xc8, 0xc2, 4, 0};
    std::copy(std::begin(body), std::end(body), ptr<uint8_t>(fn));
    g_original = hook(fn, "f", &doubled, 4, 6);
    g_inner = hook(fn, "f", &plus_one, 4, 6);
    std::vector<uint8_t> c{0xb9}; put(c, 30); c.push_back(0x68); put(c, 3); c.push_back(0xb8); put(c, fn);
    c.insert(c.end(), {0xff, 0xd0, 0xc2, 4, 0});
    EXPECT_EQ(run(c), 67u);
}
namespace { addr g_replaced; void tripled(Call& c) { c.r.eax = 3 * (c.r.ecx + c.args[0]); } void after_replacement(Call& c) { c.r.eax = 1 + thiscall(g_replaced, c.r.ecx, {c.args[0]}); } }
TEST(Runtime, HookOnAReplacedFunctionCallsTheReplacement) {
    init_memory(); init_thunks();
    const addr fn = alloc_code(32);
    const uint8_t body[] = {0x8b, 0x44, 0x24, 4, 0x01, 0xc8, 0xc2, 4, 0};
    std::copy(std::begin(body), std::end(body), ptr<uint8_t>(fn));
    EXPECT_FALSE(replace_function(fn, "f", std::array<uint8_t, 5>{}, &tripled, 4));     // other bytes than expected
    EXPECT_TRUE(replace_function(fn, "f", std::span(body).first(5), &tripled, 4));
    EXPECT_FALSE(replace_function(fn, "f", std::span(body).first(5), &tripled, 4));
    g_replaced = hook(fn, "f", &after_replacement, 4, 6);
    std::vector<uint8_t> c{0xb9}; put(c, 30); c.push_back(0x68); put(c, 3); c.push_back(0xb8); put(c, fn);
    c.insert(c.end(), {0xff, 0xd0, 0xc2, 4, 0});
    EXPECT_EQ(run(c), 100u);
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
