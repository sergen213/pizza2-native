#include <clocale>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <gtest/gtest.h>
#include <format>
#include <iterator>
#include <sys/stat.h>
#include <unistd.h>
#include "core/atomic_file.h"
#include "core/config.h"
#include "core/paths.h"

namespace fs = std::filesystem;
using namespace pc2;

namespace {
class Core : public testing::Test {
protected:
    void SetUp() override {
        std::string t = (fs::temp_directory_path() / "pc2-core-ğüß XXXXXX").string();
        ASSERT_NE(::mkdtemp(t.data()), nullptr);
        dir = t;
    }
    void TearDown() override { fs::remove_all(dir); }
    static void put(const fs::path& p, std::string_view s) { fs::create_directories(p.parent_path()); std::ofstream(p, std::ios::binary) << s; }
    static std::string get(const fs::path& p) { std::ifstream in(p, std::ios::binary); return {std::istreambuf_iterator<char>(in), {}}; }
    fs::path dir;
};
} // namespace

TEST_F(Core, ResolveIgnoresAsciiCaseAndSlashStyle) {
    put(dir / "Resources/Main.pak", "x");
    EXPECT_EQ(resolve_nocase(dir, "resources\\MAIN.PAK"), dir / "Resources/Main.pak");
    EXPECT_EQ(resolve_nocase(dir, "./RESOURCES//main.pak"), dir / "Resources/Main.pak");
    EXPECT_EQ(resolve_nocase(dir, "resources\\new.pak"), std::nullopt);
    EXPECT_EQ(resolve_nocase(dir, "resources\\New.pak", true), dir / "Resources/New.pak");
    EXPECT_EQ(resolve_nocase(dir, "nowhere\\new.pak", true), std::nullopt);
}
TEST_F(Core, ResolveRejectsEscapes) {
    put(dir / "in/a", "x");
    put(dir / "b", "x");
    for (const char* p : {"..\\b", "a\\..\\..\\b", "/etc/passwd", "\\b", "C:\\b", "C:b", "a:stream"}) EXPECT_EQ(resolve_nocase(dir / "in", p, true), std::nullopt) << p;
}
// strcasecmp() treats 'I' and 'i' as different letters once an application called setlocale() in Turkey.
TEST_F(Core, ResolveIsIndependentOfTurkishLocale) {
    put(dir / "Isokarten/ISO_FILIALE.STY", "x");
    if (!std::setlocale(LC_ALL, "tr_TR.UTF-8")) GTEST_SKIP() << "tr_TR.UTF-8 is not installed";
    const auto found = resolve_nocase(dir, "isokarten\\iso_filiale.sty");
    std::setlocale(LC_ALL, "C");
    EXPECT_EQ(found, dir / "Isokarten/ISO_FILIALE.STY");
}
TEST_F(Core, PathsIgnoreRelativeXdgVariables) {
    ::setenv("HOME", "/home/someone", 1);
    ::setenv("XDG_DATA_HOME", "relative", 1);
    ::setenv("XDG_CONFIG_HOME", "/etc/xdg-test", 1);
    const Paths p = Paths::from_environment();
    EXPECT_EQ(p.data, "/home/someone/.local/share/pizza2-native");
    EXPECT_EQ(p.config_file(), "/etc/xdg-test/pizza2-native/config.ini");
}
TEST_F(Core, SettingsRoundTripKeepsUnknownKeys) {
    const fs::path file = dir / "sub/config.ini";
    put(file, "[future]\noption = 7\nbroken line\n[launcher]\nlanguage = de\n");
    Settings s = Settings::load(file);
    EXPECT_EQ(s.launcher_language, "de");
    s.game_dir = "/oyunlar/Türkçe klasör/Größe = 1";
    s.mouse_sensitivity = 1.25;
    s.window_mode = WindowMode::Fullscreen;
    s.launcher_art_hint = false;
    ASSERT_TRUE(s.save(file));
    const Settings again = Settings::load(file);
    EXPECT_EQ(again.game_dir, s.game_dir);
    EXPECT_EQ(again.mouse_sensitivity, 1.25);
    EXPECT_EQ(again.window_mode, WindowMode::Fullscreen);
    EXPECT_FALSE(again.launcher_art_hint);
    IniFile ini;
    ini.load(file);
    EXPECT_EQ(ini.get("future.option"), "7");
    EXPECT_EQ(std::distance(fs::directory_iterator(file.parent_path()), {}), 1);
}
TEST_F(Core, FileWithAKeyIsOnlyForTheUser) {
    const fs::path file = dir / "config.ini";
    const auto others_may_read = [&] { return (fs::status(file).permissions() & (fs::perms::group_all | fs::perms::others_all)) != fs::perms::none; };
    ::umask(022);
    Settings s;
    ASSERT_TRUE(s.save(file));
    EXPECT_TRUE(others_may_read());
    s.llm_key = "secret";
    put(dir / std::format("config.ini.{}.tmp", ::getpid()), "left by a crash"); // everybody may read this one
    ASSERT_TRUE(s.save(file));
    EXPECT_FALSE(others_may_read());
    EXPECT_EQ(Settings::load(file).llm_key, "secret");
}
TEST_F(Core, SettingsKeepDefaultsForGarbage) {
    put(dir / "c.ini", "[input]\nmouse_sensitivity = nan\n[display]\nvsync = maybe\nfps_limit = 99999\nwidth = 12x\nrenderer = metal\n");
    const Settings s = Settings::load(dir / "c.ini");
    EXPECT_EQ(s.mouse_sensitivity, 1.0);
    EXPECT_TRUE(s.vsync);
    EXPECT_EQ(s.fps_limit, 1000);
    EXPECT_EQ(s.width, 0);
    EXPECT_EQ(s.renderer, Backend::Auto);
}
TEST_F(Core, AtomicWriteFollowsSymlinkAndKeepsOldFileOnFailure) {
    put(dir / "dotfiles/config.ini", "old");
    fs::create_symlink("dotfiles/config.ini", dir / "link.ini");
    ASSERT_TRUE(write_file_atomic(dir / "link.ini", "new"));
    EXPECT_TRUE(fs::is_symlink(dir / "link.ini"));
    EXPECT_EQ(get(dir / "dotfiles/config.ini"), "new");
    fs::create_directories(dir / "occupied/x");
    EXPECT_FALSE(write_file_atomic(dir / "occupied", "data"));
    EXPECT_TRUE(fs::exists(dir / "occupied/x"));
    EXPECT_EQ(std::distance(fs::directory_iterator(dir), {}), 3);
}
