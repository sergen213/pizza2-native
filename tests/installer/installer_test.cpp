#include <algorithm>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <map>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include "core/config.h"
#include "installer/cli.h"
#include "installer/internal.h"

namespace fs = std::filesystem;
using namespace pc2;
using namespace pc2::installer;
using Files = std::map<std::string, std::string>;
using Kind = ValidationIssue::Kind;

namespace {
void put(const fs::path& p, std::string_view s) { fs::create_directories(p.parent_path()); std::ofstream(p, std::ios::binary) << s; }
std::string get(const fs::path& p) { std::ifstream in(p, std::ios::binary); return {std::istreambuf_iterator<char>(in), {}}; }

Files game_files() {
    return {{"FAST FOOD TYCOON II.VER", "Version=1.004"}, {"fastfood2.exe", "synthetic executable"}, {"binkw32.dll", "synthetic library"}, {"language.ldf", "synthetic text"}, {"cs.txt", "support"},
        {"Resources/main.pak", std::string(50'000, 'm')}, {"Resources/iso.pak", std::string(70'000, 'i')}, {"Resources/movie.pak", "movies"}, {"Resources/sound.pak", "sounds"}, {"Resources/update.pak", "update"},
        {"Isokarten/Köln Straße.iso", "map"}, {"Isokarten/İstanbul ığş.iso", "map 2"}};
}
Files with_extras(Files f, const std::string& root = "") {
    Files out;
    for (auto& [k, v] : f) out[root + k] = v;
    out[root + "goggame-1175067557.info"] = "{}";
    out[root + "goggame-1175067557.hashdb"] = "hashes";
    out["tmp/EULA.txt"] = "licence";
    out["app/webcache.zip"] = "cache";
    out["app/goggame-1175067557.ico"] = "icon";
    out["commonappdata/GOG.com/supportInstaller/uninstall.dll"] = "x";
    out[root + "__redist/DirectX/DXSETUP.exe"] = "x";
    return out;
}

class Installer : public testing::Test {
protected:
    void SetUp() override {
        std::string t = (fs::temp_directory_path() / "pc2 Türkçe ığşİ Straße XXXXXX").string();
        ASSERT_NE(::mkdtemp(t.data()), nullptr);
        dir = t;
        fs::create_directories(dir / "bin");
        fs::create_directory(dir / "home");
        fs::create_symlink(FAKE_INNOEXTRACT, dir / "bin/innoextract");
        old_path = std::getenv("PATH");
        ::setenv("PATH", ((dir / "bin").string() + ":" + old_path).c_str(), 1);
        ::setenv("HOME", (dir / "home").c_str(), 1);
        ::setenv("XDG_DATA_HOME", (dir / "home/data").c_str(), 1);
        ::setenv("XDG_CONFIG_HOME", (dir / "home/config").c_str(), 1);
        ::setenv("XDG_STATE_HOME", (dir / "home/state").c_str(), 1);
        paths = Paths::from_environment();
        setup = dir / "indirilenler/setup pizza (german) ü.exe";
    }
    void TearDown() override {
        detail::free_bytes_override = {};
        ::setenv("PATH", old_path.c_str(), 1);
        std::error_code ec;
        for (fs::recursive_directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
            if (it->is_directory() && !it->is_symlink()) fs::permissions(it->path(), fs::perms::owner_all, fs::perm_options::add, ec);
        fs::remove_all(dir);
    }
    // `directives` run before the files, `after` behind them; `tail` is binary data behind the text.
    static void make_setup(const fs::path& at, const Files& files, const std::string& directives = "", const std::string& after = "", const std::string& tail = "", const std::string& title = "Pizza Connection 2\n1175067557") {
        std::string text = "FAKE-INNO\n" + title + "\n" + directives;
        for (const auto& [name, content] : files) {
            text += "file " + std::to_string(content.size()) + " " + name + "\n";
            if (!name.contains("..")) put(at.string() + ".payload/" + name, content);
        }
        put(at, text + after + "end\n" + tail);
    }
    static std::string loader_table(uint32_t total_size, uint32_t data_offset) {
        std::string t("rDlPtS\xCD\xE6\xD7\x7B\x0B\x2A", 12);
        for (const uint32_t v : {1u, total_size, 0u, 0u, 0u, 0u, data_offset, 0u}) t.append(reinterpret_cast<const char*>(&v), 4);
        return t;
    }
    Result import(const fs::path& destination = {}, const ProgressFn& progress = {}) { return import_gog(paths, setup, destination, progress, cancel); }
    static size_t count(const fs::path& p) { std::error_code ec; return size_t(std::distance(fs::directory_iterator(p, ec), {})); }
    static void expect_game(const fs::path& at, const Files& files) {
        for (const auto& [name, content] : files) EXPECT_EQ(get(at / name), content) << name;
    }

    fs::path dir, setup;
    std::string old_path;
    Paths paths;
    std::atomic<bool> cancel{false};
};

std::vector<std::string> names(const detail::Layout& l) {
    std::vector<std::string> out;
    for (const auto& f : l.kept) out.push_back(f.path);
    return out;
}
std::vector<detail::FileEntry> entries(const Files& files) {
    std::vector<detail::FileEntry> out;
    for (const auto& [k, v] : files) out.push_back({k, v.size(), {}});
    return out;
}
} // namespace

// ---- pure functions ------------------------------------------------------------------------------------------
TEST(InstallerNames, SafeRelativePaths) {
    for (const char* ok : {"a", "Resources/main.pak", "FAST FOOD TYCOON II.VER", "ığş/Größe.iso", "..a/b..", "a@2x.jpg"}) EXPECT_TRUE(detail::is_safe_relative(ok)) << ok;
    for (const char* bad : {"", "/a", "../a", "a/../b", "a/..", "a//b", "a/", "./a", "a\\b", "..\\a", "C:/a", "a:b", "a\nb", "a\xFFz", "\xC0\xAF"}) EXPECT_FALSE(detail::is_safe_relative(bad)) << bad;
}
TEST(InstallerNames, Sha256OfKnownVector) {
    EXPECT_EQ(detail::sha256_text("abc"), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}
TEST(InstallerLayout, SameFilesForEveryInstallerVariant) {
    const auto reference = names(detail::plan_layout(entries(game_files())));
    ASSERT_EQ(reference.size(), game_files().size());
    const auto at_top = detail::plan_layout(entries(with_extras(game_files())));
    EXPECT_EQ(names(at_top), reference);
    EXPECT_EQ(at_top.root, "");
    const auto in_app = detail::plan_layout(entries(with_extras(game_files(), "app/")));
    EXPECT_EQ(names(in_app), reference);
    EXPECT_EQ(in_app.root, "app/");
    auto other_build = with_extras(game_files());
    other_build["goggame-1175067557.script"] = other_build["tmp/another.dll"] = other_build["__support/x.txt"] = other_build["unins000.exe"] = other_build["galaxy_pizza_tycoon2_2.0.0.3.exe"] = "x";
    EXPECT_EQ(names(detail::plan_layout(entries(other_build))), reference);
}
TEST(InstallerLayout, NeedsArchiveNextToExecutable) {
    EXPECT_FALSE(detail::plan_layout({{"fastfood2.exe", 1, {}}, {"other/Resources/main.pak", 1, {}}}).found);
}
TEST(InstallerKnown, ReleasesReplaceExistingFiles) {
    for (const auto& r : detail::known_releases()) {
        const auto files = detail::files_of(r);
        EXPECT_EQ(files.size(), 52u) << r.id;
        for (const auto& replaced : r.replaced) {
            const auto it = std::ranges::find(files, replaced.path, &detail::FileEntry::path);
            ASSERT_NE(it, files.end()) << replaced.path;
            EXPECT_EQ(it->digest, replaced.digest);
        }
    }
}
TEST(InstallerOutput, ParsesProgress) {
    EXPECT_NEAR(*detail::parse_extract_line("\x1b[K[===>    ] 12.3%   170 MiB/s").fraction, 0.123, 1e-9);
    EXPECT_EQ(detail::parse_extract_line("\x1b[K - \"Resources/a \"b\".pak\" [en-US]").file, "Resources/a \"b\".pak");
    EXPECT_FALSE(detail::parse_extract_line("Done.").fraction);
}

// ---- inspection ----------------------------------------------------------------------------------------------
namespace {
constexpr size_t kArchive = 0x178940, kFurniture = 0x16d160;
std::string program_bytes() {
    std::string program(0x180000, '\0');
    for (size_t i = 0; i < program.size(); ++i) if (i % 8 != 7) program[i] = char('a' + i / 8 % 26);
    program.replace(kArchive, 20, "ResourceFile-ID-7654");
    program.replace(kFurniture + kProgramFurnitureBytes - 4, 4, std::string("\x0c\0\0\0", 4));
    return program;
}
} // namespace

// What is only in the program: read from it once, and then from our copy.
TEST_F(Installer, ContentOfTheProgramOutlivesIt) {
    const fs::path game = dir / "game", old = paths.data / "program-texts.ldf";
    const auto program = program_bytes();
    put(game / "FastFood2.EXE", program);
    put(old, "from an earlier version");
    const auto content = program_content(paths, game);
    ASSERT_TRUE(content);
    ASSERT_EQ(content->texts.size(), kProgramTexts);
    EXPECT_EQ(content->texts[0], program.substr(0x163e7c, 0x163e7f - 0x163e7c));
    EXPECT_EQ(content->archive, program.substr(kArchive, kProgramArchiveBytes));
    EXPECT_EQ(content->furniture, program.substr(kFurniture, kProgramFurnitureBytes));
    EXPECT_FALSE(fs::exists(old));
    const auto same = [&] {
        const auto c = program_content(paths, game);
        return c && c->texts == content->texts && c->archive == content->archive && c->furniture == content->furniture;
    };
    put(paths.program_content(), "damaged");
    EXPECT_TRUE(same());                                // and repairs the copy
    fs::remove(game / "FastFood2.EXE");
    EXPECT_TRUE(same());
    put(game / "fastfood2.exe", "another program");
    EXPECT_TRUE(same());                                // nobody looks at it any more
    fs::remove(game / "fastfood2.exe");
    const std::string copy = get(paths.program_content());
    put(paths.program_content(), copy.substr(0, copy.size() - 1));
    EXPECT_FALSE(program_content(paths, game));         // cut off
    put(paths.program_content(), copy + "x");
    EXPECT_FALSE(program_content(paths, game));
    put(game / "fastfood2.exe", "too short");
    EXPECT_FALSE(program_content(paths, game));
}
TEST_F(Installer, InspectReportsContents) {
    std::string version;
    for (const char c : std::string_view("ProductVersion\0" "1.004 (1.006 DE) Hotfix.[42]\0", 44)) { version += c; version += '\0'; }
    make_setup(setup, with_extras(game_files()), "", "", version);
    const auto info = inspect(setup);
    EXPECT_EQ(info.error, "");
    EXPECT_TRUE(info.is_inno && info.is_pizza2);
    EXPECT_EQ(info.title, "Pizza Connection 2");
    EXPECT_EQ(info.setup_version, "1.004 (1.006 DE) Hotfix");
    EXPECT_EQ(info.build_id, "42");
    EXPECT_EQ(info.inno_version, "5.5.7 (unicode)");
    EXPECT_EQ(info.languages, std::vector<std::string>{"en-US"});
    uint64_t bytes = detail::kHeadroom;
    for (const auto& [k, v] : game_files()) bytes += v.size();
    EXPECT_EQ(info.required_bytes, bytes);
}
TEST_F(Installer, RejectsUnusableFiles) {
    EXPECT_EQ(import().error, Error::NotFound);
    put(setup, "just text\n");
    EXPECT_EQ(import().error, Error::NotInno);
    put(setup, "NEW-INNO\n");
    EXPECT_EQ(import().error, Error::NotInno);
    EXPECT_TRUE(inspect(setup).is_inno); // an Inno installer, but too new or damaged
    make_setup(setup, {{"othergame.exe", "x"}}, "", "", "", "Other Game\n1");
    const auto r = import();
    EXPECT_EQ(r.error, Error::NotPizza2);
    EXPECT_TRUE(r.message.contains("Other Game"));
    EXPECT_FALSE(fs::exists(paths.installs()));
}
TEST_F(Installer, RejectsTruncatedDownload) {
    make_setup(setup, game_files(), "", "", loader_table(5'000'000, 1));
    const auto r = import();
    EXPECT_EQ(r.error, Error::InvalidData);
    EXPECT_TRUE(r.message.contains("incomplete")) << r.message;
}
TEST_F(Installer, ReportsMissingBinParts) {
    make_setup(setup, game_files(), "", "", loader_table(1, 0));
    auto info = inspect(setup);
    EXPECT_EQ(info.code, Error::MissingBin);
    ASSERT_EQ(info.missing_bin_files.size(), 1u);
    EXPECT_EQ(info.missing_bin_files[0].filename(), "setup pizza (german) ü-1.bin");

    put(setup.parent_path() / "setup pizza (german) ü-1.bin", "part");
    put(setup.parent_path() / "SETUP pizza (german) ü-3.BIN", "part");
    info = inspect(setup);
    EXPECT_EQ(info.bin_files.size(), 2u);
    ASSERT_EQ(info.missing_bin_files.size(), 1u);
    EXPECT_EQ(info.missing_bin_files[0].filename(), "setup pizza (german) ü-2.bin");
    EXPECT_EQ(import().error, Error::MissingBin);
}
TEST_F(Installer, ReportsBinPartMissedOnlyWhileExtracting) {
    make_setup(setup, game_files(), "slice parts-2.bin\n");
    const auto r = import();
    EXPECT_EQ(r.error, Error::MissingBin);
    EXPECT_TRUE(r.message.contains("parts-2.bin"));
    EXPECT_FALSE(fs::exists(paths.installs()));
}
TEST_F(Installer, RefusesTraversalNames) {
    for (const char* name : {"../evil.txt", "Resources/../../evil.txt", "/tmp/evil.txt", "tmp/..\\evil"}) {
        auto files = game_files();
        files[name] = "evil";
        fs::remove_all(setup.parent_path());
        make_setup(setup, files);
        EXPECT_EQ(import().error, Error::InvalidData) << name;
    }
    EXPECT_FALSE(fs::exists(paths.installs()));
}
TEST_F(Installer, RefusesLinksAndShortFiles) {
    make_setup(setup, game_files(), "", "link Resources/evil\n");
    EXPECT_EQ(import().error, Error::InvalidData);
    make_setup(setup, game_files(), "", "shorten Resources/main.pak\n");
    EXPECT_EQ(import().error, Error::InvalidData);
    EXPECT_FALSE(fs::exists(paths.installs()));
}

// ---- import --------------------------------------------------------------------------------------------------
TEST_F(Installer, ImportsOnlyTheGameAndRecordsIt) {
    make_setup(setup, with_extras(game_files()));
    std::vector<Stage> stages;
    double last = 0;
    const auto r = import({}, [&](const Progress& p) {
        if (stages.empty() || stages.back() != p.stage) { stages.push_back(p.stage); last = 0; }
        EXPECT_GE(p.fraction, last);
        EXPECT_LE(p.fraction, 1.0);
        last = p.fraction;
    });
    ASSERT_TRUE(r) << r.message;
    EXPECT_EQ(stages, (std::vector{Stage::Inspect, Stage::CheckSpace, Stage::Extract, Stage::Verify, Stage::Commit, Stage::Done}));
    const fs::path game = r.installation->game_dir;
    EXPECT_EQ(game.parent_path(), fs::canonical(paths.installs()));
    EXPECT_EQ(count(paths.installs()), 1u);
    expect_game(game, game_files());
    EXPECT_EQ(size_t(std::ranges::count_if(fs::recursive_directory_iterator(game), [](const auto& e) { return e.is_regular_file(); })), game_files().size() + 1);
    const auto m = detail::load_manifest(game);
    ASSERT_TRUE(m);
    EXPECT_EQ(m->files.size(), game_files().size());
    EXPECT_EQ(m->installer_sha256, detail::sha256_text(get(setup)));
    EXPECT_TRUE(validate(paths, game, true).ok);
    // Not the GOG 1.004 executable: imported, but marked as unsupported.
    EXPECT_FALSE(r.installation->version.supported);
    EXPECT_EQ(r.installation->version.id, "unknown");
    EXPECT_FALSE(r.message.empty());
    EXPECT_EQ(count(paths.log_file().parent_path()), 1u);
}
TEST_F(Installer, ImportsLayoutInsideApp) {
    make_setup(setup, with_extras(game_files(), "app/"));
    const auto r = import();
    ASSERT_TRUE(r) << r.message;
    expect_game(r.installation->game_dir, game_files());
    EXPECT_FALSE(fs::exists(r.installation->game_dir / "app"));
    EXPECT_FALSE(fs::exists(r.installation->game_dir / "webcache.zip"));
}
TEST_F(Installer, NoSpaceWritesNothing) {
    make_setup(setup, game_files());
    detail::free_bytes_override = [](const fs::path&) { return uint64_t(1'000'000); };
    const auto r = import(dir / "sd card");
    EXPECT_EQ(r.error, Error::NoSpace);
    EXPECT_TRUE(r.message.contains("1 MB available")) << r.message;
    EXPECT_FALSE(fs::exists(dir / "sd card"));
}
TEST_F(Installer, DamagedInstallerLeavesNothing) {
    make_setup(setup, game_files(), "", "corrupt\n");
    const auto r = import();
    EXPECT_EQ(r.error, Error::ExtractFailed);
    EXPECT_TRUE(r.message.contains("zlib")) << r.message;
    EXPECT_FALSE(fs::exists(paths.installs()));
}
TEST_F(Installer, CancelLeavesNothing) {
    make_setup(setup, game_files(), "", "sleep 30\n");
    const auto start = std::chrono::steady_clock::now();
    const auto r = import({}, [&](const Progress& p) { if (p.stage == Stage::Extract && p.current_file.contains("Resources")) cancel = true; });
    EXPECT_EQ(r.error, Error::Cancelled);
    EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::seconds(5));
    EXPECT_FALSE(fs::exists(paths.data));
}
TEST_F(Installer, CancelWhileVerifyingLeavesNothing) {
    make_setup(setup, game_files());
    EXPECT_EQ(import({}, [&](const Progress& p) { if (p.stage == Stage::Verify) cancel = true; }).error, Error::Cancelled);
    EXPECT_FALSE(fs::exists(paths.installs()));
}
TEST_F(Installer, RecoversFromKilledImportButSparesRunningOne) {
    const fs::path root = dir / "sd card";
    make_setup(setup, game_files(), "", "sleep 1\nfile 7 cs.txt\nfile 7 cs.txt\nsleep 1\n");
    const pid_t pid = ::fork();
    if (pid == 0) { import(root); ::_exit(0); }
    const auto wait_for = [](auto&& condition) {
        for (int i = 0; i < 500; ++i) {
            if (condition()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return false;
    };
    const auto partial = [&] {
        std::error_code ec;
        for (const auto& e : fs::directory_iterator(root, ec))
            if (fs::exists(e.path() / "content/cs.txt", ec)) return true;
        return false;
    };
    ASSERT_TRUE(wait_for(partial));
    EXPECT_FALSE(remove_stale_staging(paths)); // still running
    EXPECT_TRUE(partial());
    ::kill(pid, SIGKILL);
    ::waitpid(pid, nullptr, 0);
    EXPECT_EQ(count(root), 1u);
    EXPECT_TRUE(list_installations(paths).empty());
    put(root / "pizza2.staging-of-someone-else/file", "keep");
    EXPECT_TRUE(wait_for([&] { return remove_stale_staging(paths); })); // once the orphaned extractor has gone
    EXPECT_EQ(count(root), 1u);
    EXPECT_EQ(get(root / "pizza2.staging-of-someone-else/file"), "keep");
    make_setup(setup, game_files());
    EXPECT_TRUE(import(root));
}
TEST_F(Installer, ReimportIsRefusedAndKeepsSaves) {
    make_setup(setup, game_files());
    const auto first = import();
    ASSERT_TRUE(first);
    const fs::path game = first.installation->game_dir;
    put(game / "save/games/save_001.piz", "progress");
    put(paths.saves() / "save_002.piz", "progress");
    auto r = import();
    EXPECT_EQ(r.error, Error::AlreadyImported);
    ASSERT_TRUE(r.installation);
    EXPECT_EQ(r.installation->game_dir, game);
    // The same game from a different setup file.
    make_setup(setup, with_extras(game_files()));
    EXPECT_EQ(import().error, Error::AlreadyImported);
    fs::remove(game / "language.ldf");
    r = import();
    EXPECT_EQ(r.error, Error::AlreadyImported);
    EXPECT_TRUE(r.message.contains("Repair")) << r.message;
    EXPECT_EQ(get(game / "save/games/save_001.piz"), "progress");
    EXPECT_EQ(get(paths.saves() / "save_002.piz"), "progress");
    EXPECT_EQ(count(paths.installs()), 1u);
}
TEST_F(Installer, OtherDataWithSameExecutableGetsItsOwnDirectory) {
    make_setup(setup, game_files());
    const auto first = import();
    auto german = game_files();
    german["language.ldf"] = "Größe";
    make_setup(setup, german);
    const auto second = import();
    ASSERT_TRUE(first && second) << second.message;
    EXPECT_NE(first.installation->id, second.installation->id);
    expect_game(first.installation->game_dir, game_files());
    expect_game(second.installation->game_dir, german);
}
TEST_F(Installer, ReadOnlySource) {
    if (::geteuid() == 0) GTEST_SKIP() << "root ignores permissions";
    make_setup(setup, game_files());
    fs::permissions(setup, fs::perms::owner_read);
    fs::permissions(setup.parent_path(), fs::perms::owner_read | fs::perms::owner_exec);
    EXPECT_TRUE(import());
}
TEST_F(Installer, UnwritableDestination) {
    if (::geteuid() == 0) GTEST_SKIP() << "root ignores permissions";
    make_setup(setup, game_files());
    fs::create_directory(dir / "locked");
    fs::permissions(dir / "locked", fs::perms::owner_read | fs::perms::owner_exec);
    EXPECT_EQ(import(dir / "locked").error, Error::Io);
    EXPECT_EQ(import(dir / "locked/new").error, Error::Io);
}

// ---- validation and repair ------------------------------------------------------------------------------------
TEST_F(Installer, RepairRestoresOnlyWhatIsBroken) {
    make_setup(setup, with_extras(game_files()));
    const auto r = import();
    ASSERT_TRUE(r);
    const fs::path game = r.installation->game_dir;
    auto changed = game_files()["Resources/main.pak"];
    changed[100] = 'X';
    put(game / "Resources/main.pak", changed);
    put(game / "Resources/iso.pak", "short");
    fs::remove_all(game / "Isokarten");
    fs::rename(game / "cs.txt", game / "CS.TXT");       // still found
    put(game / "save/games/save_001.piz", "progress");
    put(game / "Resources/mod.pak", "mod");
    const auto untouched = fs::last_write_time(game / "Resources/sound.pak");

    EXPECT_EQ(validate(paths, game, false).issues.size(), 3u);
    const auto v = validate(paths, game, true);
    EXPECT_FALSE(v.ok);
    std::map<std::string, Kind> found;
    for (const auto& i : v.issues) found[i.file] = i.kind;
    EXPECT_EQ(found, (std::map<std::string, Kind>{{"Resources/main.pak", Kind::Damaged}, {"Resources/iso.pak", Kind::WrongSize}, {"Isokarten/Köln Straße.iso", Kind::Missing}, {"Isokarten/İstanbul ığş.iso", Kind::Missing}}));

    const auto fixed = repair(paths, *r.installation, setup, {}, cancel);
    ASSERT_TRUE(fixed) << fixed.message;
    EXPECT_TRUE(validate(paths, game, true).ok);
    EXPECT_EQ(get(game / "save/games/save_001.piz"), "progress");
    EXPECT_EQ(get(game / "Resources/mod.pak"), "mod");
    EXPECT_FALSE(fs::exists(game / "cs.txt"));
    EXPECT_EQ(fs::last_write_time(game / "Resources/sound.pak"), untouched);
    EXPECT_EQ(count(paths.installs()), 1u);
}
TEST_F(Installer, RestoresMissingProgramDataWithoutReinstallingTheExecutable) {
    auto files = game_files();
    files["fastfood2.exe"] = program_bytes();
    make_setup(setup, with_extras(files, "app/"));
    const auto r = import();
    ASSERT_TRUE(r);
    const fs::path game = r.installation->game_dir;
    ASSERT_TRUE(program_content(paths, game));
    const auto bytes = get(paths.program_content());
    ASSERT_TRUE(fs::remove(game / "fastfood2.exe"));
    Paths moved = paths;
    moved.data = dir / "new data";
    EXPECT_TRUE(validate(paths, game, false).ok);
    for (const bool full : {false, true}) {
        const auto v = validate(moved, game, full);
        ASSERT_EQ(v.issues.size(), 1u);
        EXPECT_TRUE(v.issues.front().required);
        EXPECT_FALSE(v.ok);
    }
    EXPECT_FALSE(fs::exists(moved.program_content()));
    const auto fixed = repair(moved, *r.installation, setup, {}, cancel);
    ASSERT_TRUE(fixed) << fixed.message;
    EXPECT_EQ(get(moved.program_content()), bytes);
    EXPECT_TRUE(validate(moved, game, true).ok);
    EXPECT_FALSE(fs::exists(game / "fastfood2.exe"));

    put(paths.program_content(), "damaged");
    EXPECT_FALSE(validate(paths, game, false).ok);
    put(game / "save/games/save_001.piz", "progress");
    EXPECT_EQ(import().error, Error::AlreadyImported);
    EXPECT_EQ(get(paths.program_content()), bytes);
    EXPECT_TRUE(validate(paths, game, true).ok);
    EXPECT_FALSE(fs::exists(game / "fastfood2.exe"));
    EXPECT_EQ(get(game / "save/games/save_001.piz"), "progress");

    fs::remove(paths.program_content());
    make_setup(setup, files); // Identical payload, different installer.
    EXPECT_EQ(import().error, Error::AlreadyImported);
    EXPECT_EQ(get(paths.program_content()), bytes);
    EXPECT_FALSE(fs::exists(game / "fastfood2.exe"));
}

TEST_F(Installer, RejectsMismatchedProgramDataBeforeRepairOrReimport) {
    auto files = game_files();
    files["fastfood2.exe"] = program_bytes();
    make_setup(setup, files);
    const auto r = import();
    ASSERT_TRUE(r);
    const fs::path game = r.installation->game_dir;
    fs::remove(game / "fastfood2.exe");
    fs::remove(game / "Resources/main.pak");
    files["fastfood2.exe"][kArchive + 100] ^= 1;
    make_setup(setup, files); // Same installer listing, different bytes.
    EXPECT_EQ(repair(paths, *r.installation, setup, {}, cancel).error, Error::InvalidData);
    EXPECT_EQ(import().error, Error::InvalidData);
    EXPECT_FALSE(fs::exists(paths.program_content()));
    EXPECT_FALSE(fs::exists(game / "Resources/main.pak"));
    EXPECT_FALSE(fs::exists(game / "fastfood2.exe"));
}

TEST_F(Installer, OnlyFilesThatTheGameReadsAreProblems) {
    auto files = game_files();
    files["fastfood2.exe"] = program_bytes();
    make_setup(setup, files);
    const auto r = import();
    ASSERT_TRUE(r);
    const fs::path game = r.installation->game_dir;
    ASSERT_TRUE(program_content(paths, game));
    const auto intact = [&] { return validate(paths, game, false).ok && validate(paths, game, true).ok && repair(paths, *r.installation, setup, {}, cancel).message == "All files are intact."; };
    put(game / "binkw32.dll", "damaged");
    EXPECT_TRUE(intact());
    EXPECT_EQ(get(game / "binkw32.dll"), "damaged");
    fs::remove(game / "binkw32.dll");
    fs::remove(game / "fastfood2.exe");
    EXPECT_TRUE(intact());
    EXPECT_FALSE(fs::exists(game / "binkw32.dll") || fs::exists(game / "fastfood2.exe"));
    for (const auto& [file, content] : game_files()) {
        if (file == "binkw32.dll" || file == "fastfood2.exe") continue;
        fs::remove(game / file);
        const auto v = validate(paths, game, false);
        EXPECT_FALSE(v.ok) << file;
        ASSERT_EQ(v.issues.size(), 1u) << file;
        EXPECT_EQ(v.issues[0].file, file);
        put(game / file, content);
    }
    EXPECT_TRUE(intact());
}
TEST_F(Installer, QuickValidationNoticesAChangedExecutable) {
    make_setup(setup, game_files());
    const auto r = import();
    ASSERT_TRUE(r);
    const fs::path game = r.installation->game_dir;
    auto exe = game_files()["fastfood2.exe"];
    exe.back() ^= 1;
    put(game / "fastfood2.exe", exe);
    fs::remove(game / "cs.txt");
    const auto v = validate(paths, game, false);
    std::map<std::string, std::pair<Kind, bool>> found;
    for (const auto& i : v.issues) found[i.file] = {i.kind, i.required};
    EXPECT_EQ(found, (std::map<std::string, std::pair<Kind, bool>>{{"fastfood2.exe", {Kind::Damaged, true}}, {"cs.txt", {Kind::Missing, false}}}));
}
TEST_F(Installer, RepairWithOtherInstallerChangesNothing) {
    make_setup(setup, game_files());
    const auto r = import();
    const fs::path game = r.installation->game_dir;
    put(game / "language.ldf", "broken");
    put(game / "cs.txt", "broken");
    auto other = game_files();
    other["language.ldf"] = "other text";
    make_setup(setup, other);
    EXPECT_EQ(repair(paths, *r.installation, setup, {}, cancel).error, Error::InvalidData);
    EXPECT_EQ(get(game / "cs.txt"), "broken");
    EXPECT_EQ(count(paths.installs()), 1u);
}
TEST_F(Installer, RepairRebuildsDamagedManifest) {
    make_setup(setup, game_files());
    const auto r = import();
    const fs::path game = r.installation->game_dir;
    put(game / "manifest.json", "{\"format\": \"pizza2-native-man");
    fs::remove(game / "Resources/iso.pak");
    put(game / "save/menu/x.men", "mine");
    const auto listed = list_installations(paths);
    ASSERT_EQ(listed.size(), 1u);
    EXPECT_TRUE(listed[0].managed);
    EXPECT_FALSE(validate(paths, game, false).ok);
    const auto fixed = repair(paths, listed[0], setup, {}, cancel);
    ASSERT_TRUE(fixed) << fixed.message;
    EXPECT_TRUE(validate(paths, game, true).ok);
    EXPECT_TRUE(detail::load_manifest(game));
    EXPECT_EQ(get(game / "save/menu/x.men"), "mine");
}
TEST_F(Installer, RepairDoesNotFollowLinksOutOfTheInstallation) {
    make_setup(setup, game_files());
    const auto r = import();
    const fs::path game = r.installation->game_dir;
    fs::remove_all(game / "Resources");
    fs::create_directory(dir / "elsewhere");
    fs::create_directory_symlink(dir / "elsewhere", game / "Resources");
    EXPECT_FALSE(repair(paths, *r.installation, setup, {}, cancel));
    EXPECT_EQ(count(dir / "elsewhere"), 0u);
}
TEST_F(Installer, ManifestWithUnsafePathIsRejected) {
    detail::Manifest m;
    m.id = "x";
    m.files = {{"../../.bashrc", 1, std::string(64, 'a')}};
    put(dir / "m/manifest.json", detail::to_json(m));
    EXPECT_FALSE(detail::load_manifest(dir / "m"));
    m.files[0].path = "a";
    put(dir / "m/manifest.json", detail::to_json(m));
    EXPECT_TRUE(detail::load_manifest(dir / "m"));
}

// ---- existing installations -------------------------------------------------------------------------------------
TEST_F(Installer, RejectsIncompleteNewRegistrationsEvenWithCachedProgramData) {
    const fs::path game = dir / "external";
    put(game / "fastfood2.exe", program_bytes());
    ASSERT_TRUE(program_content(paths, game));
    EXPECT_EQ(register_directory(paths, game).error, Error::NotPizza2);
    fs::remove(game / "fastfood2.exe");
    put(game / "Resources/main.pak", "archive");
    EXPECT_EQ(register_directory(paths, game).error, Error::NotPizza2);
    EXPECT_TRUE(list_installations(paths).empty());
}

TEST_F(Installer, RegistersReadOnlyDirectoryWithoutTouchingIt) {
    const fs::path game = dir / "CD Größe/PIZZA";
    for (const auto& [name, content] : game_files()) put(game / detail::ascii_lower(name), content);
    for (const auto& d : {game / "resources", game / "isokarten", game}) fs::permissions(d, fs::perms::owner_read | fs::perms::owner_exec);
    EXPECT_EQ(register_directory(paths, dir / "home").error, Error::NotPizza2);
    EXPECT_EQ(register_directory(paths, dir / "nowhere").error, Error::NotFound);
    ASSERT_TRUE(register_directory(paths, game));
    const auto again = register_directory(paths, game / ".");
    ASSERT_TRUE(again);
    const auto listed = list_installations(paths);
    ASSERT_EQ(listed.size(), 1u);
    EXPECT_FALSE(listed[0].managed);
    EXPECT_EQ(listed[0].id, again.installation->id);
    EXPECT_TRUE(validate(paths, game, true).ok);
    EXPECT_FALSE(validate(paths, game, true).version.supported);
    make_setup(setup, game_files());
    EXPECT_EQ(repair(paths, listed[0], setup, {}, cancel).error, Error::InvalidData);
    EXPECT_EQ(count(game), 7u);
}
TEST_F(Installer, DetectsOtherLaunchers) {
    const fs::path home = dir / "home";
    const auto install = [&](const fs::path& at) { for (const auto& [n, c] : game_files()) put(at / n, c); return fs::canonical(at); };
    const auto steam = install(dir / "SD Kart/SteamLibrary/steamapps/common/Pizza Connection 2");
    put(home / "data/Steam/steamapps/libraryfolders.vdf", "\"libraryfolders\"\n{\n\t\"0\"\n\t{\n\t\t\"path\"\t\t\"" + (dir / "SD Kart/SteamLibrary").string() + "\"\n\t\t\"apps\"\n\t\t{\n\t\t\t\"599000\"\t\t\"1\"\n\t\t}\n\t}\n}\n");
    put(dir / "SD Kart/SteamLibrary/steamapps/appmanifest_599000.acf", "\"AppState\"\n{\n\t\"appid\"\t\t\"599000\"\n\t\"installdir\"\t\t\"Pizza Connection 2\"\n}\n");
    const auto heroic = install(dir / "heroic/PC2");
    put(home / "config/heroic/gog_store/installed.json", R"({"installed":[{"appName":"1","install_path":"/x"},{"appName":"1175067557","install_path":")" + heroic.string() + "\"}]}");
    const auto lutris = install(dir / "prefix/drive_c/GOG Games/PC2");
    put(home / "data/lutris/games/pc2-1.yml", "game:\n  exe: drive_c/GOG Games/PC2/FastFood2.exe\n  prefix: '" + (dir / "prefix").string() + "'\n");
    const auto galaxy = install(dir / "mini/Pizza Connection 2");
    put(home / "config/minigalaxy/config.json", "{\"install_dir\": \"" + (dir / "mini").string() + "\"}");
    install(dir / "undetected");
    std::map<fs::path, std::string> found;
    for (const auto& i : detect_external()) found[i.game_dir] = i.version.source;
    EXPECT_EQ(found, (std::map<fs::path, std::string>{{steam, "steam"}, {heroic, "directory"}, {lutris, "directory"}, {galaxy, "directory"}}));
}

// ---- command line ----------------------------------------------------------------------------------------------
TEST_F(Installer, CommandLine) {
    const auto run = [&](std::vector<std::string> args) { return run_cli(args); };
    EXPECT_EQ(run({}), std::nullopt);
    EXPECT_EQ(run({"--game-dir", "/x", "--fullscreen"}), std::nullopt);
    EXPECT_EQ(run({"--import-gog"}), 2);
    EXPECT_EQ(run({"--import-gog", setup.string(), "--gmae-dir", "x"}), 2);
    EXPECT_EQ(run({"--verify-installation", "--list-installations"}), 2);
    EXPECT_EQ(run({"--verify-installation"}), 3);
    EXPECT_EQ(run({"--import-gog", setup.string()}), 3);
    put(setup, "text\n");
    EXPECT_EQ(run({"--import-gog", setup.string()}), 4);
    make_setup(setup, game_files());
    const std::string data = (dir / "başka veri").string();
    ASSERT_EQ(run({"--import-gog=" + setup.string(), "--data-dir", data}), 0);
    paths.data = data;
    const auto listed = list_installations(paths);
    ASSERT_EQ(listed.size(), 1u);
    EXPECT_EQ(Settings::load(paths.config_file()).game_dir, listed[0].game_dir);
    EXPECT_EQ(run({"--import-gog", setup.string(), "--data-dir", data}), 6);
    EXPECT_EQ(run({"--list-installations", "--data-dir", data}), 0);
    EXPECT_EQ(run({"--config-dir", (dir / "other config").string(), "--list-installations"}), 0);
    EXPECT_EQ(run({"--list-installations", "--config-dir"}), 2);
    EXPECT_EQ(run({"--config-dir", (dir / "other config").string(), "--data-dir", (dir / "empty").string(), "--validate-assets"}), 3); // not the default configuration
    EXPECT_EQ(run({"--validate-assets"}), 0); // through the configured directory
    EXPECT_EQ(run({"--verify-installation"}), 8);
    put(listed[0].game_dir / "language.ldf", std::string(game_files()["language.ldf"].size(), 'x'));
    EXPECT_EQ(run({"--validate-assets"}), 0);
    EXPECT_EQ(run({"--verify-installation", "--game-dir", listed[0].game_dir.string()}), 7);
    EXPECT_EQ(run({"--repair-installation", "--data-dir", data}), 0); // installer path from the manifest
    EXPECT_EQ(run({"--verify-installation"}), 8);
}

// ---- the real installer ----------------------------------------------------------------------------------------
TEST_F(Installer, RealGogInstaller) {
    const char* real = std::getenv("PC2_GOG_INSTALLER");
    if (!real) GTEST_SKIP() << "PC2_GOG_INSTALLER is not set";
    ::setenv("PATH", old_path.c_str(), 1);
    setup = real;
    const auto timed = [](const char* what, auto&& f) {
        const auto t = std::chrono::steady_clock::now();
        auto r = f();
        std::printf("%s: %.2f s\n", what, std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count());
        return r;
    };
    const auto info = timed("inspect", [&] { return inspect(setup); });
    ASSERT_EQ(info.error, "");

    EXPECT_EQ(timed("cancel at 40 %", [&] { return import({}, [&](const Progress& p) { if (p.stage == Stage::Extract && p.fraction > 0.4) cancel = true; }); }).error, Error::Cancelled);
    EXPECT_FALSE(fs::exists(paths.installs()));
    cancel = false;

    const auto r = timed("import", [&] { return import(); });
    ASSERT_TRUE(r) << r.message;
    EXPECT_EQ(r.installation->id, "gog-1.004-en-20623");
    EXPECT_TRUE(r.installation->version.supported);
    const fs::path game = r.installation->game_dir;
    const auto known = detail::files_of(*detail::known_by_id(r.installation->id));
    const auto m = detail::load_manifest(game);
    ASSERT_TRUE(m);
    ASSERT_EQ(m->files.size(), known.size());
    for (size_t i = 0; i < m->files.size(); ++i) {
        EXPECT_EQ(m->files[i].path, known[i].path);
        EXPECT_EQ(m->files[i].size, known[i].size);
        EXPECT_EQ(m->files[i].digest, known[i].digest);
    }
    EXPECT_EQ(import().error, Error::AlreadyImported);
    EXPECT_TRUE(timed("quick validation", [&] { return validate(paths, game, false); }).ok);
    EXPECT_TRUE(timed("full validation", [&] { return validate(paths, game, true); }).ok);

    {
        std::fstream pak(game / "Resources/main.pak", std::ios::in | std::ios::out | std::ios::binary);
        pak.seekp(1'000'000);
        pak.write("damage", 6);
    }
    fs::remove(game / "Isokarten/Ber.iso");
    put(game / "save/games/save_001.piz", "progress");
    EXPECT_EQ(validate(paths, game, true).issues.size(), 2u);
    EXPECT_TRUE(timed("repair of 2 files", [&] { return repair(paths, *r.installation, setup, {}, cancel); }));
    EXPECT_TRUE(validate(paths, game, true).ok);
    EXPECT_EQ(get(game / "save/games/save_001.piz"), "progress");

    fs::remove(game / "manifest.json"); // still recognised by its executable
    EXPECT_TRUE(validate(paths, game, true).ok);
    put(game / "language.ldf", "translated"); // runs with the same executable, but matches no release
    EXPECT_TRUE(identify(game).supported);
    EXPECT_EQ(identify(game).id, "gog-1.004");
}
