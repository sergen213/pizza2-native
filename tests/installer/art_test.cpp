#include <csignal>
#include <cstdlib>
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

namespace fs = std::filesystem;
using namespace pc2;
using namespace pc2::installer;

namespace {
void put(const fs::path& p, std::string_view s) { fs::create_directories(p.parent_path()); std::ofstream(p, std::ios::binary) << s; }
std::string get(const fs::path& p) { std::ifstream in(p, std::ios::binary); return {std::istreambuf_iterator<char>(in), {}}; }

void seal(std::string& archive, size_t header) {
    archive.replace(header + 148, 8, 8, ' ');
    unsigned sum = 0;
    for (size_t i = 0; i < 512; ++i) sum += uint8_t(archive[header + i]);
    archive.replace(header + 148, 8, std::format("{:06o}", sum) + std::string("\0 ", 2));
}
std::string member(const std::string& name, const std::string& content, char type = '0', const std::string& prefix = "") {
    std::string h(512, '\0');
    const auto set = [&](size_t at, const std::string& s) { h.replace(at, s.size(), s); };
    set(0, name);
    set(100, "0000644"); set(108, "0000000"); set(116, "0000000");
    set(124, std::format("{:011o}", content.size()));
    set(136, "00000000000");
    h[156] = type;
    if (type == '1' || type == '2') set(157, "/etc/passwd");
    set(257, std::string("ustar\0", 6) + "00");
    set(345, prefix);
    seal(h, 0);
    return h + content + std::string((512 - content.size() % 512) % 512, '\0');
}
const std::string kEnd(1024, '\0');
std::string index_of(int number) { return std::format(R"({{"schema": 1, "scale": 4, "pack": {}}})", number); }
std::string pack(int number, const std::map<std::string, std::string>& files) {
    std::string out;
    for (const auto& [name, content] : files) out += member(name, content);
    return out + member("index.json", index_of(number)) + kEnd;
}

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
        return install_art(paths, file, replace_own, progress, cancel, known);
    }
    // Everything below the data directory, with its content.
    std::map<std::string, std::string> data() const {
        std::map<std::string, std::string> out;
        std::error_code ec;
        for (fs::recursive_directory_iterator it(paths.data, ec), end; !ec && it != end; it.increment(ec))
            if (it->is_regular_file()) out[it->path().lexically_relative(paths.data).string()] = get(it->path());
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
    EXPECT_EQ(std::distance(fs::directory_iterator(paths.data), {}), 1);
    EXPECT_FALSE(has_own_art(paths));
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
    EXPECT_EQ(std::distance(fs::directory_iterator(paths.data), {}), 1);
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
