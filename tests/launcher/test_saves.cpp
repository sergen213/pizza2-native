#include <map>
#include <algorithm>
#include <gtest/gtest.h>
#include "fixture.h"
#include "launcher/saves.h"

using namespace pc2::launcher;
using namespace pc2::launcher::test;

namespace {
std::map<fs::path, std::string> snapshot(const fs::path& root) {
    std::map<fs::path, std::string> out;
    for (const auto& e : fs::recursive_directory_iterator(root)) if (e.is_regular_file()) out[e.path().lexically_relative(root)] = slurp(e.path());
    return out;
}
struct Saves : testing::Test {
    TempDir temp;
    fs::path saves = temp.path / "saves", backups = temp.path / "backups", original = temp.path / "original";
};
} // namespace

TEST_F(Saves, HeaderIsReadAndConvertedFromWindows1252) {
    put(saves / "games/save_000.piz", save_bytes("K\xF6ln \x80 1", "J\xFCrgen", 23));
    const auto h = read_save_header(saves / "games/save_000.piz");
    ASSERT_TRUE(h);
    EXPECT_EQ(h->title, "Köln € 1");
    EXPECT_EQ(h->player, "Jürgen");
    EXPECT_EQ(h->saved, (std::array{2026, 12, 23, 18, 30, 5}));
    EXPECT_TRUE(h->loadable);
}

TEST_F(Saves, FilesTheGameRefusesAreNotLoadable) {
    put(saves / "old.piz", save_bytes("old", "p", 1, 0x28)); // the loader wants more than 0x28
    put(saves / "short.piz", save_bytes("short", "p", 1).substr(0, 0xF4));
    put(saves / "zero.piz", std::string(0x200, '\0'));
    ASSERT_TRUE(read_save_header(saves / "old.piz"));
    EXPECT_FALSE(read_save_header(saves / "old.piz")->loadable);
    EXPECT_FALSE(read_save_header(saves / "short.piz")->loadable);
    EXPECT_FALSE(read_save_header(saves / "zero.piz"));
    EXPECT_FALSE(read_save_header(saves / "missing.piz"));
}

TEST_F(Saves, ImportNeverOverwritesAndLeavesTheSourceAlone) {
    put(saves / "games/save_000.piz", save_bytes("mine", "me", 1));
    put(original / "SAVE/Games/SAVE_000.PIZ", save_bytes("theirs", "you", 2));
    put(original / "SAVE/Games/auto_001.piz", save_bytes("auto", "you", 3));
    put(original / "SAVE/Games/save_001.piz", "damaged");
    put(original / "SAVE/Piz/Hawaii.piz", "recipe");
    put(original / "SAVE/Menu/lunch.men", "menu");
    put(original / "Resources/main.pak", "not a save");
    const auto before = snapshot(original);
    fs::permissions(original / "SAVE/Games", fs::perms::owner_read | fs::perms::owner_exec);
    const auto r = import_saves(original, saves);
    fs::permissions(original / "SAVE/Games", fs::perms::owner_all);
    ASSERT_TRUE(r) << r.detail;
    EXPECT_EQ(snapshot(original), before);
    EXPECT_EQ(r.imported.size(), 4u);
    ASSERT_EQ(r.rejected.size(), 1u);
    EXPECT_EQ(r.rejected[0].filename(), "save_001.piz");
    EXPECT_EQ(read_save_header(saves / "games/save_000.piz")->title, "mine");
    EXPECT_EQ(read_save_header(saves / "games/save_001.piz")->title, "theirs"); // moved to the next free slot
    EXPECT_EQ(slurp(saves / "piz/Hawaii.piz"), "recipe");
    EXPECT_EQ(slurp(saves / "menu/lunch.men"), "menu");

    const auto again = import_saves(original, saves);
    EXPECT_TRUE(again.imported.empty());
    EXPECT_EQ(again.duplicates, 4);
}

TEST_F(Saves, RenamedGamesGetFreeSlotsWithoutHidingAnyOtherSave) {
    const fs::path in_game = temp.path / "game/save";
    put(saves / "games/SAVE_000.PIZ", save_bytes("mine", "p", 1));
    put(in_game / "games/save_001.piz", save_bytes("in game", "p", 2));
    put(original / "save_backup.piz", save_bytes("renamed", "p", 3));
    put(original / "SAVE_1000.PIZ", save_bytes("large slot", "p", 4));
    put(original / "Auto_003.Piz", save_bytes("automatic", "p", 5));
    const auto r = import_saves(original, saves, in_game);
    ASSERT_TRUE(r) << r.detail;
    EXPECT_EQ(slurp(saves / "games/save_002.piz"), save_bytes("renamed", "p", 3));
    EXPECT_EQ(slurp(saves / "games/SAVE_1000.PIZ"), save_bytes("large slot", "p", 4));
    EXPECT_EQ(slurp(saves / "games/Auto_003.Piz"), save_bytes("automatic", "p", 5));
    EXPECT_FALSE(fs::exists(saves / "games/save_backup.piz"));
    EXPECT_EQ(import_saves(original, saves, in_game).duplicates, 3);
}

