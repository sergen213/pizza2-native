// The phrases of the language file, in every form that a language can have; the player's stored choices; the boxes over everything.
#include "file_access.h"
#include "installed.h"
#include "memory_screen.h"
#include <algorithm>
#include <fstream>
#include <set>
#include "port/port.h"
#include "port/preferences.h"
#include "port/recipes.h"
#include "port/texts.h"
#include "sim/archives.h"
#include "sim/boxes.h"
#include "sim/gui_menu.h"
#include "sim/preferences.h"
#include "sim/texts.h"

using namespace pc2;
using namespace pc2::live;
namespace fs = std::filesystem;
namespace {
using guest::addr, guest::ptr, guest::ref, guest::thiscall, guest::to_guest, guest::call;
constexpr addr kPhrases = 0x580adc, kLists = 0x582fc0, kListsEnd = 0x584164;    // where original code looks for them
constexpr int32_t kPhraseCount = 2361;

// The user's game with a language file that the test can change.
class TextsCompare : public Compare {
protected:
    fs::path farm;
    std::vector<std::string> phrases;
    void SetUp() override {
        const char* const real = std::getenv("PC2_GAME_DIR");
        if (!real) GTEST_SKIP() << "PC2_GAME_DIR is not set";
        farm = fs::temp_directory_path() / ("pc2-texts-" + std::to_string(getpid()));
        fs::create_directories(farm);
        for (const auto& e : fs::directory_iterator(real)) if (e.path().filename() != "language.ldf") fs::create_symlink(e.path(), farm / e.path().filename());
        fs::copy_file(fs::path(real) / "language.ldf", farm / "language.ldf", fs::copy_options::overwrite_existing);
        std::ifstream in(farm / "language.ldf", std::ios::binary);
        in.ignore(sizeof(int32_t));
        for (std::string p; std::getline(in, p, '\0');) phrases.push_back(p);
        setenv("PC2_GAME_DIR", farm.c_str(), 1);
        Compare::SetUp();
    }
    void TearDown() override {
        Compare::TearDown();
        std::error_code ignored;
        if (!farm.empty()) fs::remove_all(farm, ignored);
    }
    void write_language(const std::vector<std::string>& texts) const {
        std::ofstream out(farm / "language.ldf", std::ios::binary);
        const auto count = int32_t(texts.size());
        out.write(reinterpret_cast<const char*>(&count), sizeof count);
        for (const std::string& t : texts) out.write(t.c_str(), std::streamsize(t.size() + 1));
    }
    static uint32_t hash_of_phrases() {                 // as original code sees them
        Hash h;
        for (addr a = kPhrases; a < kListsEnd; a += 4) if (const addr text = ref<addr>(a)) h.add_bytes(ptr(text), std::strlen(ptr<char>(text)));
        return h.value();
    }
    static void forget_lists() { std::memset(ptr(kLists), 0, kListsEnd - kLists); }
    static void forget_phrases() { std::memset(ptr(kPhrases), 0, kListsEnd - kPhrases); }
};
} // namespace

// Languages differ in the lengths of their texts and in letters beyond ASCII. The English file, one with the size of the German one and more,
// short texts, empty ones, and all characters.
TEST_F(TextsCompare, EveryLanguage) {
    ASSERT_EQ(phrases.size(), size_t(kPhraseCount));
    on_guest([&] {
        const Installed native([] { port::set_system_ports(); install_all(port::text_functions()); });
        const auto changed = [&](auto&& change) {
            std::vector<std::string> texts = phrases;
            for (size_t i = 0; i < texts.size(); ++i) texts[i] = change(texts[i], i);
            return texts;
        };
        const struct { const char* name; std::vector<std::string> texts; } languages[] = {
            {"English", phrases},
            {"longer, with umlauts", changed([](const std::string& t, size_t i) { return t + std::string(i % 9, '\xe4') + "\xdf \xd6l"; })},
            {"very long", changed([](const std::string& t, size_t) { return t + t + t; })},
            {"short", changed([](const std::string&, size_t i) { return std::to_string(i); })},
            {"some empty", changed([](const std::string& t, size_t i) { return i % 3 ? t : std::string(); })},
            {"every character", changed([](const std::string&, size_t i) { return std::string(1 + i % 5, char(1 + i % 255)); })},
        };
        std::set<uint32_t> results;
        for (const auto& l : languages) {
            write_language(l.texts);
            const Comparison c = native.compare([] { forget_phrases(); call(0x5145a0); return hash_of_phrases(); });
            EXPECT_TRUE(c) << l.name << ": " << c;
            results.insert(c.original_result);
        }
        EXPECT_EQ(results.size(), std::size(languages));
        // The parts one by one, with the phrases that the running game has
        for (const addr part : {0x5146d0u, 0x51e650u}) {
            const Comparison c = native.compare([&] {
                if (part == 0x5146d0) forget_phrases();
                else forget_lists();                    // the original finds the lists through the phrases
                call(part);
                return hash_of_phrases();
            });
            EXPECT_TRUE(c) << std::hex << part << ": " << c;
            EXPECT_NE(c.original_result, Hash().value());
        }
        const Comparison c = native.compare([] { return call(0x514580); });
        EXPECT_TRUE(c) << c;
    });
}

