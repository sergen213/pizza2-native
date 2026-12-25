#include "installer/internal.h"
#include <algorithm>

namespace pc2::installer::detail {
namespace {
// Names, sizes and digests only. English, from setup_pizza_connection_2_1.004_(1.006_de)_hotfix_(20623).exe; GOG's
// manifests list the same 52 files for its two earlier builds.
constexpr KnownFile kEnglish[] = {
    {"FAST FOOD TYCOON II.VER", 13, "b4fecb585732ad231dd6c613b54ceaa0febaaf212326809df64137e06522b63d"},
    {"Isokarten/Ber.iso", 251732, "c68e8b95bf20c1f02eb7b68e8bda460703aeb857e0a6130050f21c569074a51c"},
    {"Isokarten/ISO_FILIALE_EDEL_GROSS.STY", 474, "a651c0ae9d41087172e4504bdfa881a816ef94a9fa45f9dba7fb14a766ea4408"},
    {"Isokarten/ISO_FILIALE_EDEL_KLEIN.STY", 346, "78dad1755c1246483002043acedddb4aa8b39ea3ede72ab9582607b966dcd31a"},
    {"Isokarten/ISO_FILIALE_EDEL_MITTEL.STY", 410, "0c4ffa8fdd51dd7135b53043d420e528a49b782463bf12558bb26915a64cf196"},
    {"Isokarten/ISO_FILIALE_EINF_GROSS.STY", 474, "a14fdc473fa57b0fba62ccd328ba04203edfa7ce886e654886b3958f37ff0e5a"},
    {"Isokarten/ISO_FILIALE_EINF_KLEIN.STY", 354, "1abc61e76c7d02a8ae5767b02fd7ce9a2a7ed18769aa6f0f4feb0f07390c9fe7"},
    {"Isokarten/ISO_FILIALE_EINF_MITTEL.STY", 402, "9ae5f68b04f56348ab30e300e3f39ad59f44da5baf906029183477dd5b6aca90"},
    {"Isokarten/ISO_FILIALE_MODE_GROSS.STY", 474, "293d0db349602846aee3e8efdd5e1deed330b4b701fa7f72f5441fb17efbf0f0"},
    {"Isokarten/ISO_FILIALE_MODE_KLEIN.STY", 354, "8e6c4e960774b32c17c0dda73621acde992ffd450e36ea7cc504b8ee884170f3"},
    {"Isokarten/ISO_FILIALE_MODE_MITTEL.STY", 402, "35074f4d6e38c9a22db6ce24093064c2002838c2e0a8ae1c26ef344838a1612e"},
    {"Isokarten/ISO_FILIALE_ROH_GROSS.STY", 474, "4fd0e54c6fcb6d8ec8d703f51b5a35ffee932255f83f024d95b3106591eb754d"},
    {"Isokarten/ISO_FILIALE_ROH_KLEIN.STY", 346, "98eba311ece67c44e22f32444fc71782a0079e553e4d9712e75ebbf89ea9a861"},
    {"Isokarten/ISO_FILIALE_ROH_MITTEL.STY", 402, "f1be753243a12017cae67824a2d5220d22152d693819c415c10aec0dfd0e4606"},
    {"Isokarten/ISO_FILIALE_RUST_GROSS.STY", 474, "502827adb0e3ff645c0a3f5a0b6d285cf469a97d00edaea87f434faedaa3e8f6"},
    {"Isokarten/ISO_FILIALE_RUST_KLEIN.STY", 346, "eeb0f7159b612144b267753e1d061882c8c2b9abf45acebf83573e9419b94ea0"},
    {"Isokarten/ISO_FILIALE_RUST_MITTEL.STY", 402, "36f4884f36eb1c09b80ee29cfb4de34782f842078d3723d0d6ab9c141ad83d1c"},
    {"Isokarten/Iso_Filiale_edel_gross.iso", 5636, "b2a59436460335f0a822037926e525fdc2c184c011e32e5bcadfae1cf43ddea1"},
    {"Isokarten/Iso_Filiale_edel_klein.iso", 4036, "38eadda4b704fac7f0915e89ec13e0ae75da8165d95bb61b81123d85e0c48df9"},
    {"Isokarten/Iso_Filiale_edel_mittel.iso", 4836, "5c8ac8f89ef9b99f447e34eb11097e18531a0b4a719a357fcf899ae70fb5b7ab"},
    {"Isokarten/Iso_Filiale_einf_gross.iso", 5636, "f2495ca630230b64a71ec8e03f1a4a6f458de12c4b737f1ecf2745187b3395cb"},
    {"Isokarten/Iso_Filiale_einf_klein.iso", 4136, "bd56ff0c8a96d35599150b09dbadb089e7eb977eef92af7b84adee9300bdacb7"},
    {"Isokarten/Iso_Filiale_einf_mittel.iso", 4736, "1617b6acf614aa0078f8716a3e3981deb9c223c9d65dd0b07d16e21d2eceea5f"},
    {"Isokarten/Iso_Filiale_mode_gross.iso", 5636, "0840962a39f9c4e322ff1385cd4a0880d2a359f24318148cf17085d1aa377ff4"},
    {"Isokarten/Iso_Filiale_mode_klein.iso", 4136, "804d0584d8ea3a6ae879259686b152c77d837061dac64135d537d42bfc5d0789"},
    {"Isokarten/Iso_Filiale_mode_mittel.iso", 4736, "f9b55b09f0fe9a13a24bd99cd0722973c802cb344ade304d8c8fef2d20596ab0"},
    {"Isokarten/Iso_Filiale_roh_gross.iso", 377304, "34dc9a1e537376ffc5008a723ce8febc0d205c26e58a9101e5141ad581f4e157"},
    {"Isokarten/Iso_Filiale_roh_klein.iso", 218318, "75fe9beca5bf90940f905eb3743222780264522a9498555a7db1c90f278964e7"},
    {"Isokarten/Iso_Filiale_roh_mittel.iso", 292470, "e2ccaab6a2794f1e64eac17a841654343080ada9b7d0a2332cc9a5879782811f"},
    {"Isokarten/Iso_Filiale_rust_gross.iso", 5636, "15654adff5d0f163669d8309508d1d6e74c9918368c685c7c65fbd3dcd43b621"},
    {"Isokarten/Iso_Filiale_rust_klein.iso", 4036, "5db5eb4a441a758a87627e037d00321bb79c3717e85af0daef9712830f53bee6"},
    {"Isokarten/Iso_Filiale_rust_mittel.iso", 4736, "97cb055464abe1941fb61f092ee59f068f6809b35796828d189affea9eaf07da"},
    {"Isokarten/Lon.iso", 203404, "78c9bf2642787496b8a4c084a0138dcba263039de08e9aae4967c5ace1d9b4f3"},
    {"Isokarten/Mad.iso", 210764, "5324f7cbb2ca560fca26a7aab283a8e8dbd07c9b851363b60eca394b20e29d74"},
    {"Isokarten/Mos.iso", 241716, "92f4258cd2002283853cdbfad0bfbcac3739563f739dcad1e27d3b964bfced04"},
    {"Isokarten/Par.iso", 251676, "f37acd768da3e0ee0c24464faba059d0ca6f9b347d3c4b38f6db322bac4bb030"},
    {"Isokarten/Rio.iso", 189958, "ef95281b2ec0457525735f591df75173c71e489e9bee7b05176300a96865255f"},
    {"Isokarten/Rom.iso", 240588, "23d1cbe38798547118317afba3c58c715cd3a191fd7400cdc287685f0696154d"},
    {"Isokarten/Syd.iso", 215182, "ce6ac3b6f304b716f6a1c42bc8358bbaffd8e7ee01da4b6a419848bc18870867"},
    {"Isokarten/Tok.iso", 204136, "073ec7bdf0738aa37244b052e7bb150c43d377b9faac4532e999b3bbfad7b1c3"},
    {"Isokarten/Yor.iso", 259414, "897c3b03a46e9570db75512f5bbeba390ba5c534591d121a61609875397b9506"},
    {"Isokarten/palette.db", 347908, "e3598bb16eea961e70d9b81a02d06441ac351c66c3f3a79a57476616c9d25fe9"},
    {"Resources/iso.pak", 153087393, "3d6e667a252f202ab276eab471907f3a65f4f5bc5e2c4a01cdd338a53d2ec240"},
    {"Resources/main.pak", 50439167, "05bb26eff01cf72fc328bbe5bf32ec83482a2a31d4587ef483c6c47c872834af"},
    {"Resources/movie.pak", 143582272, "92485c2ffd4aeab4570faa032be530b37840a2ac5b1537811c3ef62cec589464"},
    {"Resources/sound.pak", 101793940, "a7757138df1564e9a53c75d827d183cc84813136f099c1fe0ce619d8b7fef1a7"},
    {"Resources/update.pak", 245120, "2e81f373a128a10a15522a3dc0e1a986e5875feb59db3bc76276060c507ed0ff"},
    {"binkw32.dll", 291840, "9d84028986f1638a5f64f2f310fd6e9fce20eea05f3af362c27f0444e10248d2"},
    {"cs.txt", 2812, "ecb6ee603e675683c6d0acf791c44b23a71cd68d4cc0a9de05f65b6a7fc2e978"},
    {"fastfood2.exe", 1568768, "18cfd32e0ac5d6d98162ec016e058a2b51808d9ca49ebee933ce3166ff9922fd"},
    {"language.ldf", 123641, "b0d96b13b15b283b3beed2b52b9abfc0f857ff41dfc15e63e50d33f90acac2a6"},
    {"texture.dat", 40, "798656fe941b5c6adc5711ca601ebc3709e7362448583a30baf2f5d34de65829"},
};
// The other 47 German files are the English ones. From the manifests of builds 49857001519743320 and 51199057373375775.
constexpr KnownFile kGerman[] = {
    {"Resources/main.pak", 50429859, "66df7d79cfc970726e3807bed3cc0442"},
    {"Resources/movie.pak", 157178708, "9b093a70cbf19f3b86834d3a84535535"},
    {"Resources/sound.pak", 102889732, "4b837b6ca081c3d865ce82a7b6f1cda9"},
    {"Resources/update.pak", 235576, "604523d080a449817e19886011099fc5"},
    {"language.ldf", 132828, "ae584dd03425295524f0687b49716e50"},
};
constexpr KnownRelease kReleases[] = {
    {"gog-1.004-en-20623", "Pizza Connection 2 1.004, English (GOG)", {}},
    {"gog-1.004-de", "Pizza Connection 2 1.004 (1.006 DE), German (GOG)", kGerman},
};
constexpr std::string_view kLanguageFile = "language.ldf";
} // namespace

constinit const std::string_view kSupportedExe = std::ranges::find(kEnglish, kExeName, &KnownFile::path)->digest;

std::span<const KnownRelease> known_releases() { return kReleases; }
const KnownRelease* known_by_id(std::string_view id) {
    const auto it = std::ranges::find(kReleases, id, &KnownRelease::id);
    return it == std::end(kReleases) ? nullptr : it;
}
std::vector<FileEntry> files_of(const KnownRelease& r) {
    std::vector<FileEntry> out;
    for (const auto& f : kEnglish) {
        const auto it = std::ranges::find(r.replaced, f.path, &KnownFile::path);
        const KnownFile& use = it == r.replaced.end() ? f : *it;
        out.push_back({std::string(use.path), use.size, std::string(use.digest)});
    }
    return out;
}
const KnownRelease* known_by_content(const fs::path& game_dir) {
    const auto exe = resolve_nocase(game_dir, kExeName), language = resolve_nocase(game_dir, kLanguageFile);
    if (!language) return nullptr;
    if (exe) {
        const auto hash = hash_file(*exe);
        if (!hash || hash->digest != kSupportedExe) return nullptr;
    }
    for (const auto& r : kReleases) {
        const auto files = files_of(r);
        const auto& want = *std::ranges::find(files, kLanguageFile, &FileEntry::path);
        const auto have = hash_file(*language, nullptr, {}, false, want.digest.size() == 32 ? Digest::Md5 : Digest::Sha256);
        if (have && have->size == want.size && have->digest == want.digest) return &r;
    }
    return nullptr;
}
} // namespace pc2::installer::detail
