#include "map_objects.h"
#include <fstream>
#include "sim/furniture.h"
#include "sim/restaurant.h"
#include "sim/stream.h"

using namespace pc2;
using namespace pc2::live;
using guest::thiscall;
namespace {
constexpr guest::addr kRead = 0x54cbc1, kWrite = 0x54cc2b, kStream = 0x1000; // nobody looks at the stream but the recorders
constexpr uint32_t kMapBytes = 0x10178;
std::vector<uint8_t> g_file, g_written;
size_t g_position;
void read_file(void* to, uint32_t bytes) {
    std::memset(to, 0, bytes);
    if (g_position < g_file.size()) std::memcpy(to, &g_file[g_position], std::min<size_t>(bytes, g_file.size() - g_position));
    g_position += bytes;
}
void stream_read(guest::Call& c) { read_file(guest::ptr(c.args[0]), c.args[1]); c.r.eax = c.r.ecx; }
void stream_write(guest::Call& c) { const auto* p = guest::ptr<uint8_t>(c.args[0]); g_written.insert(g_written.end(), p, p + c.args[1]); c.r.eax = c.r.ecx; }
struct FileReader final : sim::Reader {
    void read(void* to, uint32_t bytes) override { read_file(to, bytes); }
    void fail() override {}
};
struct FileWriter final : sim::Writer {
    std::vector<uint8_t> bytes;
    void write(const void* from, uint32_t n) override { const auto* p = static_cast<const uint8_t*>(from); bytes.insert(bytes.end(), p, p + n); }
};
class MapFilesCompare : public MapCompare {
protected:
    void SetUp() override {
        MapCompare::SetUp();
        if (IsSkipped() || HasFatalFailure()) return;
        ASSERT_NO_FATAL_FAILURE(load("third-quarter.piz"));
        replace(kRead, stream_read, 8);
        replace(kWrite, stream_write, 8);
    }
    template <class F> static std::vector<uint8_t> original_bytes(F save) { g_written.clear(); save(); return g_written; }
};
uint32_t hash_of(const std::vector<uint8_t>& bytes) { Hash h; for (const uint8_t b : bytes) h << b; return h.value; }
uint32_t with_file(const std::function<void()>& load) { g_position = 0; load(); return uint32_t(g_position); }
} // namespace

