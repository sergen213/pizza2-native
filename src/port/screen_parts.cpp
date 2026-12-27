// Smaller parts of the screen: messages, portraits, the display of the money and building sites.
#include "port/screen_parts.h"
#include "game/internal.h"
#include "port/guest_io.h"
#include "port/port.h"
#include "port/replacement.h"
#include "sim/archives.h"
#include "sim/city.h"
#include "sim/employee.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/messages.h"
#include "sim/number_display.h"
#include "sim/portraits.h"
#include "sim/surface.h"
#include <string>

// Messages, faces of employees and rolling numbers.
namespace pc2::port {
using namespace guest;
namespace {
constexpr addr kMessageMoves = 0x54a960, kNumberDraws = 0x54bd00;       // called by the window system, which knows functions by their address
constexpr addr kMessagesVtable = 0x55cb40, kPortraitsVtable = 0x55cb44, kPortraitCounts = 0x58557c, kVsprintf = 0x54f084;
constexpr uint32_t u(int32_t v) { return uint32_t(v); }

struct MessageMoves final : sim::MessagePorts {
    uint32_t move_function() override { return kMessageMoves; }
} g_messages;
struct PortraitCounts final : sim::PortraitPorts {
    int32_t& count(int part) override { return ref<int32_t>(kPortraitCounts + uint32_t(part) * 4); }
} g_portraits;
struct NumberDraws final : sim::NumberPorts {
    uint32_t draw_function() override { return kNumberDraws; }
} g_numbers;

// (messages, statement, kind, value, value, building, title, format, ...)
void tell(Call& c, sim::Messages& m, bool stays) {
    char& at = scratch<char>();
    call(kVsprintf, {to_guest(&at), c.args[7], to_guest(&c.args[8])});
    const std::string words = &at;
    c.r.eax = uint32_t(m.tell(int32_t(c.args[1]), sim::MessageKind(c.args[2]), int32_t(c.args[3]), int32_t(c.args[4]), ptr<sim::Building>(c.args[5]), stays,
        ptr<char>(c.args[6]), words.c_str()));
}
template <class T> T& self(Call& c) { return ref<T>(c.r.ecx); }
template <class T> void deleting(Call& c) {
    self<T>(c).destroy();
    if (c.args[0] & 1) sim::host().release(&self<T>(c));
    c.r.eax = c.r.ecx;
}
sim::Portraits& portraits() { return ref<sim::Portraits>(ref<addr>(0x57c5ec)); }
constexpr Replacement kFunctions[] = {
    {0x540000, "move in open file", {0x8b, 0x4c, 0x24, 0x0c, 0x8b}, [](Call& c) {
        ref<sim::OpenFile>(c.args[1]).seek(int32_t(c.args[0]), sim::OpenFile::From(c.args[2]));
    }, 12, true},
    // The original formats the finished text once more, so a name with a percent sign spoils it. Here the user reads what he typed.
    {0x48bf90, "tell in the game", {0x8b, 0x4c, 0x24, 0x20, 0x81}, [](Call& c) { tell(c, ref<sim::Game>(c.args[0]).messages(), false); }, 0, true},
    {0x54a880, "create messages", {0x56, 0x8b, 0xf1, 0x6a, 0x00}, [](Call& c) {
        ref<addr>(c.r.ecx) = kMessagesVtable;
        self<sim::Messages>(c).create();
        c.r.eax = c.r.ecx;
    }, 0, true},
    {0x54a8c0, "delete messages",  {0x56, 0x8b, 0xf1, 0xe8, 0x18}, [](Call& c) { deleting<sim::Messages>(c); }, 4, true},
    native<&sim::Messages::destroy>(0x54a8e0, "destroy messages", {0x6a, 0xff, 0x68, 0xbb, 0xb8}),
    {0x54a960, "move message", {0x8b, 0x44, 0x24, 0x0c, 0x8b}, [](Call& c) {
        auto& m = ref<sim::Message>(c.args[2]);
        m.owner->move(c.args[0], c.args[1], m);
    }, 0, true},
    {0x54a980, "tell",          {0x8b, 0x4c, 0x24, 0x20, 0x81}, [](Call& c) { tell(c, ref<sim::Messages>(c.args[0]), false); }, 0, true},
    {0x54aa10, "tell for long", {0x8b, 0x4c, 0x24, 0x20, 0x81}, [](Call& c) { tell(c, ref<sim::Messages>(c.args[0]), true); }, 0, true},
    {0x54aaa0, "add message", {0x51, 0x8b, 0x44, 0x24, 0x0c}, [](Call& c) {
        const uint32_t* const a = c.args;
        c.r.eax = u(self<sim::Messages>(c).add(int32_t(a[0]), sim::MessageKind(a[1]), int32_t(a[2]), int32_t(a[3]), ptr<sim::Building>(a[4]), a[5],
        ptr<char>(a[6]), ptr<char>(a[7])));
    }, 32, true},
    native<&sim::Messages::move>(0x54ac40, "move message to its place", {0x83, 0xec, 0x08, 0x53, 0x56}),
    {0x54acc0, "remove message", {0x51, 0x8b, 0x44, 0x24, 0x08}, [](Call& c) {
        c.r.eax = self<sim::Messages>(c).remove(int32_t(c.args[0]), c.args[1]);
    }, 8, true},
    native<&sim::Messages::clear>       (0x54ad80, "clear messages",   {0x55, 0x56, 0x57, 0x8b, 0xe9}),
    native<&sim::Messages::show>        (0x54adc0, "show messages",    {0x56, 0x8b, 0xf1, 0x8b, 0x46}),
    native<&sim::Messages::mark_as_read>(0x54ae60, "message was read", {0x8b, 0x44, 0x24, 0x04, 0x56}),
    {0x54afb0, "hide messages", {0x8b, 0x44, 0x24, 0x04, 0x53}, [](Call& c) { self<sim::Messages>(c).hide(c.args[0]); }, 4, true},
    native<&sim::Messages::with_element>(0x54b110, "message with element", {0x53, 0x8b, 0x59, 0x18, 0x55}),
    {0x54b1b0, "save messages", {0x83, 0xec, 0x08, 0x53, 0x8b}, [](Call& c) { FileWriter w(c.args[0]); self<sim::Messages>(c).save(w); }, 4, true},
    {0x54b230, "load messages", {0x83, 0xec, 0x0c, 0x53, 0x55}, [](Call& c) { FileReader r(c.args[0]); self<sim::Messages>(c).load(r); }, 4, true},
    native<&sim::Messages::set_tag>(0x54b2c0, "set tag of message", {0x8b, 0x44, 0x24, 0x04, 0x6a}),
    {0x54b2e0, "message with tag", {0x53, 0x55, 0x8b, 0x69, 0x18}, [](Call& c) {
        c.r.eax = to_guest(self<sim::Messages>(c).with_tag(int32_t(c.args[0])));
    }, 4, true},
    {0x54b320, "message with tag about building", {0xa1, 0x70, 0xc6, 0x57, 0x00}, [](Call& c) {
        c.r.eax = to_guest(self<sim::Messages>(c).with_tag(int32_t(c.args[0]), ptr<sim::Building>(c.args[1])));
    }, 8, true},
    {0x54b460, "load portraits", {0x6a, 0xff, 0x68, 0x31, 0xb9}, [](Call& c) {
        create_portraits(self<sim::Portraits>(c), ref<sim::Surface>(c.args[0]), ref<sim::Archives>(c.args[1]));
        c.r.eax = c.r.ecx;
    }, 8, true},
    {0x54b620, "delete portraits",                {0x56, 0x8b, 0xf1, 0xe8, 0x18}, [](Call& c) { deleting<sim::Portraits>(c); }, 4, true},
    native<&sim::Portraits::destroy>(0x54b640, "destroy portraits", {0x6a, 0xff, 0x68, 0xa1, 0xb9}),
    {0x54b770, "draw portrait", {0x8b, 0x44, 0x24, 0x08, 0x53}, [](Call& c) {
        const auto* const a = reinterpret_cast<const int32_t*>(c.args);
        self<sim::Portraits>(c).draw(ref<sim::Surface>(c.args[0]), a[1], {a[4], a[3], a[5], a[2]});
    }, 24, true},
    {0x54b970, "show portrait", {0x64, 0xa1, 0x00, 0x00, 0x00}, [](Call& c) {
        const auto* const a = reinterpret_cast<const int32_t*>(c.args);
        c.r.eax = portraits().show(c.args[0], a[1], a[2], {a[5], a[4], a[6], a[3]});
    }, 28, true},
    {0x54bb00, "show face of employee", {0x8b, 0x44, 0x24, 0x0c, 0x53}, [](Call& c) {
        c.r.eax = portraits().show(c.args[0], int32_t(c.args[1]), ref<sim::Employee>(c.args[2]));
    }, 12, true},
    {0x54bb30, "create number display", {0x81, 0xec, 0x04, 0x01, 0x00}, [](Call& c) {
        self<sim::NumberDisplay>(c).create(c.args[0], ptr<char>(c.args[1]), ptr<char>(c.args[2]));
        c.r.eax = c.r.ecx;
    }, 12, true},
    native<&sim::NumberDisplay::destroy>(0x54bc90, "destroy number display", {0x53, 0x56, 0x57, 0x8b, 0xf9}),
    native<&sim::NumberDisplay::open>   (0x54bcc0, "show number display",    {0x8b, 0x44, 0x24, 0x08, 0x56}),
    native<&sim::NumberDisplay::close>  (0x54bcf0, "hide number display",    {0x33, 0xc0, 0x89, 0x81, 0xa8}),
    {0x54bd00, "draw number of canvas", {0x8b, 0x44, 0x24, 0x04, 0x8b}, [](Call& c) { c.r.eax = ref<sim::NumberDisplay>(c.args[1]).draw(c.args[0]); }, 0, true},
    native<&sim::NumberDisplay::draw>(0x54bd10, "draw number", {0x83, 0xec, 0x0c, 0x53, 0x55}),
    {0x54bf50, "show rounded number", {0x8b, 0x44, 0x24, 0x0c, 0x56}, [](Call& c) {
        double v;
        std::memcpy(&v, &c.args[0], sizeof v);
        self<sim::NumberDisplay>(c).set(int64_t(v), c.args[2]);
    }, 12, true},
    {0x54bf70, "show number", {0x81, 0xec, 0xac, 0x00, 0x00}, [](Call& c) {
        self<sim::NumberDisplay>(c).set(int64_t(uint64_t(c.args[1]) << 32 | c.args[0]), c.args[2]);
    }, 12, true},
};
} // namespace

void create_portraits(sim::Portraits& p, sim::Surface& screen, sim::Archives& archives) {
    p.vtable() = kPortraitsVtable;
    p.create(screen, archives);
}
void draw_building_site(uint32_t picture, uint32_t surface) { game::draw_building_site(picture, surface, 0); }
std::span<const Replacement> screen_part_functions() { return kFunctions; }
void connect_screen_parts() {
    sim::set_message_ports(g_messages);
    sim::set_portrait_ports(g_portraits);
    sim::set_number_ports(g_numbers);
}
void install_screen_parts() {
    connect_screen_parts();
    install(kFunctions);
}
} // namespace pc2::port
