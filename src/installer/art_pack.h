#pragma once
// The redrawn pictures are a download of their own: a plain ustar archive that goes to <data>/art.
#include <string_view>
#include "installer/installer.h"

namespace pc2::installer {
struct ArtPack {
    uint64_t number;            // "pack" in its index.json
    std::string_view file, url;
    uint64_t bytes;
    std::string_view sha256;
};
// The pack of this version of the program. Its number is independent of the version: later releases use the same file.
inline constexpr ArtPack kArtPack{
    .number = 1,
    .file = "PizzaConnection2-Native-Art-1.tar",
    .url = "https://github.com/sergen213/pizza2-native/releases/download/v0.2.1/PizzaConnection2-Native-Art-1.tar",
    .bytes = 888'463'360,
    .sha256 = "aa44991c1c332915c9c7fad49da5419c0fde17bd0c148b7ec9269c6176db33af",
};

// The number of the pack in <data>/art.
std::optional<uint64_t> installed_pack(const Paths&);
// Whether <data>/art holds something that did not come from a numbered pack, so the player made it.
bool has_own_art(const Paths&);
// What the files in <data>/art need. Looks at all of them.
uint64_t art_bytes(const Paths&);

// Two file locks beside the folder; the system frees them when a process ends, however that happens.
// For the game: whether <data>/art has pictures. If so, nobody replaces or removes them until this process ends.
bool use_art(const Paths&);
// Whether a game uses them now.
bool art_in_use(const Paths&);
// Whoever fetches, installs or removes pictures holds this. False when another process does: then everything below answers Busy.
class ArtWork {
public:
    explicit ArtWork(const Paths&);
    ~ArtWork();
    ArtWork(const ArtWork&) = delete;
    explicit operator bool() const { return mine_; }
private:
    int fd_;
    bool mine_;
};

// Checks the archive and unpacks it into <data>/art.new, which is always complete. What the player made is only replaced with replace_own; without it
// the answer is AlreadyImported, before anything is written. The known pack must have its size and SHA-256; of any other the structure is checked.
// Blocking, and `cancel` is honoured like in import_gog().
Result unpack_art(const ArtWork&, const Paths&, const std::filesystem::path& archive, bool replace_own, const ProgressFn&, const std::atomic<bool>& cancel, const ArtPack& known = kArtPack);
// Whether an unpacked pack waits for its place.
bool art_waits(const Paths&);
// Puts it into its place. GameRunning while a game uses the pictures there: it goes on waiting, also over the end of the launcher.
Result place_art(const ArtWork&, const Paths&, bool replace_own);
// Both. GameRunning, and nothing changed, while a game uses the pictures there.
Result install_art(const ArtWork&, const Paths&, const std::filesystem::path& archive, bool replace_own, const ProgressFn&, const std::atomic<bool>& cancel, const ArtPack& known = kArtPack);
// Deletes the pack in <data>/art, but never what the player made.
Result remove_art(const ArtWork&, const Paths&);
} // namespace pc2::installer