TEST_F(MapFilesCompare, SavedMapsAndFigures) {
    on_guest([&] {
        int figures = 0;
        const guest::addr memory = guest::alloc(kMapBytes);
        for (sim::Map* m : all_maps()) {
            const guest::addr map = at(m);
            g_file = original_bytes([&] { thiscall(0x4ec4f0, map, {kStream, 1}); });
            ASSERT_GT(g_file.size(), 100'000u);
            expect_same("save the map", [&] { return hash_of(original_bytes([&] { thiscall(0x4ec4f0, map, {kStream, 1}); })); }, [&] { FileWriter w; m->save(w); return hash_of(w.bytes); });
            CompareOptions o;
            o.timeout_ms = 120'000;
            expect_same("load the saved map", [&] { return with_file([&] { thiscall(0x4eb280, memory, {at(&library()), kStream}); }); },
                        [&] { return with_file([&] { FileReader r; ref<uint32_t>(memory) = 0x55c5d4; ref<sim::Map>(memory).create(library(), r); }); }, o);
            expect_same("destroy", [&] { thiscall(0x4eb350, map); return 0u; }, [&] { m->vtable() = 0x55c5d4; m->destroy(); return 0u; }, o);
            const auto all = figures_of(*m);
            for (size_t i = 0; i < all.size(); i += all.size() / 25 + 1) {
                sim::Figure& f = *all[i];
                g_file = original_bytes([&] { thiscall(0x4ecb30, map, {kStream, at(&f)}); });
                expect_same("save a figure", [&] { return hash_of(original_bytes([&] { thiscall(0x4ecb30, map, {kStream, at(&f)}); })); }, [&] { FileWriter w; m->save_figure(w, f); return hash_of(w.bytes); });
                sim::Figure& other = *all[(i + 1) % all.size()];
                const int32_t person = other.person();
                for (const int32_t version : {41, 42}) {
                    const auto prepare = [&] { ref<int32_t>(0x57c668) = version; if (f.is_car() != other.is_car()) other.person() = f.person(); };
                    expect_same("load a figure", [&] { prepare(); return with_file([&] { thiscall(0x4ecd70, map, {kStream, at(&other)}); }); },
                                [&] { prepare(); return with_file([&] { FileReader r; m->load_figure(r, other); }); });
                }
                other.person() = person;
                ++figures;
            }
        }
        EXPECT_GT(figures, 20);
    });
}

// The files that come with the game, which name their sprites.
TEST_F(MapFilesCompare, FilesOfTheGame) {
    on_guest([&] {
        const guest::addr memory = guest::alloc(kMapBytes);
        int files = 0;
        struct File { const char* name; bool has_stock; };
        for (const auto [name, has_stock] : {File{"Ber.iso", true}, File{"Par.iso", true}, File{"Iso_Filiale_roh_mittel.iso", true}, File{"Iso_Filiale_edel_mittel.iso", false}, File{"Iso_Filiale_rust_gross.iso", false}}) {
            std::ifstream in(std::filesystem::path(std::getenv("PC2_GAME_DIR")) / "Isokarten" / name, std::ios::binary);
            g_file.assign(std::istreambuf_iterator<char>(in), {});
            if (g_file.empty()) continue;
            ++files;
            for (const uint32_t seed : {1u, 99u}) {
                CompareOptions o;
                o.timeout_ms = 120'000;
                if (!has_stock) o.ignore.emplace_back(memory + 0x100, 8); // the original stores what its stack contains
                const auto prepare = [&] {
                    sim::host().random_state() = seed;
                    if (seed != 1) for (int32_t i = 40; i < 2400; i += 230) library().sprites()[i].name[0] = '#'; // names that are nowhere or elsewhere
                    if (seed != 1) for (int32_t i = 3; i < 2400; i += 9) std::swap(library().sprites()[i].name, library().sprites()[i + 1].name);
                };
                expect_same(name, [&] { prepare(); thiscall(0x4013a0, memory + 0x11c, {0}); ref<uint32_t>(memory + 4) = at(&library()); return with_file([&] { thiscall(0x4eb900, memory, {kStream}); }); },
                            [&] { prepare(); auto& m = ref<sim::Map>(memory); m.stations().create(0); m.library() = &library(); return with_file([&] { FileReader r; m.load(r); }); }, o);
            }
        }
        EXPECT_GE(files, 4);
    });
}

TEST_F(MapFilesCompare, LibraryAndFurniture) {
    on_guest([&] {
        sim::SpriteLibrary& l = library();
        const auto original = original_bytes([&] { thiscall(0x4eaaa0, at(&l), {kStream}); });
        FileWriter native;
        l.write_names(native);
        ASSERT_EQ(original.size(), native.bytes.size());
        // Before the first long name the original writes what happens to be in memory behind the shorter ones.
        for (size_t i = 0; i < original.size(); i += 50)
            ASSERT_STREQ(reinterpret_cast<const char*>(&original[i]), reinterpret_cast<const char*>(&native.bytes[i])) << i / 50;
        size_t different = 0;
        for (size_t i = 0; i < original.size(); ++i) different += original[i] != native.bytes[i];
        std::printf("%zu bytes behind names differ\n", different);
        g_file = original;
        std::rotate(g_file.begin(), g_file.begin() + 50 * 17, g_file.end());
        g_file[0] = '#';
        expect_same("names of an older library", [&] { return with_file([&] { thiscall(0x4eab00, at(&l), {kStream}); }); }, [&] { return with_file([&] { FileReader r; l.read_renumbering(r); }); });
        for (const int32_t i : {0, 1, 700, 2466, 2499}) {
            const std::string name = l.sprites()[i].name;
            const guest::addr copy = guest::strdup(name + "");
            ASSERT_EQ(thiscall(0x4eaa40, at(&l), {copy}), uint32_t(l.find_exact(name.c_str())));
            if (!name.empty()) expect_same("find", [&] { ref<char>(copy) |= 0x20; return thiscall(0x4eab80, at(&l), {copy}) & 0xffff; }, [&] { ref<char>(copy) |= 0x20; return uint32_t(l.find(guest::ptr<char>(copy))) & 0xffff; });
        }
        expect_same("frames of people", [&] { thiscall(0x4e9d90, at(&l)); return 0u; }, [&] { l.drop_frames(); return 0u; });

        const guest::addr piece = guest::alloc(sim::Furniture::kBytes);
        std::mt19937 engine(1);
        for (int i = 0; i < 6; ++i) {
            g_file.resize(32);
            for (uint8_t& b : g_file) b = uint8_t(engine());
            const int32_t taken = i * 2 - 3;
            std::memcpy(&g_file[12], &taken, 4);
            expect_same("furniture", [&] { thiscall(0x4e5d60, piece, {3, uint32_t(i)}); return with_file([&] { thiscall(0x4e5dc0, piece, {kStream}); }); },
                        [&] { auto& f = ref<sim::Furniture>(piece); f.vtable() = sim::host().vtable(sim::Class::Furniture); f.create(3, i); return with_file([&] { FileReader r; f.load(r); }); });
            expect_same("new furniture", [&] { thiscall(0x4e5d60, piece, {3, uint32_t(i)}); return 0u; },
                        [&] { auto& f = ref<sim::Furniture>(piece); f.vtable() = sim::host().vtable(sim::Class::Furniture); f.create(3, i); return 0u; });
            for (uint32_t k = 4; k < 0x24; ++k) ref<uint8_t>(piece + k) = uint8_t(engine());
            FileWriter w;
            ref<sim::Furniture>(piece).save(w);
            ASSERT_TRUE(original_bytes([&] { thiscall(0x4e5e30, piece, {kStream}); }) == w.bytes);
        }
        sim::Map& m = *all_maps().front();
        expect_same("animations of a layer", [&] {
            sim::host().random_state() = 4;
            for (int32_t i = 0, n = 0; n < 60; ++i) if (sim::CellState* s = m.cell(i)->state.get()) {
                guest::call(0x4eeef0, {at(&s->object)});
                thiscall(0x4eef40, at(&m), {arg(n % 3 ? 0x64c + n : 0x6a2), at(&s->object)});
                if (n++ % 4 == 0) guest::call(0x4eeef0, {at(&s->object)});
            }
            return 0u;
        }, [&] {
            sim::host().random_state() = 4;
            for (int32_t i = 0, n = 0; n < 60; ++i) if (sim::CellState* s = m.cell(i)->state.get()) {
                sim::drop_animations(s->object);
                m.load_animations(s->object, n % 3 ? 0x64c + n : 0x6a2);
                if (n++ % 4 == 0) sim::drop_animations(s->object);
            }
            return 0u;
        });
    });
}

// These open their files themselves.
class MapDirectoryCompare : public MapCompare {};
TEST_F(MapDirectoryCompare, MapsAndStyles) {
    ASSERT_NO_FATAL_FAILURE(load("third-quarter.piz"));
    on_guest([&] {
        const guest::addr memory = guest::alloc(kMapBytes);
        CompareOptions o;
        o.timeout_ms = 60'000;
        for (const std::string name : {"Ber.iso", "Iso_Filiale_roh_mittel.iso", "Iso_Filiale_mode_klein.iso"}) {
            const guest::addr file = guest::strdup(name);
            auto room = o;
            if (name == "Iso_Filiale_mode_klein.iso") room.ignore.emplace_back(memory + 0x100, 16); // see find_room_corners()
            expect_same(name, [&] { return thiscall(0x4eb0f0, memory, {at(&library()), file}); },
                        [&] { auto& m = ref<sim::Map>(memory); m.vtable() = 0x55c5d4; m.create(library(), guest::ptr<char>(file)); return memory; }, room);
        }
        for (sim::Map* m : all_maps()) {
            // The original without the change for wide windows, src/game/widescreen.cpp. It also stores the limits where nobody reads them.
            CompareOptions unread = o;
            unread.ignore.emplace_back(0x58073c, 16);
            for (const sim::Point p : {sim::Point{0, 0}, sim::Point{9000, 9000}, sim::Point{3000, 1500}}) for (const bool bare : {false, true})
                expect_same("limits of the view", [&] {
                    constexpr uint8_t kBytes[] = {0x83, 0xec, 0x20, 0x56, 0x8b, 0xf1, 0x57, 0x8b};
                    std::memcpy(guest::ptr(0x4ed0a0), kBytes, sizeof kBytes);
                    m->view_x() = p.x; m->view_y() = p.y;
                    if (bare) { m->picture() = nullptr; m->ground() = nullptr; }
                    thiscall(0x4ed0a0, at(m));
                    return 0u;
                }, [&] {
                    m->view_x() = p.x; m->view_y() = p.y;
                    if (bare) { m->picture() = nullptr; m->ground() = nullptr; }
                    m->find_view_limits(m->is_room() ? ref<sim::Size>(0x571958) : ref<sim::Size>(0x571950), ref<sim::Size>(0x571960));
                    return 0u;
                }, unread);
            if (!m->is_room()) continue;
            for (int32_t size = 0; size < 3; ++size) for (int32_t style = 0; style < 5; ++style) {
                const char* const sizes[] = {"klein", "mittel", "gross"};
                const char* const styles[] = {"einf", "rust", "mode", "edel", "roh"};
                bool exists = false;
                for (const auto& e : std::filesystem::directory_iterator(std::filesystem::path(std::getenv("PC2_GAME_DIR")) / "Isokarten")) {
                    std::string f = e.path().filename().string();
                    std::ranges::transform(f, f.begin(), [](unsigned char c) { return std::tolower(c); });
                    exists |= f == std::format("iso_filiale_{}_{}.sty", styles[style], sizes[size]);
                }
                if (!exists) { std::printf("no style %s %s\n", styles[style], sizes[size]); continue; }
                expect_same(std::format("style {} {}", size, style), [&] { thiscall(0x4eb4f0, at(m), {uint32_t(size), uint32_t(style)}); return 0u; },
                            [&] { m->apply_style(sim::Map::RoomSize(size), sim::Map::Style(style)); return 0u; }, o);
            }
        }
    });
}
