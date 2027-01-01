#pragma once
// Shared by the installer sources and its tests; not for other modules.
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "installer/installer.h"

namespace pc2::installer::detail {
namespace fs = std::filesystem;

inline constexpr std::string_view kExeName = "fastfood2.exe";
inline constexpr std::string_view kFilmLibrary = "binkw32.dll";     // films are played without it, so nothing reads it
inline constexpr std::string_view kMainArchive = "Resources/main.pak";
inline constexpr std::string_view kManifestName = "manifest.json";
inline constexpr std::string_view kStagingInfix = ".staging-";
inline constexpr std::string_view kGogGameId = "1175067557";
inline constexpr uint64_t kHeadroom = 32u << 20;

// ---- names -------------------------------------------------------------------------------------------------
std::string ascii_lower(std::string_view);
bool valid_utf8(std::string_view);
// True for absolute paths and any ".." component, with either slash.
bool has_traversal(std::string_view);
// A plain relative path with '/' separators that is safe to create below a directory of ours.
bool is_safe_relative(std::string_view);

// ---- hashing -----------------------------------------------------------------------------------------------
struct FileHash { std::string digest; uint64_t size = 0; };
using BytesFn = std::function<void(uint64_t)>;
std::string sha256_text(std::string_view);
// nullopt with errno set on I/O errors, with errno == ECANCELED when cancelled. sync also flushes the file to disk.
enum class Digest { Sha256, Md5 }; // MD5 only to compare with the checksums GOG publishes
std::optional<FileHash> hash_file(const fs::path&, const std::atomic<bool>* cancel = nullptr, const BytesFn& on_bytes = {}, bool sync = false, Digest = Digest::Sha256);

// ---- known releases ----------------------------------------------------------------------------------------
// digest: 64 hex digits are SHA-256; 32 are MD5, for files we only know from GOG's public build manifests.
struct FileEntry { std::string path; uint64_t size = 0; std::string digest; };
struct KnownFile { std::string_view path; uint64_t size; std::string_view digest; };
struct KnownRelease {
    std::string_view id, label;
    std::span<const KnownFile> replaced; // instead of the English files of the same name
};
// Every GOG build and language has this one executable; releases differ in data, told apart by language.ldf. The executable may be gone: it is
// needed only once, see ProgramContent.
extern const std::string_view kSupportedExe;
std::span<const KnownRelease> known_releases();
const KnownRelease* known_by_id(std::string_view id);
const KnownRelease* known_by_content(const fs::path& game_dir); // nullptr for unknown or modified data
std::vector<FileEntry> files_of(const KnownRelease&);

// ---- installer contents -----------------------------------------------------------------------------------

// Which of the listed files are the game. Installers differ in where they put it (at the top level beside tmp/
// and app/, or inside app/), so the root is wherever fastfood2.exe has Resources/main.pak next to it.
struct Layout {
    bool found = false;
    std::string root;              // "" or "app/"
    std::vector<FileEntry> kept;   // paths relative to root, sorted, no two equal ignoring case
    std::string error;             // unsafe name
};
Layout plan_layout(const std::vector<FileEntry>&);

struct Listing { InstallerInfo info; Layout layout; };
Listing read_installer(const fs::path& setup);

// Runs a program without a shell and reports its output split at '\n' and '\r'. Cancelling terminates its whole
// process group. inherit_fd (if any) stays open in the child as descriptor 3.
struct ChildResult { bool started = false, cancelled = false; int exit_code = -1; std::string error; };
using LineFn = std::function<void(std::string_view line, bool is_stderr)>;
ChildResult run_child(const fs::path& program, const std::vector<std::string>& args, const LineFn&, const std::atomic<bool>* cancel = nullptr, int inherit_fd = -1);

// innoextract's "[===>   ] 12.3%  170 MiB/s" and ' - "name" [lang]' lines.
struct ExtractLine { std::optional<double> fraction; std::string file; };
ExtractLine parse_extract_line(std::string_view);

// ---- manifest and registry --------------------------------------------------------------------------------
struct Manifest {
    std::string id, imported_at, tool_version;
    GameVersion version;
    std::string installer_name, installer_path, installer_sha256, setup_version, build_id, inno_version;
    uint64_t installer_size = 0;
    std::vector<std::string> languages;
    std::vector<FileEntry> files;
};
std::string to_json(const Manifest&);
std::optional<Manifest> load_manifest(const fs::path& game_dir);

struct Registry { std::vector<std::string> import_roots, directories; }; // absolute paths
Registry load_registry(const Paths&);
bool save_registry(const Paths&, const Registry&);

// ---- installations -----------------------------------------------------------------------------------------
Installation describe(const Paths&, const fs::path& game_dir);
struct Expected { enum class From { Manifest, KnownRelease, Structure } from = From::Structure; std::vector<FileEntry> files; };
Expected expected_files(const fs::path& game_dir);
std::optional<ProgramContent> cached_program_content(const Paths&);
Validation validate(const Paths&, const fs::path& game_dir, bool full_hash, const ProgressFn&, const std::atomic<bool>* cancel);
std::string iso_time();

// Free bytes for unprivileged users at path or its nearest existing parent.
uint64_t free_bytes(const fs::path&);
// Test seam for "disk full"; empty = statvfs.
extern std::function<uint64_t(const fs::path&)> free_bytes_override;
} // namespace pc2::installer::detail