// ---- the player's choices
TEST_F(TextsCompare, Preferences) {
    on_guest([&] {
        const Installed native([] { port::set_system_ports(); install_all(port::preferences_functions()); });
        constexpr addr kPreferences = 0x57b8a8, kSoundOptions = 0x575090;
        auto& p = ref<sim::Preferences>(kPreferences);
        // The original never frees the memory in which it gets the values, so afterwards its heap looks different. The hash and the rest of the memory count.
        CompareOptions forgotten;
        constexpr addr kHeap = 0x10000000, kHeapCounters = 0x585798;
        forgotten.ignore = {{kHeap, 0x10000000}, {kHeapCounters, 8}};
        const auto fill = [&](uint32_t seed) {
            for (uint32_t i = 0; i < sizeof p; ++i) reinterpret_cast<uint8_t*>(&p)[i] = uint8_t(i * 31 + seed);
            for (uint32_t i = 0; i < 16; ++i) ref<uint8_t>(kSoundOptions + i) = uint8_t(i * 7 + seed);
        };
        for (uint32_t seed = 1; seed <= 20; ++seed) {
            const Comparison c = native.compare([&] {
                sim::host().random_state() = seed;
                std::memset(&p, 0x77, sizeof p);
                call(0x406a90);                         // nothing is stored yet
                return ref<uint32_t>(kPreferences + 0x94);
            });
            EXPECT_TRUE(c) << "seed " << seed << ": " << c;
        }
        for (uint32_t seed = 1; seed <= 3; ++seed) {
            const Comparison c = native.compare([&] {
                fill(seed);
                call(0x406cd0);
                const int32_t version = p.version;
                fill(seed + 100);
                call(0x406a90);
                Hash h;
                h.add(uint32_t(version));
                h.add_bytes(&p, sizeof p);
                h.add_bytes(ptr(kSoundOptions), 16);
                return h.value();
            }, forgotten);
            EXPECT_TRUE(c) << "stored, " << seed << ": " << c;
        }
    });
}

// ---- boxes. The window system is native in one of the copies.
TEST_F(TextsCompare, Boxes) {
    constexpr addr kNoteWasRead = 0x57de70, kEnd = 0x57c0d8, kSetEvent = 0x55c094;
    on_guest([&] {
        skip_test_sprite();
        std::ranges::generate(MemoryScreen::use(replace).pixels(), [v = 0u]() mutable { return uint16_t(v += 977); });
        const Installed native([] { port::set_system_ports(); install_all(port::preferences_functions()); });
        const auto check = [&](const char* what, const std::function<uint32_t()>& run) {
            CompareOptions o;
            ignore_file_access(o);
            o.unset = {{0x531850, 0x10, 6}};    // makes a picture; see compare_windows.cpp
            o.ignore.emplace_back(0x5841f4, 4);                     // when the last picture was; native code has its own, see toolkit.h
            const Comparison c = native.compare(run, o);
            EXPECT_TRUE(c) << what << ": " << c;
            EXPECT_LE(c.unset_fields, 20u) << what;
            EXPECT_NE(c.original_result, 0u) << what;
        };
        constexpr addr kBox = 0x57c5f4;
        const auto menu = [] { return ref<addr>(0x57c5e0); };
        check("loading box", [&] { call(0x406910, {0}); return ref<addr>(kBox); });
        check("loading box on a grey picture", [&] { call(0x406910, {1}); return ref<addr>(kBox); });
        check("and away again", [&] { call(0x406910, {1}); call(0x406a60); return menu(); });
        const addr button = ref<addr>(0x580adc), text = guest::alloc(64);
        std::strcpy(ptr<char>(text), "%s has %d of %d points.");
        check("note", [&] {
            constexpr uint32_t kMove = 0x200, kDown = 0x201, kUp = 0x202, kOnButton = 400 | 325 << 16;
            for (const uint32_t m : {kMove, kDown, kUp}) thiscall(0x525cf0, menu(), {1, m, 0, kOnButton});
            call(0x406d70, {button, text, button, 12, 40});
            return ref<uint32_t>(kNoteWasRead);
        });
        check("note while the program ends", [&] { call(ref<addr>(kSetEvent), {ref<addr>(kEnd)}); call(0x406d70, {button, button}); return 1; });
    });
}
