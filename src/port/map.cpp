#include "port/map.h"
#include <algorithm>
#include <cstdio>
#include <mutex>
#include <vector>
#include "core/log.h"
#include "game/internal.h"
#include "port/internal.h"
#include "port/port.h"
#include "sim/archives.h"
#include "sim/furniture.h"
#include "sim/map.h"
#include "sim/picture.h"
#include "sim/restaurant.h"
#include "sim/stream.h"

namespace pc2::port {
using namespace guest;
namespace {
constexpr addr kAnimationLock = 0x5842a0, kFramesLock = 0x584248, kChangedArea = 0x58072c, kSpriteLibrary = 0x57c5cc, kDisplay = 0x57c5c8, kSaveVersion = 0x57c668;
constexpr addr kViewSize = 0x571950, kBufferSize = 0x571958, kCellsAround = 0x571960;
constexpr addr kViewWidth = 0x571958, kViewHeight = 0x57195c, kViewColumns = 0x571960, kViewRows = 0x571964;
constexpr addr kCityName = 0x57bb44, kInitializeSection = 0x55c174, kDeleteSection = 0x55c1c0; // the last two: slots of the imports
constexpr addr kMapVtable = 0x55c5d4, kChangedAreaVtable = 0x55c810;
// Fields of the game
constexpr addr kCities = 0x04, kPeople = 0x3c, kFurnitureTypes = 0x74, kChosenFurniture = 0x220, kViewLock = 0x240, kMapLock = 0x248, kWindow = 0x264, kPage = 0x2d8, kCity = 0x2f4,
               kPlaneOrigins = 0x36c, kPaused = 0x1508, kPanel = 0x2da0;
constexpr int32_t kFurniturePage = 11, kPanelWithBar = 2;
// Original code
constexpr addr kNew = 0x54e221, kCompany = 0x488be0, kAdvertising = 0x4e34e0, kStartPlane = 0x4dc760, kCarStartsAgain = 0x4d3680;
constexpr addr kOpenFile = 0x402290, kReadFile = 0x402750, kCloseFile = 0x402990, kRead = 0x54cbc1, kWrite = 0x54cc2b;
constexpr addr kRefreshWindow = 0x5301c0, kChairBreaks = 0x480d80, kLoadSprite = 0x53c7f0, kLoadPicture = 0x535fc0;
constexpr addr kSetViewLimits = 0x4ed0a0, kBakeGround = 0x4f4400;
constexpr addr kGameDirectory = 0x57c278, kShareMode = 0x55cc38, kOpenStream = 0x54cc99;
constexpr uint32_t kStreamObject = 0x5c, kInBinary = 0xa1, kSpriteBytes = 0x50, kPictureBytes = 0x11c;

addr the_game() { return ref<addr>(game::kGame); }
template <class T> T& self(const Call& c) { return ref<T>(c.r.ecx); }
void out(addr to, int32_t value) { ref<int32_t>(to) = value; }
sim::List& maps(const Call& c) { return self<sim::SpriteLibrary>(c).maps(); }
bool paused() { return ref<uint32_t>(the_game() + kPaused); }

// The original's streams only reach game memory, so everything passes through one piece of it.
std::mutex g_stream_mutex;
constexpr uint32_t kStreamBytes = 1u << 16;
class GuestReader final : public sim::Reader {
public:
    explicit GuestReader(addr stream) : stream_(stream) {}
    void read(void* to, uint32_t bytes) override {
        const std::lock_guard lock(g_stream_mutex);
        const addr buffer = map_ports().stream_buffer();
        thiscall(kRead, stream_, {buffer, bytes});
        std::memcpy(to, ptr(buffer), bytes);
    }
    void fail() override {}
private:
    addr stream_;
};
class GuestWriter final : public sim::Writer { // collects: maps consist of hundreds of thousands of small values
public:
    explicit GuestWriter(addr stream) : stream_(stream) { collected_.reserve(kStreamBytes); }
    ~GuestWriter() { flush(); }
    void write(const void* from, uint32_t bytes) override {
        if (collected_.size() + bytes > kStreamBytes) flush();
        const auto* const p = static_cast<const uint8_t*>(from);
        collected_.insert(collected_.end(), p, p + bytes);
    }
private:
    void flush() {
        if (collected_.empty()) return;
        const std::lock_guard lock(g_stream_mutex);
        const addr buffer = map_ports().stream_buffer();
        std::ranges::copy(collected_, ptr<uint8_t>(buffer));
        thiscall(kWrite, stream_, {buffer, uint32_t(collected_.size())});
        collected_.clear();
    }
    addr stream_;
    std::vector<uint8_t> collected_;
};
} // namespace

MapPorts::MapPorts() : scratch_(alloc(kScratchBytes)), stream_buffer_(alloc(kStreamBytes)) {}
MapPorts& map_ports() { static MapPorts ports; return ports; }
uint32_t MapPorts::game_ms() { return uint32_t(game::game_time_ns() / 1'000'000); }
sim::Lock& MapPorts::animation_lock() { return ref<sim::Lock>(kAnimationLock); }
sim::Lock& MapPorts::frames_lock() { return ref<sim::Lock>(kFramesLock); }
sim::Lock& MapPorts::map_lock() { return ref<sim::Lock>(ref<addr>(the_game() + kMapLock)); }
sim::Lock& MapPorts::view_lock() { return ref<sim::Lock>(ref<addr>(the_game() + kViewLock)); }
sim::ChangedArea& MapPorts::changed_area() { return ref<sim::ChangedArea>(ref<addr>(kChangedArea)); }
bool MapPorts::has_changed_area() { return ref<addr>(kChangedArea); }
sim::SpriteLibrary& MapPorts::library() { return ref<sim::SpriteLibrary>(ref<addr>(kSpriteLibrary)); }
int32_t MapPorts::view_width() { return ref<int32_t>(kViewWidth); }
int32_t MapPorts::view_height() { return ref<int32_t>(kViewHeight); }
int32_t MapPorts::view_columns() { return ref<int32_t>(kViewColumns); }
int32_t MapPorts::view_rows() { return ref<int32_t>(kViewRows); }
bool MapPorts::has_bottom_bar() { return ref<int32_t>(the_game() + kPanel) == kPanelWithBar; }
int32_t MapPorts::save_version() { return ref<int32_t>(kSaveVersion); }
sim::List& MapPorts::furniture_types() { return ref<sim::List>(the_game() + kFurnitureTypes); }
sim::List& MapPorts::people() { return ref<sim::List>(the_game() + kPeople); }

int32_t* MapPorts::plane_origins() { return ptr<int32_t>(the_game() + kPlaneOrigins); }
void MapPorts::plane_has_left(int32_t company) {
    const addr campaign = thiscall(kAdvertising, thiscall(kCompany, the_game(), {uint32_t(company)}));
    if (!campaign || !ref<int32_t>(campaign + 4)) return;
    thiscall(kStartPlane, ref<sim::List>(the_game() + kCities).find(ref<int32_t>(the_game() + kCity)), {uint32_t(company)});
}
void MapPorts::car_starts_again(uint32_t car) { thiscall(kCarStartsAgain, car); }

void MapPorts::show_condition(sim::Furniture& f) {
    const addr game = the_game(), window = ref<addr>(game + kWindow);
    if (ref<addr>(game + kChosenFurniture) == to_guest(&f) && ref<int32_t>(game + kPage) == kFurniturePage && window) thiscall(kRefreshWindow, window, {0xfffe79e5, 35, 0});
}
void MapPorts::chair_breaks(sim::Restaurant& r, sim::Furniture& f) { thiscall(kChairBreaks, to_guest(&r), {to_guest(&f)}); }

bool MapPorts::read_file(uint32_t container, const char* name, uint32_t offset, void* to, uint32_t bytes) {
    const addr file = thiscall(kOpenFile, container, {to_guest(name), 0});
    if (!file) return false;
    ref<sim::OpenFile>(file).seek(int32_t(offset), sim::OpenFile::From::Begin);
    thiscall(kReadFile, container, {to_guest(to), bytes, file});
    thiscall(kCloseFile, container, {file});
    return true;
}
sim::Sprite* MapPorts::load_sprite(sim::SpriteLibrary& l, const char* name) {
    const addr file = scratch_ + 4;
    std::snprintf(ptr<char>(file), kScratchBytes - 4, "%s", name);
    return ptr<sim::Sprite>(thiscall(kLoadSprite, call(kNew, {kSpriteBytes}), {ref<addr>(kDisplay), l.container(), file, scratch_, 0, 0, 0}));
}
sim::Sprite* MapPorts::load_floor(sim::SpriteLibrary& l, const char* name) {
    sim::Sprite* const floor = load_sprite(l, name);
    if (!ref<int32_t>(scratch_)) return floor;              // the error
    if (floor) destroy(*floor);
    return nullptr;
}
sim::Picture* MapPorts::load_city_picture(sim::SpriteLibrary& l) {
    const addr name = scratch_ + 4;
    std::snprintf(ptr<char>(name), kScratchBytes - 4, "%s.tga", ptr<char>(kCityName));
    return ptr<sim::Picture>(thiscall(kLoadPicture, call(kNew, {kPictureBytes}), {name, ref<addr>(kDisplay), l.container(), scratch_, 0}));
}
void MapPorts::read_map_file(const char* name, const std::function<void(sim::Reader&)>& use) {
    const addr path = scratch_ + 4;
    std::snprintf(ptr<char>(path), kScratchBytes - 4, "%sIsokarten\\%s", ptr<char>(kGameDirectory), name);
    const addr stream = thiscall(kOpenStream, call(kNew, {kStreamObject}), {path, kInBinary, ref<uint32_t>(kShareMode), 1});
    { GuestReader r(stream); use(r); }
    const addr base = stream + ref<uint32_t>(ref<addr>(stream) + 4); // the class has a virtual base, which holds the destructor
    thiscall(ref<addr>(ref<addr>(base)), base, {1});
}
void MapPorts::unknown_sprite(const char* name) {
    log::warn(log::Cat::App, "a map names an unknown sprite: {}", name);
}
void MapPorts::destroy(sim::Object& o) { thiscall(ref<addr>(o.vtable()), to_guest(&o), {1}); }
void MapPorts::destroy_section(void* section) { call(ref<addr>(kDeleteSection), {to_guest(section)}); }
void MapPorts::create_section(void* section) { call(ref<addr>(kInitializeSection), {to_guest(section)}); }
void MapPorts::set_view_limits(sim::Map& m) { thiscall(kSetViewLimits, to_guest(&m)); }
void MapPorts::bake_ground(sim::Map& m) { thiscall(kBakeGround, to_guest(&m), {ref<addr>(kDisplay), 0}); }

void install_map() {
    sim::set_map_ports(map_ports());
    replace(0x533310, "convert old sequence", {0x53, 0x8b, 0x5c, 0x24, 0x08}, [](Call& c) { const uint32_t* const a = c.args; sim::convert_sequence(ref<sim::OldSequence>(a[0]), ref<sim::Sequence>(a[1])); }, 8);
    replace(0x533400, "load frames", {0x56, 0x8b, 0xf1, 0x8a, 0x46}, [](Call& c) { self<sim::AnimationSet>(c).load_frames(); }, 0);
    replace(0x5334d0, "drop frames", {0x53, 0x56, 0x8b, 0xf1, 0x32}, [](Call& c) { self<sim::AnimationSet>(c).drop_frames(); }, 0);
    replace(0x5336f0, "bounds of an animation", {0x8b, 0x41, 0x54, 0x83, 0xec}, [](Call& c) { const uint32_t* const a = c.args; const auto b = self<sim::AnimationSet>(c).bounds(); out(a[0], b.width); out(a[1], b.height); out(a[2], b.left); out(a[3], b.top); }, 16);
    replace(0x5338c0, "add animation", {0x51, 0x53, 0x55, 0x8b, 0xe9}, [](Call& c) { const uint32_t* const a = c.args; c.r.eax = uint32_t(self<sim::AnimationSet>(c).add(int32_t(a[0]))); }, 4);
    replace(0x533aa0, "start animation", {0x56, 0x57, 0x8b, 0x7c, 0x24}, [](Call& c) { const uint32_t* const a = c.args; c.r.eax = self<sim::AnimationSet>(c).start(int32_t(a[0]), int32_t(a[1])); }, 8);
    replace(0x533af0, "start segment", {0x53, 0x55, 0x56, 0x57, 0x8b}, [](Call& c) { const uint32_t* const a = c.args; c.r.eax = self<sim::AnimationSet>(c).start_segment(int32_t(a[0]), int32_t(a[1]), uint8_t(a[2])); }, 12);
    replace(0x534150, "advance animation", {0x53, 0x8b, 0x5c, 0x24, 0x08}, [](Call& c) { const uint32_t* const a = c.args; c.r.eax = self<sim::AnimationSet>(c).advance(int32_t(a[0]), sim::map_ports().game_ms()); }, 4);
    replace(0x534c30, "set animation speed", {0x8b, 0x44, 0x24, 0x04, 0x85}, [](Call& c) { const uint32_t* const a = c.args; self<sim::AnimationSet>(c).set_speed(int32_t(a[0]), ref<double>(to_guest(&a[1]))); }, 12);
    replace(0x534d60, "create changed area", {0x8b, 0x44, 0x24, 0x04, 0x56}, [](Call& c) { const uint32_t* const a = c.args; self<sim::ChangedArea>(c).vtable() = kChangedAreaVtable; self<sim::ChangedArea>(c).create(int32_t(a[0]), int32_t(a[1]), int32_t(a[2])); c.r.eax = c.r.ecx; }, 12);
    replace(0x534df0, "clear changed area", {0x8b, 0xd1, 0x57, 0x83, 0xc8}, [](Call& c) { self<sim::ChangedArea>(c).clear(); }, 0);
    replace(0x534e20, "add to changed area", {0x83, 0xec, 0x20, 0x8b, 0x54}, [](Call& c) { const uint32_t* const a = c.args; self<sim::ChangedArea>(c).add(ref<sim::Rect>(a[0])); }, 4);
    replace(0x4e5eb0, "load furniture", {0x53, 0x56, 0x8b, 0xf1, 0x57}, [](Call& c) { const uint32_t* const a = c.args; GuestReader r(a[0]); self<sim::Furniture>(c).load(r); }, 4);
    replace(0x4e5e30, "save furniture", {0x56, 0x8b, 0xf1, 0x57, 0x8b}, [](Call& c) { const uint32_t* const a = c.args; GuestWriter w(a[0]); self<sim::Furniture>(c).save(w); }, 4);
    replace(0x4e6020, "repair furniture", {0x83, 0xec, 0x24, 0x55, 0x56}, [](Call& c) { const uint32_t* const a = c.args; self<sim::Furniture>(c).repair(ref<sim::Map>(a[0])); }, 4);
    replace(0x4e6170, "break furniture", {0x8b, 0x44, 0x24, 0x04, 0x83}, [](Call& c) { const uint32_t* const a = c.args; self<sim::Furniture>(c).break_down(ref<sim::Restaurant>(a[0])); }, 4);
    replace(0x4e6300, "set condition of furniture", {0x8b, 0x44, 0x24, 0x04, 0x25}, [](Call& c) { const uint32_t* const a = c.args; self<sim::Furniture>(c).set_condition(uint8_t(a[0])); }, 4);
    replace(0x4e6340, "redraw furniture", {0x8b, 0x41, 0x20, 0x83, 0xec}, [](Call& c) { const uint32_t* const a = c.args; self<sim::Furniture>(c).redraw(ref<sim::Map>(a[0])); }, 4);
    replace(0x4e9d90, "drop frames of figures", {0x53, 0x56, 0x57, 0x8b, 0xf9}, [](Call& c) { self<sim::SpriteLibrary>(c).drop_frames(); }, 0);
    replace(0x4eaaa0, "save sprite names", {0x83, 0xec, 0x34, 0x53, 0x55}, [](Call& c) { const uint32_t* const a = c.args; GuestWriter w(a[0]); self<sim::SpriteLibrary>(c).write_names(w); }, 4);
    replace(0x4eab00, "load sprite names", {0x83, 0xec, 0x64, 0x53, 0x8b}, [](Call& c) { const uint32_t* const a = c.args; GuestReader r(a[0]); self<sim::SpriteLibrary>(c).read_renumbering(r); }, 4);
    replace(0x4ead00, "move all figures", {0xa1, 0x70, 0xc6, 0x57, 0x00}, [](Call& c) { if (!paused()) for (int32_t i = 0; i < maps(c).live; ++i) maps(c).at<sim::Map>(i)->move_figures(); }, 0);
    replace(0x4ead50, "restart clocks of figures", {0x56, 0x57, 0x8b, 0xf9, 0x33}, [](Call& c) { for (int32_t i = 0; i < maps(c).live; ++i) maps(c).at<sim::Map>(i)->restart_clocks(); }, 0);
    replace(0x4eae00, "view margins", {0x83, 0x79, 0x0c, 0x10, 0x75}, [](Call& c) { self<sim::Map>(c).set_view_margins(); }, 0);
    replace(0x4eae60, "drop hidden cells", {0x83, 0xec, 0x24, 0x53, 0x8b}, [](Call& c) { self<sim::Map>(c).drop_hidden_cells({sim::map_ports().view_columns(), sim::map_ports().view_rows()}); }, 0);
    replace(0x4eb0f0, "create map from file", {0x6a, 0xff, 0x68, 0x20, 0x9f}, [](Call& c) { const uint32_t* const a = c.args; sim::Map& m = self<sim::Map>(c); m.vtable() = kMapVtable; m.create(ref<sim::SpriteLibrary>(a[0]), ptr<char>(a[1])); c.r.eax = c.r.ecx; }, 8);
    replace(0x4eb280, "create map from saved game", {0x6a, 0xff, 0x68, 0x4c, 0x9f}, [](Call& c) { const uint32_t* const a = c.args; sim::Map& m = self<sim::Map>(c); GuestReader r(a[1]); m.vtable() = kMapVtable; m.create(ref<sim::SpriteLibrary>(a[0]), r); c.r.eax = c.r.ecx; }, 8);
    replace(0x4eb350, "destroy map", {0x6a, 0xff, 0x68, 0x7c, 0x9f}, [](Call& c) { sim::Map& m = self<sim::Map>(c); m.vtable() = kMapVtable; m.destroy(); }, 0);
    replace(0x4eb4f0, "apply style", {0x6a, 0xff, 0x68, 0xba, 0x9f}, [](Call& c) { const uint32_t* const a = c.args; self<sim::Map>(c).apply_style(sim::Map::RoomSize(a[0]), sim::Map::Style(a[1])); }, 8);
    replace(0x4eb900, "load map", {0x6a, 0xff, 0x68, 0xec, 0x9f}, [](Call& c) { const uint32_t* const a = c.args; GuestReader r(a[0]); self<sim::Map>(c).load(r); }, 4);
    replace(0x4ec4f0, "save map", {0x81, 0xec, 0x80, 0x00, 0x00}, [](Call& c) { const uint32_t* const a = c.args; GuestWriter w(a[0]); self<sim::Map>(c).save(w); }, 8);
    replace(0x4ecb30, "save figure", {0x83, 0xec, 0x1c, 0x53, 0x56}, [](Call& c) { const uint32_t* const a = c.args; GuestWriter w(a[0]); self<sim::Map>(c).save_figure(w, ref<sim::Figure>(a[1])); }, 8);
    replace(0x4ecd70, "load figure", {0x83, 0xec, 0x18, 0x53, 0x55}, [](Call& c) { const uint32_t* const a = c.args; GuestReader r(a[0]); self<sim::Map>(c).load_figure(r, ref<sim::Figure>(a[1])); }, 8);
    replace(kSetViewLimits, "limits of the view", {0x83, 0xec, 0x20, 0x56, 0x8b}, [](Call& c) {
        sim::Map& m = self<sim::Map>(c);
        m.find_view_limits(ref<sim::Size>(m.is_room() ? kBufferSize : kViewSize), ref<sim::Size>(kCellsAround));
    }, 0);
    replace(0x4ed440, "move view", {0x8b, 0x44, 0x24, 0x04, 0x56}, [](Call& c) { const uint32_t* const a = c.args; c.r.eax = self<sim::Map>(c).move_view(int32_t(a[0]), int32_t(a[1])); }, 8);
    replace(0x4ed5a0, "cell at place", {0x83, 0xec, 0x34, 0x53, 0x55}, [](Call& c) { const uint32_t* const a = c.args; c.r.eax = to_guest(self<sim::Map>(c).cell_at(int32_t(a[0]), int32_t(a[1]), a[2] ? sim::Map::From::Map : sim::Map::From::View, a[3])); }, 16);
    replace(0x4edb70, "open nodes", {0x51, 0x6a, 0x00, 0x8d, 0x44}, [](Call& c) { const uint32_t* const a = c.args; self<sim::Map>(c).open_nodes(sim::Graph(a[0])); }, 4);
    replace(0x4eeef0, "drop animations of a layer", {0xa1, 0x70, 0xc6, 0x57, 0x00}, [](Call& c) { const uint32_t* const a = c.args; sim::drop_animations(ref<sim::Layer>(a[0])); }, 4);
    replace(0x4eef40, "load animations of a layer", {0x51, 0x53, 0x55, 0x8b, 0x6c}, [](Call& c) { const uint32_t* const a = c.args; self<sim::Map>(c).load_animations(ref<sim::Layer>(a[1]), int32_t(a[0])); }, 8);
    replace(0x4ef110, "put figure in drawing order", {0x51, 0x8b, 0x44, 0x24, 0x08}, [](Call& c) { const uint32_t* const a = c.args; self<sim::Map>(c).put_in_drawing_order(ref<sim::Cell>(a[0]), ref<sim::Figure>(a[1])); }, 8);
    replace(0x4f1280, "random node", {0x51, 0x6a, 0x00, 0x8d, 0x44}, [](Call& c) { const uint32_t* const a = c.args; c.r.eax = to_guest(self<sim::Map>(c).random_node(sim::Graph(a[0]))); }, 4);
    replace(0x4f12c0, "random plain node", {0x56, 0x8b, 0x74, 0x24, 0x08}, [](Call& c) { const uint32_t* const a = c.args; c.r.eax = to_guest(self<sim::Map>(c).random_plain_node(sim::Graph(a[0]))); }, 12);
    replace(0x4f12e0, "nodes near", {0x51, 0x53, 0x55, 0x56, 0x57}, [](Call& c) { const uint32_t* const a = c.args; self<sim::Map>(c).nodes_near(ref<sim::List>(a[0]), ref<sim::Node>(a[1]), int32_t(a[2]), int32_t(a[3])); }, 16);
    replace(0x4f1370, "add figure", {0x8b, 0x81, 0xbc, 0x00, 0x00}, [](Call& c) { const uint32_t* const a = c.args; self<sim::Map>(c).add_figure(ref<sim::Figure>(a[0])); }, 4);
    replace(0x4f13d0, "remove figure", {0x53, 0x55, 0x56, 0x8b, 0xf1}, [](Call& c) { const uint32_t* const a = c.args; c.r.eax = self<sim::Map>(c).remove_figure(ref<sim::Figure>(a[0])); }, 4);
    replace(0x4f14a0, "distance of nodes", {0xb8, 0x6c, 0x19, 0x01, 0x00}, [](Call& c) { const uint32_t* const a = c.args; c.r.eax = uint32_t(self<sim::Map>(c).distance(ref<sim::Node>(a[0]), ref<sim::Node>(a[1]), ptr<uint16_t>(a[2]))); }, 12);
    replace(0x4f1750, "find path", {0xb8, 0x8c, 0x1c, 0x01, 0x00}, [](Call& c) { const uint32_t* const a = c.args; c.r.eax = self<sim::Map>(c).find_path(ref<sim::Node>(a[0]), ref<sim::Node>(a[1]), ref<sim::Figure>(a[2]), sim::Graph(a[3])); }, 16);
    replace(0x4f1ab0, "plan path", {0x53, 0x55, 0x56, 0x8b, 0x74}, [](Call& c) { const uint32_t* const a = c.args; c.r.eax = self<sim::Map>(c).plan_path(sim::Graph(a[0]), ref<sim::Figure>(a[1]), ref<sim::Node>(a[2]), ref<sim::Node>(a[3])); }, 16);
    replace(0x4f1b60, "wait for traffic", {0x83, 0xec, 0x08, 0x53, 0x55}, [](Call& c) { const uint32_t* const a = c.args; c.r.eax = self<sim::Map>(c).must_wait(ref<sim::Figure>(a[0])); }, 4);
    replace(0x4f21e0, "move figure", {0x55, 0x8b, 0xec, 0x83, 0xe4}, [](Call& c) { const uint32_t* const a = c.args; self<sim::Map>(c).move_figure(ref<sim::Figure>(a[0]), a[1]); }, 8);
    replace(0x4f2ac0, "cells under a new piece", {0x6a, 0xff, 0x68, 0x0b, 0xa0}, [](Call& c) { const uint32_t* const a = c.args; c.r.eax = to_guest(self<sim::Map>(c).cells_under(ref<sim::FurnitureType>(a[0]), int32_t(a[1]), int32_t(a[2]))); }, 16);
    replace(0x4f2b60, "cells under furniture", {0x6a, 0xff, 0x68, 0x2b, 0xa0}, [](Call& c) { const uint32_t* const a = c.args; c.r.eax = to_guest(self<sim::Map>(c).cells_under(ref<sim::Furniture>(a[0]))); }, 8);
    replace(0x4f2e50, "mark furniture", {0x51, 0x55, 0x8b, 0xe9, 0x33}, [](Call& c) { const uint32_t* const a = c.args; self<sim::Map>(c).mark_furniture(ref<sim::Restaurant>(a[0])); }, 8);
    replace(0x4f2fc0, "block footpaths", {0x83, 0xec, 0x28, 0x53, 0x55}, [](Call& c) { const uint32_t* const a = c.args; sim::Map& m = self<sim::Map>(c); const auto& cells = ref<sim::List>(a[1]); if (a[0]) m.block(cells); else m.unblock(cells); }, 8);
    replace(0x4f3200, "build footpaths", {0x83, 0xec, 0x2c, 0x53, 0x55}, [](Call& c) { const uint32_t* const a = c.args; self<sim::Map>(c).mark_furniture(ref<sim::Restaurant>(a[0])); self<sim::Map>(c).build_footpaths(); }, 4);
    replace(0x4f3a90, "random entrance", {0x56, 0x8b, 0xf1, 0x8b, 0x86}, [](Call& c) { c.r.eax = to_guest(self<sim::Map>(c).random_entrance()); }, 0);
    replace(0x4f3ad0, "random exit", {0x56, 0x8b, 0xf1, 0x8b, 0x86}, [](Call& c) { c.r.eax = to_guest(self<sim::Map>(c).random_exit()); }, 0);
    replace(0x4f3ce0, "random kitchen cell", {0x83, 0xec, 0x10, 0x53, 0x55}, [](Call& c) { const uint32_t* const a = c.args; c.r.eax = to_guest(self<sim::Map>(c).random_kitchen_cell(ref<sim::Restaurant>(a[0]))); }, 4);
    replace(0x4f3ec0, "connect door", {0x55, 0x8b, 0xec, 0x83, 0xe4}, [](Call& c) { const uint32_t* const a = c.args; c.r.eax = to_guest(self<sim::Map>(c).connect_door(int32_t(a[0]), int32_t(a[1]), int32_t(a[2]))); }, 12);
    replace(0x4f43c0, "redraw ground later", {0x56, 0x57, 0x8b, 0xf1, 0x6a}, [](Call& c) { const uint32_t* const a = c.args; self<sim::Map>(c).redraw_ground(ref<sim::Rect>(a[0])); }, 4);
    replace(0x4f4ed0, "close isolated nodes", {0x56, 0x57, 0x8b, 0xf1, 0x6a}, [](Call& c) { self<sim::Map>(c).close_isolated_nodes(); }, 0);
    replace(0x4f4f20, "random place", {0x81, 0xec, 0xdc, 0x07, 0x00}, [](Call& c) { const uint32_t* const a = c.args; c.r.eax = to_guest(self<sim::Map>(c).random_place(sim::Map::Place(a[0]))); }, 4);
    replace(0x4f5cd0, "can a car start", {0x53, 0x56, 0x57, 0x8b, 0x7c}, [](Call& c) { const uint32_t* const a = c.args; c.r.eax = self<sim::Map>(c).car_can_start(ref<sim::Node>(a[0])); }, 4);
    replace(0x4f5ae0, "give up claims", {0x8b, 0x54, 0x24, 0x04, 0x8b}, [](Call& c) { const uint32_t* const a = c.args; self<sim::Map>(c).give_up_claims(ref<sim::Figure>(a[0])); }, 4);
}
} // namespace pc2::port
