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

// Whether <data>/art holds something that did not come from a numbered pack, so the player made it.
bool has_own_art(const Paths&);
// Checks the archive and unpacks it beside <data>/art, then puts it there, also in the place of an older pack. The old one stays until that has worked.
// What the player made is only replaced with replace_own; without it the answer is AlreadyImported, before anything is written. The known pack must
// have its size and SHA-256; of any other the structure is checked. Blocking, and `cancel` is honoured like in import_gog().
Result install_art(const Paths&, const std::filesystem::path& archive, bool replace_own, const ProgressFn&, const std::atomic<bool>& cancel, const ArtPack& known = kArtPack);
} // namespace pc2::installer
