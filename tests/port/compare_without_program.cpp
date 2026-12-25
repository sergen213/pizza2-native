// What stands in for the original program when it is not loaded has to be the same as in the program.
#include "installed.h"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include "installer/installer.h"
#include "port/program_content.h"
#include "port/without_program.h"
#include "sim/building.h"
#include "sim/changed_area.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/mixing.h"
#include "sim/texts.h"

using namespace pc2;
using namespace pc2::live;
using guest::addr, guest::ptr, guest::ref, guest::to_guest;
namespace {
class WithoutProgram : public Compare {
protected:
    // The program as it is in its file. The first sections have the same distances there as in memory.
    static addr first(addr a) {
        static const std::string file = [] {
            const auto exe = resolve_nocase(std::getenv("PC2_GAME_DIR"), "fastfood2.exe");
            std::ifstream in(*exe, std::ios::binary);
            return std::string(std::istreambuf_iterator<char>(in), {});
        }();
        uint32_t v;
        std::memcpy(&v, &file.at(a - 0x400000), sizeof v);
        return v;
    }
};
} // namespace

TEST_F(WithoutProgram, ContentOfTheProgram) {
    Paths paths;
    paths.data = game->save_dir;
    const auto content = installer::program_content(paths, std::getenv("PC2_GAME_DIR"));
    ASSERT_TRUE(content);
    constexpr addr kArchive = 0x587940, kFurniture = 0x56d160;
    EXPECT_EQ(std::memcmp(content->archive.data(), ptr(kArchive), installer::kProgramArchiveBytes), 0);
    EXPECT_EQ(std::memcmp(ptr(port::archive_in_program()), ptr(kArchive), installer::kProgramArchiveBytes), 0);
    EXPECT_EQ(std::memcmp(port::furniture_records(), ptr(kFurniture), installer::kProgramFurnitureBytes), 0);
}
TEST_F(WithoutProgram, FirstValues) {
    for (const auto& v : port::start_values()) EXPECT_EQ(first(v.variable), v.value) << std::hex << v.variable;
    for (uint32_t i = 0; i < std::size(sim::kCompanyColours); ++i) EXPECT_EQ(first(0x563874 + i * 4), sim::kCompanyColours[i]);
    // The original takes the columns of the pattern backwards.
    for (uint32_t row = 0; row < 4; ++row) for (uint32_t i = 0; i < 4; ++i) EXPECT_EQ(ref<int8_t>(0x574798 + row * 4 + (-i & 3)), sim::kLightPattern[row][i]) << row << " " << i;
}
TEST_F(WithoutProgram, TablesOfClasses) {
    for (const auto& t : port::class_tables()) EXPECT_EQ(ref<addr>(t.table), t.deletes) << std::hex << t.table;
}
TEST_F(WithoutProgram, Imports) {
    // From the program's own list: descriptors of five words, each with names and the slots for their functions.
    constexpr addr kBase = 0x400000;
    const addr header = kBase + ref<uint32_t>(kBase + 0x3c);
    std::map<addr, std::string> names;
    for (const uint32_t* d = ptr<uint32_t>(kBase + ref<uint32_t>(header + 24 + 96 + 8)); d[3]; d += 5) {
        std::string library = ptr<char>(kBase + d[3]);
        std::ranges::transform(library, library.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        for (uint32_t i = 0; const uint32_t name = ref<uint32_t>(kBase + d[0] + i * 4); ++i)
            if (!(name >> 31)) names[kBase + d[4] + i * 4] = library + " " + ptr<char>(kBase + name + 2);
    }
    for (const auto& i : port::imports()) {
        EXPECT_EQ(names[i.slot], std::string(i.library) + ".dll " + i.name);
        EXPECT_NE(guest::find_export(i.library, i.name), 0u) << i.name;
    }
}
TEST_F(WithoutProgram, Phrases) {
    constexpr struct { addr pointer; int32_t number; } kUsed[] = {
        {0x580af8, 1207}, {0x580b40, 1203}, {0x580d60, 51}, {0x580dfc, 1200}, {0x580e1c, 102}, {0x580ee8, 1688}, {0x580f04, 133}, {0x580f4c, 110},
        {0x58102c, 166}, {0x581064, 1185}, {0x581128, 139}, {0x58112c, 1696}, {0x58114c, 103}, {0x5811a8, 1698}, {0x581218, 53}, {0x581280, 1690},
        {0x581678, 1649}, {0x5816b4, 135}, {0x581744, 1683}, {0x581788, 109}, {0x581798, 1702}, {0x5817bc, 1711}, {0x58190c, 138}, {0x5819e0, 62},
        {0x5819e8, 1692}, {0x581ab8, 137}, {0x581ad4, 94}, {0x581b14, 165}, {0x581c14, 153}, {0x581d3c, 134}, {0x581fcc, 141}, {0x581fd8, 143},
        {0x581fe8, 69}, {0x581ff0, 1689}, {0x58200c, 106}, {0x582024, 105}, {0x58207c, 2358}, {0x582158, 608}, {0x5821b0, 618}, {0x582294, 1211},
        {0x582398, 115}, {0x582418, 95}, {0x582464, 223}, {0x582484, 486}, {0x5824e8, 140}, {0x582530, 0}, {0x5825a8, 1710}, {0x5825b8, 148},
        {0x5825d8, 59}, {0x58262c, 64}, {0x582698, 113}, {0x582788, 2356}, {0x5827a0, 2359}, {0x5827c4, 107}, {0x5827e8, 1695}, {0x582860, 149},
        {0x5828a8, 116}, {0x5828b0, 1684}, {0x5828c0, 32}, {0x5828ec, 2357}, {0x582918, 111}, {0x582944, 1697}, {0x582968, 52}, {0x582984, 136},
        {0x582a6c, 60}, {0x582a70, 112}, {0x582aac, 114}, {0x582aec, 70}, {0x582bc4, 104}, {0x582c08, 154}, {0x582c4c, 1691}, {0x582c6c, 232},
        {0x582ce8, 101}, {0x582d68, 146}, {0x582d80, 145}, {0x582d88, 1699}, {0x582dcc, 147}, {0x582dd0, 97}, {0x582de4, 144}, {0x582e4c, 16},
        {0x582ea0, 142}, {0x582eec, 96}, {0x582fa4, 108}, {0x582fbc, 71},
    };
    for (const auto& p : kUsed) EXPECT_STREQ(ptr<char>(ref<addr>(p.pointer)), sim::texts()[p.number]) << std::hex << p.pointer;
    using namespace sim::phrases;
    constexpr struct { addr first; sim::PhraseList list; } kLists[] = {{0x58325c, kSupplierNames}, {0x582fd8, kEvents}, {0x5840d4, kBuildings}, {0x583544, kIngredients}, {0x583770, kFurniture},
        {0x5834d4, kGuestGroups}, {0x583078, kRestaurantNames}, {0x583bb0, kCompanyNames}, {0x583e14, kRewards}, {0x583ef4, kPenalties}};
    for (const auto& l : kLists) for (int32_t i = 0; i < l.list.count; ++i) EXPECT_STREQ(ptr<char>(ref<addr>(l.first + uint32_t(i) * 4)), l.list[i]) << std::hex << l.first << " " << i;
}
TEST_F(WithoutProgram, Format) {
    on_guest([] {
        constexpr addr kVsprintf = 0x54f084;
        const addr memory = guest::alloc(0x1000), text = memory + 0x400, arguments = memory + 0x800, word = memory + 0x900;
        std::strcpy(ptr<char>(word), "Margherita");
        const auto same = [&](const char* form, std::initializer_list<uint32_t> values) {
            std::strcpy(ptr<char>(text), form);
            std::ranges::copy(values, ptr<uint32_t>(arguments));
            guest::call(kVsprintf, {memory, text, arguments});
            EXPECT_EQ(port::format(form, ptr<uint32_t>(arguments)), ptr<char>(memory)) << form;
        };
        const auto low = [](double v) { return uint32_t(std::bit_cast<uint64_t>(v)); };
        const auto high = [](double v) { return uint32_t(std::bit_cast<uint64_t>(v) >> 32); };
        same("no arguments, 100%%", {});
        same("%d %i %u %x %X %o", {uint32_t(-12), 34, uint32_t(-1), 0xbeef, 0xbeef, 8});
        same("%5d|%-5d|%05d|%+d|%.3d|%*d", {1, 2, 3, 4, 5, 6, 7});
        same("%s|%12s|%-12s|%.4s|%s", {word, word, word, word, 0});
        same("%c%c", {'a', 'b'});
        same("%hd %hu %ld %I64d", {0x18000, 0x18000, uint32_t(-5), 0, 1});
        for (const double v : {0.0, 1.5, -1234.5678, 1e9}) same("%f %.2f %8.1f %d", {low(v), high(v), low(v), high(v), low(v), high(v), 9});
        guest::free(memory);
    });
}
// Every object that a loaded game has at hand is deleted through its table, by the original and by us.
TEST_F(WithoutProgram, DeletedObjects) {
    load("third-quarter.piz");
    on_guest([] {
        const Installed native([] { install_all(port::deleting_functions()); });
        const auto deletes = [&](const char* what, addr object) {
            for (const uint32_t frees : {0u, 1u}) {
                const Comparison c = native.compare([&] { guest::thiscall(ref<addr>(ref<addr>(object)), object, {frees}); return 0u; });
                EXPECT_TRUE(c) << what << " " << frees << "\n" << c;
            }
        };
        const addr list = guest::alloc(sizeof(sim::List)), area = guest::alloc(sim::ChangedArea::kBytes);
        ref<sim::List>(list).create(10);
        guest::thiscall(0x534d60, area, {64, 32, 4});
        deletes("list", list);
        deletes("changed area", area);
        sim::City& city = sim::game().played_city();
        deletes("building", to_guest(city.buildings().at<sim::Building>(7)));
        deletes("type of furniture", sim::game().furniture_types().find(3));
        deletes("person", sim::game().people().find(5));
    });
}
