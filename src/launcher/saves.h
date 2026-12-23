#pragma once
// Save files of the original game, handled as opaque files. No Qt here.
#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace pc2::launcher {
// The game keeps everything below "save": games\save_NNN.piz and auto_NNN.piz (written at 0x487520),
// piz\*.piz (recipes, 0x498930), menu\*.men (menus, 0x49b880). save_dir below is that
// "save" folder. Saves in the game folder stay visible to the game until the save directory has a file of the same
// name (src/win32/files.cpp), so both are listed and an import must not hide one behind another.
enum class SaveKind { Game, Autosave, Recipe, Menu };

struct SaveHeader {              // first 0xF0 bytes of a game, as written at 0x487520
    std::string title;           // UTF-8, converted from Windows-1252
    std::string player, second_name;
    int players = 0;
    int month = 0, year = 0, hour = 0, minute = 0; // game clock, in the order the game's own load list prints it
    std::array<int, 6> saved{};  // local time: year, month, day, hour, minute, second
    uint32_t data_version = 0;   // u32 at 0x110; the loader (0x488110) refuses 0x28 and older
    bool loadable = false;
};

struct SaveFile {
    std::filesystem::path path;
    SaveKind kind = SaveKind::Game;
    uint64_t size = 0;
    std::filesystem::file_time_type modified;
    bool in_game_folder = false;
    std::optional<SaveHeader> header; // games only; empty when the magic is missing
    bool usable() const { return kind == SaveKind::Recipe || kind == SaveKind::Menu ? size > 0 : header && header->loadable; }
};

enum class SaveError { None, NothingFound, SameFolder, Empty, NotABackup, Io };
struct SaveResult {
    SaveError error = SaveError::None;
    std::string detail;                              // system message or path
    std::filesystem::path path;                      // the backup that was made
    std::vector<std::filesystem::path> imported;     // new files in the save directory
    std::vector<std::filesystem::path> rejected;     // source files the game would refuse
    int duplicates = 0;                              // already present with identical content
    explicit operator bool() const { return error == SaveError::None; }
};

std::optional<SaveHeader> read_save_header(const std::filesystem::path&);
std::vector<SaveFile> list_saves(const std::filesystem::path& save_dir, const std::filesystem::path& game_save_dir = {}); // games newest first, then recipes, menus

// Copies from an installation, its "save" folder or one of the folders inside. The source is only read and
// nothing in save_dir is overwritten: a taken slot number moves the game to the next free slot.
SaveResult import_saves(const std::filesystem::path& source, const std::filesystem::path& save_dir, const std::filesystem::path& game_save_dir = {});

// Backups are plain directory copies named by time. Only games/, piz/ and menu/ are touched, because a user
// may point the save directory at a folder with other content.
SaveResult backup_saves(const std::filesystem::path& save_dir, const std::filesystem::path& backup_root, std::string_view suffix = {});
// Backs the current saves up first (suffix "-before-restore"), then swaps the folders in.
SaveResult restore_saves(const std::filesystem::path& backup, const std::filesystem::path& save_dir, const std::filesystem::path& backup_root);
std::vector<std::filesystem::path> list_backups(const std::filesystem::path& backup_root); // newest first
} // namespace pc2::launcher
