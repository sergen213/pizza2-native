#include <csignal>
#include <cstdlib>
#include <algorithm>
#include <format>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <map>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include "installer/art_pack.h"
#include "installer/cli.h"
#include "installer/internal.h"
#include "art_tar.h"

namespace fs = std::filesystem;
using namespace pc2;
using namespace pc2::installer;
using namespace pc2::installer::test;

namespace {
void put(const fs::path& p, std::string_view s) { fs::create_directories(p.parent_path()); std::ofstream(p, std::ios::binary) << s; }
std::string get(const fs::path& p) { std::ifstream in(p, std::ios::binary); return {std::istreambuf_iterator<char>(in), {}}; }

class Art : public testing::Test {
protected:
    void SetUp() override {
        std::string t = (fs::temp_directory_path() / "pc2 art ığş XXXXXX").string();
        ASSERT_NE(::mkdtemp(t.data()), nullptr);
        dir = t;
        paths = {dir / "data", dir / "config", dir / "cache", dir / "state"};
        art = paths.data / "art";
        file = dir / "indirilenler/pack.tar";
    }
    void TearDown() override { detail::free_bytes_override = {}; fs::remove_all(dir); }
    Result install(std::string_view archive, bool replace_own = false, const ProgressFn& progress = {}, const ArtPack& known = kArtPack) {
        put(file, archive);
        return install_art(ArtWork(paths), paths, file, replace_own, progress, cancel, known);
    }
    // Another process that shows the installed pictures, until it is killed.
    pid_t start_game() const {
        int ready[2];
        EXPECT_EQ(::pipe(ready), 0);
        const pid_t pid = ::fork();
        if (pid == 0) {
            const char answer = use_art(paths) ? 'y' : 'n';
            [[maybe_unused]] const ssize_t n = ::write(ready[1], &answer, 1);
            for (;;) ::pause();
        }
        char answer = 0;
        EXPECT_EQ(::read(ready[0], &answer, 1), 1);
        EXPECT_EQ(answer, 'y');
        ::close(ready[0]);
        ::close(ready[1]);
        return pid;
    }
    static void end(pid_t pid) { ::kill(pid, SIGKILL); ::waitpid(pid, nullptr, 0); }
    size_t folders() const { return size_t(std::ranges::count_if(fs::directory_iterator(paths.data), [](const auto& e) { return e.is_directory(); })); }
    // Everything below the data directory, with its content. The locks are always empty.
    std::map<std::string, std::string> data() const {
        std::map<std::string, std::string> out;
        std::error_code ec;
        for (fs::recursive_directory_iterator it(paths.data, ec), end; !ec && it != end; it.increment(ec))
            if (it->is_regular_file() && it->path().extension() != ".lock") out[it->path().lexically_relative(paths.data).string()] = get(it->path());
        return out;
    }

    fs::path dir, art, file;
    Paths paths;
    std::atomic<bool> cancel{false};
};
} // namespace

