#pragma once
// GOG import and installation management. No UI and no Qt: the launcher and the command line both use this.
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>
#include "core/paths.h"

namespace pc2::installer {
struct GameVersion {
    std::string id;          // stable id, e.g. "gog-1.004-en-20623"; "unknown" when the executable is not recognised
    std::string label;       // for people
    std::string source;      // "gog", "steam", "directory"
    std::string exe_sha256;
    bool supported = false;  // the game knows the data of this release
};

enum class Error { None, NotFound, NotInno, NotPizza2, MissingBin, NoSpace, ExtractFailed, Cancelled, InvalidData, AlreadyImported, GameRunning, Busy, Io };

struct InstallerInfo {
    std::filesystem::path path;
    std::string sha256;               // empty until hashed
    uint64_t file_size = 0;
    bool is_inno = false, is_pizza2 = false;
    std::string title;                // from the Inno header
    std::string setup_version;        // product version GOG gave the installer, e.g. "1.004 (1.006 DE) Hotfix"
    std::string build_id;             // GOG build number, e.g. "51199057373375775"
    std::string inno_version;         // Inno Setup data version, e.g. "5.5.7 (unicode)"
    std::vector<std::string> languages;
    std::vector<std::filesystem::path> bin_files, missing_bin_files;
    uint64_t required_bytes = 0;      // free space an import needs: the kept files plus headroom
    std::string error;                // user-readable; empty when usable
    Error code = Error::None;         // category of `error`
};

struct ValidationIssue { std::string file; enum class Kind { Missing, WrongSize, Damaged, Unreadable } kind; std::string detail; bool required = true; /* the game cannot start without the file */ };
struct Validation { bool ok = false; GameVersion version; std::vector<ValidationIssue> issues; uint64_t checked_files = 0; };

struct Installation {
    std::string id;                    // directory name below Paths::installs(), or a hash of an external path
    std::filesystem::path game_dir;    // contains Resources/
    GameVersion version;
    bool managed = false;              // imported by us (has a manifest) rather than referenced in place
    std::string imported_at;           // ISO 8601
};

enum class Stage { Inspect, CheckSpace, Extract, Verify, Commit, Done };
struct Progress { Stage stage; double fraction = 0; std::string current_file; };
using ProgressFn = std::function<void(const Progress&)>;

struct Result { Error error = Error::None; std::string message; std::optional<Installation> installation; explicit operator bool() const { return error == Error::None; } };

// Reads headers only (tens of milliseconds); sha256 stays empty.
InstallerInfo inspect(const std::filesystem::path& setup_exe);
// Extract into <destination_root>/pizza2.staging-<random>, verify, write manifest.json, then rename into place as
// <destination_root>/<version id>. Blocking: callers run it on a worker thread; `cancel` is honoured within 0.1 s
// until the final rename. Never overwrites: an existing import returns AlreadyImported with `installation` set.
// An unrecognised game version is imported with version.supported == false.
Result import_gog(const Paths&, const std::filesystem::path& setup_exe, const std::filesystem::path& destination_root /* empty = Paths::installs() */, const ProgressFn&, const std::atomic<bool>& cancel);
// Re-extracts only what validation reports as bad. Leaves unknown files (saves, mods, configs) untouched.
// Refuses installations that are only referenced in place (managed == false): those are read-only to us.
Result repair(const Paths&, const Installation&, const std::filesystem::path& setup_exe, const ProgressFn&, const std::atomic<bool>& cancel);
// Never writes. full_hash == false checks presence, size and readability, and the content of the executable only. ok says the files are intact;
// whether they can be played is version.supported. A missing executable is no problem, and binkw32.dll is not looked at: the game needs neither.
Validation validate(const std::filesystem::path& game_dir, bool full_hash);
GameVersion identify(const std::filesystem::path& game_dir);
// Imported ones (default and custom destinations) and registered directories that are reachable right now.
std::vector<Installation> list_installations(const Paths&);
std::vector<Installation> detect_external();          // Steam libraries, GOG/Heroic/Lutris/Minigalaxy locations
// Remembers an existing installation in place, without writing to it. Registering twice is not an error.
Result register_directory(const Paths&, const std::filesystem::path& game_dir);
// Deletes what interrupted imports and art packs left behind; true if there was anything. Safe at every start: a staging
// directory in use by a running import is locked and skipped. An art pack that was to be replaced just then is put back.
bool remove_stale_staging(const Paths&);
// What the game has in its program and in no file. It belongs to the game, so it is read from the user's own copy and kept in Paths::program_content().
// Imports and registrations do that. From then on the program is not needed. When the kept file is missing or damaged, it is made again as long as
// the program is there.
struct ProgramContent {
    std::vector<std::string> texts;    // words that its authors left in the layouts of the windows, by sim::placeholder()
    std::string archive;               // a small archive like the .pak files, with pictures
    std::string furniture;             // the kinds of furniture: records of sim::FurnitureType
};
inline constexpr size_t kProgramTexts = 196, kProgramArchiveBytes = 20863, kProgramFurnitureBytes = 14788;
std::optional<ProgramContent> program_content(const Paths&, const std::filesystem::path& game_dir); // nullopt when there is neither
std::optional<std::filesystem::path> find_innoextract(); // bundled beside the binary first, then PATH
} // namespace pc2::installer