TEST_F(Saves, OnlyNamesTheGameCanWriteIdentifyASlot) {
    int n = 0;
    for (const char* name : {"Berlin.piz", "auto_old.PIZ", "save_1.piz", "save_0001.piz", "save_001-copy.piz", "save_-00.piz", "save_2147483648.piz"}) {
        SCOPED_TRACE(name);
        const auto bytes = save_bytes(name, "p", ++n);
        put(original / name, bytes);
        const auto r = import_saves(original, saves);
        ASSERT_TRUE(r) << r.detail;
        ASSERT_EQ(r.imported.size(), 1u);
        EXPECT_EQ(r.imported.front(), saves / ("games/save_00" + std::to_string(n - 1) + ".piz"));
        EXPECT_EQ(slurp(r.imported.front()), bytes);
    }
}

TEST_F(Saves, ImportAcceptsTheGamesFolderItselfAndRefusesItsOwn) {
    put(original / "save_004.piz", save_bytes("four", "p", 4));
    EXPECT_EQ(import_saves(original, saves).imported.size(), 1u);
    EXPECT_EQ(import_saves(saves, saves).error, SaveError::SameFolder);
    EXPECT_EQ(import_saves(saves / "games", saves).error, SaveError::SameFolder);
    fs::create_directories(saves.parent_path() / "saves/save");
    EXPECT_EQ(import_saves(saves, saves / "save").error, SaveError::SameFolder); // the folder around it
    fs::create_directories(temp.path / "nothing");
    EXPECT_EQ(import_saves(temp.path / "nothing", saves).error, SaveError::NothingFound);
}

TEST_F(Saves, SavesInTheGameFolderAreListedAndNeverHidden) {
    const fs::path in_game = temp.path / "game/save";
    put(in_game / "games/save_000.piz", save_bytes("in game", "p", 1));
    put(in_game / "games/save_001.piz", save_bytes("shadowed", "p", 2));
    put(saves / "games/SAVE_001.piz", save_bytes("own", "p", 3));
    put(original / "save_000.piz", save_bytes("imported", "p", 4));
    ASSERT_TRUE(import_saves(original, saves, in_game));
    std::vector<std::pair<std::string, bool>> seen;
    for (const auto& s : list_saves(saves, in_game)) seen.emplace_back(s.header->title, s.in_game_folder);
    EXPECT_EQ(seen, (std::vector<std::pair<std::string, bool>>{{"imported", false}, {"own", false}, {"in game", true}}));
    EXPECT_TRUE(fs::exists(saves / "games/save_002.piz"));
}

TEST_F(Saves, ListPutsTheNewestGameFirst) {
    put(saves / "games/save_000.piz", save_bytes("older", "p", 3));
    put(saves / "games/save_001.piz", save_bytes("newer", "p", 9));
    put(saves / "games/auto_001.piz", save_bytes("auto", "p", 5));
    put(saves / "piz/Hawaii.piz", "recipe");
    const auto list = list_saves(saves);
    ASSERT_EQ(list.size(), 4u);
    EXPECT_EQ(list[0].header->title, "newer");
    EXPECT_EQ(list[1].kind, SaveKind::Autosave);
    EXPECT_EQ(list[2].header->title, "older");
    EXPECT_EQ(list[3].kind, SaveKind::Recipe);
    EXPECT_TRUE(list[3].usable());
}

TEST_F(Saves, RestoreBringsBackTheBackupAndKeepsWhatWasThere) {
    EXPECT_EQ(backup_saves(saves, backups).error, SaveError::Empty);
    EXPECT_TRUE(list_backups(backups).empty());
    put(saves / "games/save_000.piz", "one");
    put(saves / "notes.txt", "unrelated"); // the save directory may be a folder the user also uses for other things
    const auto backup = backup_saves(saves, backups);
    ASSERT_TRUE(backup) << backup.detail;
    EXPECT_FALSE(fs::exists(backup.path / "notes.txt"));
    put(saves / "games/save_000.piz", "changed");
    put(saves / "games/save_001.piz", "two");

    const auto restored = restore_saves(backup.path, saves, backups);
    ASSERT_TRUE(restored) << restored.detail;
    EXPECT_EQ(snapshot(saves), (std::map<fs::path, std::string>{{"games/save_000.piz", "one"}, {"notes.txt", "unrelated"}}));
    EXPECT_EQ(snapshot(restored.path), (std::map<fs::path, std::string>{{"games/save_000.piz", "changed"}, {"games/save_001.piz", "two"}}));
    EXPECT_EQ(list_backups(backups).size(), 2u);
    EXPECT_EQ(restore_saves(temp.path / "nope", saves, backups).error, SaveError::NotABackup);
}

TEST_F(Saves, FailedRestoreLeavesTheSavesInPlace) {
    if (geteuid() == 0) GTEST_SKIP() << "root ignores permissions";
    put(saves / "games/save_000.piz", "one");
    const auto backup = backup_saves(saves, backups);
    put(saves / "games/save_000.piz", "changed");
    fs::permissions(saves, fs::perms::owner_read | fs::perms::owner_exec);
    const auto r = restore_saves(backup.path, saves, backups);
    fs::permissions(saves, fs::perms::owner_all);
    EXPECT_EQ(r.error, SaveError::Io);
    EXPECT_EQ(snapshot(saves), (std::map<fs::path, std::string>{{"games/save_000.piz", "changed"}}));
}
