#include <filesystem>
#include <fstream>
#include "builder.h"
#include "formats/archive.h"

namespace pc2::formats {
namespace {
std::vector<uint8_t> bytes_of(std::string_view s) { return {s.begin(), s.end()}; }
std::string text_of(Bytes b) { return {b.begin(), b.end()}; }

// Smallest PE32 with one section holding the resource tree type/name/language -> data.
std::vector<uint8_t> make_executable(const std::vector<uint8_t>& archive) {
    constexpr uint32_t rva = 0x1000, raw = 0x400;
    Builder rsrc;
    const auto level = [&](bool named, uint32_t id, uint32_t target) { rsrc.zeros(12).u16(named).u16(!named).u32(id).u32(target); };
    const uint32_t type_name = 0x70, resource_name = 0x90;
    level(true, 0x80000000 | type_name, 0x80000000 | 0x18);
    level(true, 0x80000000 | resource_name, 0x80000000 | 0x30);
    level(false, 1033, 0x48);
    rsrc.u32(rva + 0x100).u32(uint32_t(archive.size())).zeros(type_name - rsrc.bytes.size());
    const auto unicode = [&](std::string_view s) { rsrc.u16(int(s.size())); for (char c : s) rsrc.u16(c); };
    unicode("RESOURCEFILES");
    rsrc.zeros(resource_name - rsrc.bytes.size());
    unicode("SPRITERESOURCE");
    rsrc.zeros(0x100 - rsrc.bytes.size()).raw(archive);

    Builder pe;
    pe.text("MZ", 0x3c).u32(0x80).zeros(0x40).u32(0x4550).u16(0x14c).u16(1).zeros(12).u16(224).u16(0).zeros(96 + 16).u32(rva).u32(uint32_t(rsrc.bytes.size())).zeros(224 - 96 - 24);
    pe.text(".rsrc", 8).u32(uint32_t(rsrc.bytes.size())).u32(rva).u32(uint32_t(rsrc.bytes.size())).u32(raw).zeros(raw - pe.bytes.size() - 24);
    return pe.zeros(raw - pe.bytes.size()).raw(rsrc.bytes).bytes;
}

TEST(Archive, FindsEntriesByCanonicalName) {
    std::string error;
    const auto a = Archive::from_bytes(make_archive({{"sprites\\B.SPR", bytes_of("second")}, {"daten\\a.ini", bytes_of("first")}, {"sprites\\empty.spr", {}}}), error);
    ASSERT_TRUE(a) << error;
    ASSERT_EQ(a->entries().size(), 3u);
    ASSERT_TRUE(a->find("sprites\\b.spr"));
    EXPECT_EQ(text_of(a->data(*a->find("sprites\\b.spr"))), "second");
    EXPECT_EQ(text_of(a->data(*a->find("daten\\a.ini"))), "first");
    EXPECT_EQ(a->data(*a->find("sprites\\empty.spr")).size(), 0u);
    EXPECT_FALSE(a->find("sprites\\c.spr"));
    EXPECT_EQ(a->created(), "today");
}

TEST(Archive, RejectsDamage) {
    const std::vector<PackedFile> files = {{"sprites\\a.spr", bytes_of("0123456789")}, {"sprites\\b.spr", bytes_of("abc")}};
    expect_robust(make_archive(files), [](Bytes b) {
        std::string error;
        const auto a = Archive::from_bytes({b.begin(), b.end()}, error);
        EXPECT_NE(a.has_value(), !error.empty());
        size_t sum = 0;
        if (a) for (const Entry& e : a->entries()) for (const uint8_t c : a->data(e)) sum += c;
        return a.has_value() && sum < SIZE_MAX;
    });
    auto rejected = [&](std::function<void(std::vector<uint8_t>&)> edit, uint32_t version = 100, uint32_t scrambled = 1) {
        std::string error;
        return !Archive::from_bytes(make_archive(files, edit, version, scrambled), error) && !error.empty();
    };
    const auto set = [](size_t at, uint32_t value) { return [=](std::vector<uint8_t>& d) { std::memcpy(&d[at], &value, 4); }; };
    EXPECT_TRUE(rejected(set(0, 0xffffffff)));      // entry count
    EXPECT_TRUE(rejected(set(4 + 8, 0x7fffffff)));  // size
    EXPECT_TRUE(rejected(set(4 + 12, 0xfffffff0))); // offset that would wrap in 32 bits
    EXPECT_TRUE(rejected(set(4 + 16, 0xfffffff0))); // name
    EXPECT_TRUE(rejected([](std::vector<uint8_t>& d) { d.back() = 'x'; })); // unterminated last name
    EXPECT_TRUE(rejected({}, 101));
    EXPECT_TRUE(rejected({}, 100, 0));
}

TEST(Archive, NamesFollowTheGameRules) {
    EXPECT_EQ(canonical_name(Container::Main, "UHR.spr"), "sprites\\uhr.spr");
    EXPECT_EQ(canonical_name(Container::Main, "Moebel/Stuhl.SPR"), "sprites\\moebel\\stuhl.spr");
    EXPECT_EQ(canonical_name(Container::Iso, "Ampel.spr"), "isodaten\\sprites\\ampel.spr");
    EXPECT_EQ(canonical_name(Container::Main, "help\\info.txt"), "update\\help\\info.txt");
    EXPECT_EQ(canonical_name(Container::Main, "language.ldf"), "language.ldf");
    EXPECT_EQ(canonical_name(Container::Main, "C:\\x.spr"), "c:\\x.spr");
    EXPECT_EQ(canonical_name(Container::Sound, "Sfx\\Beep.wav"), "sound\\sfx\\beep.wav");
}

TEST(Archive, MountOrderDecidesDuplicates) {
    const auto root = std::filesystem::path(testing::TempDir()) / "pc2_formats_mount";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root / "RESOURCES"); // different case than the game spells it
    auto write = [&](const std::filesystem::path& p, const std::vector<uint8_t>& d) { std::ofstream(root / p, std::ios::binary).write(reinterpret_cast<const char*>(d.data()), std::streamsize(d.size())); };
    write("RESOURCES/Update.pak", make_archive({{"sprites\\a.spr", bytes_of("update")}}));
    write("RESOURCES/main.pak", make_archive({{"sprites\\a.spr", bytes_of("main")}, {"sprites\\b.spr", bytes_of("main")}}));
    write("RESOURCES/movie.pak", make_archive({{"sprites\\b.spr", bytes_of("movie")}}));
    write("RESOURCES/iso.pak", make_archive({{"isodaten\\sprites\\a.spr", bytes_of("iso")}}));
    write("RESOURCES/sound.pak", make_archive({{"sound\\a.wav", bytes_of("sound")}}));
    std::string error;
    EXPECT_FALSE(GameArchives::open(root, error));
    EXPECT_NE(error.find("fastfood2.exe"), std::string::npos);
    write("FastFood2.exe", make_executable(make_archive({{"sprites\\b.spr", bytes_of("embedded")}, {"sprites\\c.spr", bytes_of("embedded")}})));
    const auto game = GameArchives::open(root, error);
    ASSERT_TRUE(game) << error;
    auto get = [&](Container c, std::string_view name) { const auto f = game->find(c, name); return f ? text_of(f->data) : "missing"; };
    EXPECT_EQ(get(Container::Main, "A.spr"), "update");
    EXPECT_EQ(get(Container::Main, "b.spr"), "main");
    EXPECT_EQ(get(Container::Main, "c.spr"), "embedded");
    EXPECT_EQ(get(Container::Iso, "a.spr"), "iso");
    EXPECT_EQ(get(Container::Sound, "a.wav"), "sound");
    EXPECT_EQ(get(Container::Iso, "b.spr"), "missing");
    std::filesystem::remove_all(root);
}
} // namespace
} // namespace pc2::formats