TEST_F(Art, InstallsEveryFile) {
    const std::string big(3'000'000, 'g'), folder = std::string(60, 'd') + "/" + std::string(60, 'e');
    const auto r = install(member("NOTICE.txt", "notice") + member("grounds/ber.bc1", big) + member("empty.bc7", "") + member("x.bc7", "long name", '0', folder) + member("index.json", index_of(7)) + kEnd + std::string(5120, '\0'));
    ASSERT_TRUE(r) << r.message;
    EXPECT_EQ(data(), (std::map<std::string, std::string>{{"art/NOTICE.txt", "notice"}, {"art/grounds/ber.bc1", big}, {"art/empty.bc7", ""}, {"art/" + folder + "/x.bc7", "long name"}, {"art/index.json", index_of(7)}}));
    EXPECT_EQ(folders(), 1u);
    EXPECT_FALSE(has_own_art(paths));
    EXPECT_EQ(installed_pack(paths), 7u);
    EXPECT_EQ(art_bytes(paths), 6 + big.size() + 9 + index_of(7).size());
}
TEST_F(Art, RefusesOtherContentAndKeepsTheOldPack) {
    ASSERT_TRUE(install(pack(6, {{"images/a.bc7", "old"}})));
    const auto before = data();
    const std::string index = member("index.json", index_of(7)), good = member("images/a.bc7", "new");
    std::string bad_checksum = good + index + kEnd, gnu = bad_checksum, bad_size = bad_checksum, huge = bad_checksum;
    bad_checksum[1] = 'X';
    gnu.replace(257, 8, std::string("ustar  \0", 8));
    seal(gnu, 0);
    bad_size.replace(124, 11, "0000000000x");
    seal(bad_size, 0);
    huge.replace(124, 11, "77777777777");
    seal(huge, 0);
    const std::pair<const char*, std::string> kinds[] = {
        {"absolute path", member("/tmp/a", "x") + index + kEnd},
        {"parent folder", member("images/../../a", "x") + index + kEnd},
        {"parent folder in the prefix", member("a", "x", '0', "..") + index + kEnd},
        {"empty name", member("", "x") + index + kEnd},
        {"hard link", member("a", "", '1') + index + kEnd},
        {"symbolic link", member("a", "", '2') + index + kEnd},
        {"device", member("a", "", '3') + index + kEnd},
        {"folder", member("images/", "", '5') + index + kEnd},
        {"pax header", member("a", "20 path=../../../a\n", 'x') + index + kEnd},
        {"GNU long name", member("a", "../a", 'L') + index + kEnd},
        {"same name twice", good + good + index + kEnd},
        {"file and folder of one name", member("images", "x") + good + index + kEnd},
        {"folder and file of one name", good + member("images", "x") + index + kEnd},
        {"wrong checksum", bad_checksum},
        {"GNU format", gnu},
        {"size is no number", bad_size},
        {"size beyond the end", huge},
        {"content after the end", good + index + kEnd + good},
        {"no index", good + kEnd},
        {"index is no JSON", good + member("index.json", "{") + kEnd},
        {"index is a list", good + member("index.json", "[1]") + kEnd},
        {"no schema", good + member("index.json", R"({"pack": 7})") + kEnd},
        {"unknown schema", good + member("index.json", R"({"schema": 2, "pack": 7})") + kEnd},
        {"not an archive", std::string(2000, 'z')},
        {"empty file", ""},
        {"empty archive", kEnd},
    };
    for (const auto& [kind, archive] : kinds) {
        const auto r = install(archive);
        EXPECT_EQ(r.error, Error::InvalidData) << kind << ": " << r.message;
        EXPECT_FALSE(r.message.empty()) << kind;
        EXPECT_EQ(data(), before) << kind;
    }
    EXPECT_FALSE(fs::exists(paths.data / "a"));
}
TEST_F(Art, RefusesATruncatedFile) {
    const std::string whole = pack(7, {{"a.bc7", std::string(1300, 'a')}, {"b.bc7", "b"}});
    for (size_t size = 0; size + 512 <= whole.size(); size += 256) EXPECT_EQ(install(whole.substr(0, size)).error, Error::InvalidData) << size;
    EXPECT_TRUE(data().empty());
    EXPECT_TRUE(install(whole));
}
TEST_F(Art, KnownPackNeedsItsSizeAndHash) {
    const std::string right = pack(9, {{"a.bc7", "picture"}});
    const std::string hash = detail::sha256_text(right);
    const ArtPack known{9, "pack.tar", "", right.size(), hash};
    std::string changed = right;
    changed[512] = 'P';
    EXPECT_EQ(install(changed, false, {}, known).error, Error::InvalidData);
    EXPECT_EQ(install(right + std::string(512, '\0'), false, {}, known).error, Error::InvalidData);
    EXPECT_TRUE(data().empty());
    EXPECT_TRUE(install(right, false, {}, known));
    EXPECT_EQ(get(art / "a.bc7"), "picture");
    EXPECT_TRUE(install(pack(8, {{"a.bc7", "another pack"}}), false, {}, known)); // which this program does not know
}
TEST_F(Art, ReplacesAnOlderPackAsAWhole) {
    ASSERT_TRUE(install(pack(6, {{"images/a.bc7", "old"}, {"images/gone.bc7", "old"}})));
    ASSERT_TRUE(install(pack(7, {{"images/a.bc7", "new"}, {"wide/b.bc7", "new"}})));
    EXPECT_EQ(data(), (std::map<std::string, std::string>{{"art/images/a.bc7", "new"}, {"art/wide/b.bc7", "new"}, {"art/index.json", index_of(7)}}));
    EXPECT_EQ(folders(), 1u);
}
TEST_F(Art, ARunningGameKeepsItsPictures) {
    ASSERT_TRUE(install(pack(6, {{"a.bc7", "old"}})));
    const auto before = data();
    const std::string archive = pack(7, {{"a.bc7", "new"}});
    pid_t game = start_game();
    EXPECT_TRUE(art_in_use(paths));
    EXPECT_EQ(install(archive).error, Error::GameRunning);
    EXPECT_EQ(remove_art(ArtWork(paths), paths).error, Error::GameRunning);
    EXPECT_EQ(data(), before);

    // The launcher unpacks meanwhile. The result waits, also when the launcher ends and another one starts.
    ASSERT_TRUE(unpack_art(ArtWork(paths), paths, file, false, {}, cancel));
    EXPECT_EQ(place_art(ArtWork(paths), paths, false).error, Error::GameRunning);
    remove_stale_staging(paths);
    EXPECT_TRUE(art_waits(paths));
    EXPECT_EQ(get(art / "a.bc7"), "old");
    end(game);                                      // the lock goes with the process
    EXPECT_FALSE(art_in_use(paths));
    ASSERT_TRUE(place_art(ArtWork(paths), paths, false));
    EXPECT_FALSE(art_waits(paths));
    EXPECT_EQ(get(art / "a.bc7"), "new");
    EXPECT_EQ(folders(), 1u);

    game = start_game();
    EXPECT_EQ(remove_art(ArtWork(paths), paths).error, Error::GameRunning);
    end(game);
}
TEST_F(Art, AGameThatStartsWhileUnpackingKeepsItsPictures) {
    ASSERT_TRUE(install(pack(6, {{"a.bc7", "old"}})));
    const auto before = data();
    pid_t game = 0;
    EXPECT_EQ(install(pack(7, {{"a.bc7", "new"}}), false, [&](const Progress& p) { if (p.stage == Stage::Extract && !game) game = start_game(); }).error, Error::GameRunning);
    end(game);
    EXPECT_EQ(data(), before);
}
TEST_F(Art, OnlyOneProgramWorksAtATime) {
    ASSERT_TRUE(install(pack(6, {{"a.bc7", "old"}})));
    const auto before = data();
    {
        const ArtWork other(paths);
        ASSERT_TRUE(other);
        EXPECT_EQ(install(pack(7, {{"a.bc7", "new"}})).error, Error::Busy);
        EXPECT_EQ(remove_art(ArtWork(paths), paths).error, Error::Busy);
        EXPECT_EQ(place_art(ArtWork(paths), paths, false).error, Error::Busy);
    }
    EXPECT_EQ(data(), before);
    EXPECT_TRUE(install(pack(7, {{"a.bc7", "new"}})));
}
TEST_F(Art, RemovesAPackButNotWhatThePlayerMade) {
    ASSERT_TRUE(install(pack(7, {{"images/a.bc7", "new"}})));
    EXPECT_TRUE(remove_art(ArtWork(paths), paths));
    EXPECT_EQ(folders(), 0u);
    EXPECT_FALSE(use_art(paths));
    put(art / "index.json", R"({"schema": 1})");
    EXPECT_EQ(remove_art(ArtWork(paths), paths).error, Error::NotFound);
    EXPECT_TRUE(fs::exists(art / "index.json"));
}
TEST_F(Art, AsksBeforeItReplacesWhatThePlayerMade) {
    const std::string archive = pack(7, {{"a.bc7", "new"}});
    EXPECT_FALSE(has_own_art(paths));
    fs::create_directories(art);
    EXPECT_FALSE(has_own_art(paths));               // nothing to lose
    put(art / "mine.png", "painted");
    EXPECT_TRUE(has_own_art(paths));                // not even an index yet
    put(art / "index.json", R"({"schema": 1, "images": {}})");
    EXPECT_TRUE(has_own_art(paths));
    const auto before = data();
    EXPECT_EQ(install(archive).error, Error::AlreadyImported);
    EXPECT_EQ(data(), before);
    ASSERT_TRUE(install(archive, true));
    EXPECT_EQ(data(), (std::map<std::string, std::string>{{"art/a.bc7", "new"}, {"art/index.json", index_of(7)}}));
}
TEST_F(Art, LeavesTheTargetOfALinkAlone) {
    const fs::path mine = dir / "my pack";
    put(mine / "index.json", index_of(7));
    put(mine / "mine.png", "painted");
    fs::create_directories(paths.data);
    fs::create_directory_symlink(mine, art);
    const std::string archive = pack(7, {{"a.bc7", "new"}});
    EXPECT_EQ(install(archive).error, Error::AlreadyImported);
    ASSERT_TRUE(install(archive, true));
    EXPECT_FALSE(fs::is_symlink(art));
    EXPECT_EQ(get(art / "a.bc7"), "new");
    EXPECT_EQ(get(mine / "mine.png"), "painted");
}
TEST_F(Art, NoSpaceWritesNothing) {
    ASSERT_TRUE(install(pack(6, {{"a.bc7", "old"}})));
    const auto before = data();
    // The old pack stays until the new one is complete, so its space does not count.
    detail::free_bytes_override = [](const fs::path&) { return detail::kHeadroom + 1'000'000; };
    const std::string archive = pack(7, {{"a.bc7", std::string(1'100'000, 'n')}});
    const auto r = install(archive);
    EXPECT_EQ(r.error, Error::NoSpace) << r.message;
    EXPECT_EQ(data(), before);
    detail::free_bytes_override = [](const fs::path&) { return detail::kHeadroom + 1'200'000; };
    EXPECT_TRUE(install(archive));
}
TEST_F(Art, CancelKeepsTheOldPack) {
    ASSERT_TRUE(install(pack(6, {{"a.bc7", "old"}})));
    const auto before = data();
    for (const Stage at : {Stage::Inspect, Stage::Extract, Stage::Commit}) {
        cancel = false;
        EXPECT_EQ(install(pack(7, {{"a.bc7", "new"}, {"b.bc7", "new"}}), false, [&](const Progress& p) { if (p.stage == at) cancel = true; }).error, Error::Cancelled) << int(at);
        EXPECT_EQ(data(), before) << int(at);
    }
}
TEST_F(Art, KilledWhileUnpackingKeepsTheOldPack) {
    ASSERT_TRUE(install(pack(6, {{"a.bc7", "old"}})));
    const auto before = data();
    const pid_t pid = ::fork();
    if (pid == 0) {
        install(pack(7, {{"a.bc7", "new"}, {"b.bc7", "new"}}), false, [](const Progress& p) { if (p.stage == Stage::Extract) ::raise(SIGKILL); });
        ::_exit(0);
    }
    int status = 0;
    ::waitpid(pid, &status, 0);
    ASSERT_TRUE(WIFSIGNALED(status));
    EXPECT_GT(data().size(), before.size());        // half of the new pack, beside the old one
    EXPECT_EQ(get(art / "a.bc7"), "old");
    EXPECT_TRUE(remove_stale_staging(paths));
    EXPECT_EQ(data(), before);
}
TEST_F(Art, KilledBetweenTheTwoRenamesBringsTheOldPackBack) {
    const fs::path staging = paths.data / "pizza2.staging-0123456789abcdef";
    const auto interrupted = [&] {
        put(staging / ".pizza2-native-staging", "");
        put(staging / "previous/art/index.json", index_of(6));
    };
    interrupted();
    put(staging / "content/index.json", index_of(7));
    EXPECT_TRUE(remove_stale_staging(paths));
    EXPECT_EQ(data(), (std::map<std::string, std::string>{{"art/index.json", index_of(6)}}));
    // Killed after both: the new one is there, the old one is no longer needed.
    put(art / "index.json", index_of(7));
    interrupted();
    EXPECT_TRUE(remove_stale_staging(paths));
    EXPECT_EQ(data(), (std::map<std::string, std::string>{{"art/index.json", index_of(7)}}));
}
TEST_F(Art, CommandLine) {
    ASSERT_NE(std::freopen("/dev/null", "r", stdin), nullptr); // nobody answers questions
    const auto run = [&](std::vector<std::string> args) { return run_cli(args, paths); };
    EXPECT_EQ(run({"--install-art"}), 2);
    EXPECT_EQ(run({"--install-art", file.string(), "--list-installations"}), 2);
    EXPECT_EQ(run({"--install-art", file.string()}), 3);
    put(file, "text");
    EXPECT_EQ(run({"--install-art", file.string()}), 4);
    put(file, pack(7, {{"a.bc7", "new"}}));
    detail::free_bytes_override = [](const fs::path&) { return uint64_t(1000); };
    EXPECT_EQ(run({"--install-art", file.string()}), 5);
    detail::free_bytes_override = {};
    put(art / "mine.png", "painted");
    EXPECT_EQ(run({"--install-art", file.string()}), 6);
    EXPECT_EQ(get(art / "mine.png"), "painted");
    EXPECT_EQ(run({"--install-art=" + file.string(), "--data-dir", (dir / "other").string()}), 0);
    EXPECT_EQ(get(dir / "other/art/a.bc7"), "new");
}
