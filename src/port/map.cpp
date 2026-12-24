#include "port/map.h"
#include "game/internal.h"
#include "port/internal.h"
#include "port/port.h"
#include "sim/map.h"

namespace pc2::port {
using namespace guest;
namespace {
constexpr addr kAnimationLock = 0x5842a0, kFramesLock = 0x584248, kChangedArea = 0x58072c, kViewWidth = 0x571958, kViewHeight = 0x57195c;
// Fields of the game
constexpr addr kCities = 0x04, kMapLock = 0x248, kCity = 0x2f4, kPlaneOrigins = 0x36c, kPage = 0x2da0;
constexpr int32_t kPageWithBar = 2;
// Original code
constexpr addr kFind = 0x4017f0, kCompany = 0x488be0, kAdvertising = 0x4e34e0, kStartPlane = 0x4dc760, kCarStartsAgain = 0x4d3680;
constexpr addr kOpenFile = 0x402290, kSeek = 0x540000, kReadFile = 0x402750, kCloseFile = 0x402990;
MapPorts g_ports;

addr the_game() { return ref<addr>(game::kGame); }
} // namespace

uint32_t MapPorts::game_ms() { return uint32_t(game::game_time_ns() / 1'000'000); }
sim::Lock& MapPorts::animation_lock() { return ref<sim::Lock>(kAnimationLock); }
sim::Lock& MapPorts::frames_lock() { return ref<sim::Lock>(kFramesLock); }
sim::Lock& MapPorts::map_lock() { return ref<sim::Lock>(ref<addr>(the_game() + kMapLock)); }
sim::ChangedArea& MapPorts::changed_area() { return ref<sim::ChangedArea>(ref<addr>(kChangedArea)); }
int32_t MapPorts::view_width() { return ref<int32_t>(kViewWidth); }
int32_t MapPorts::view_height() { return ref<int32_t>(kViewHeight); }
bool MapPorts::has_bottom_bar() { return ref<int32_t>(the_game() + kPage) == kPageWithBar; }
int32_t* MapPorts::plane_origins() { return ptr<int32_t>(the_game() + kPlaneOrigins); }
void MapPorts::plane_has_left(int32_t company) {
    const addr campaign = thiscall(kAdvertising, thiscall(kCompany, the_game(), {uint32_t(company)}));
    if (!campaign || !ref<int32_t>(campaign + 4)) return;
    thiscall(kStartPlane, thiscall(kFind, the_game() + kCities, {ref<uint32_t>(the_game() + kCity), 0}), {uint32_t(company)});
}
void MapPorts::car_starts_again(uint32_t car) { thiscall(kCarStartsAgain, car); }
bool MapPorts::read_file(uint32_t container, const char* name, uint32_t offset, void* to, uint32_t bytes) {
    const addr file = thiscall(kOpenFile, container, {to_guest(name), 0});
    if (!file) return false;
    call(kSeek, {offset, file, 0});
    thiscall(kReadFile, container, {to_guest(to), bytes, file});
    thiscall(kCloseFile, container, {file});
    return true;
}

void install_map() {
    sim::set_map_ports(g_ports);
}
} // namespace pc2::port
