// The player's stored choices, and the boxes that lie over everything else.
#include "port/guest_io.h"
#include "port/port.h"
#include "port/preferences.h"
#include "port/windows.h"
#include "sim/boxes.h"
#include "sim/gui_menu.h"
#include "sim/host.h"
#include "sim/preferences.h"
#include "sim/sound.h"

namespace pc2::port {
using namespace guest;
namespace {
constexpr addr kPreferences = 0x57b8a8, kSoundOptions = 0x575090, kPortraitPictures = 0x58557c, kMenu = 0x57c5e0, kBox = 0x57c5f4, kNoteWasRead = 0x57de70, kFormat = 0x54f084;

// The game's part of the registry, through the original's class for it.
class RegistryKey {
public:
    RegistryKey() {
        constexpr uint32_t kLocalMachine = 0x80000002, kPath = 0x563c5c;
        ref<uint32_t>(at()) = 0;
        is_open_ = thiscall(0x4031b0, at(), {kLocalMachine, kPath}) != 0;
    }
    ~RegistryKey() { thiscall(0x4032e0, at()); }
    RegistryKey(const RegistryKey&) = delete;
    explicit operator bool() const { return is_open_; }
    // On the game's heap; 0: there is no such value.
    addr read(const char* name, uint32_t& bytes) const {
        const addr value = thiscall(0x403200, at(), {name_at(name), memory_.at(4)});
        bytes = ref<uint32_t>(memory_.at(4));
        return value;
    }
    void write(const char* name, addr from, uint32_t bytes) const { thiscall(0x4032a0, at(), {name_at(name), from, bytes}); }
private:
    static constexpr uint32_t kNameBytes = 32;
    addr at() const { return memory_.at(); }
    addr name_at(const char* name) const { return to_guest(std::strncpy(ptr<char>(memory_.at(8)), name, kNameBytes)); }
    StackMemory memory_{8 + kNameBytes};
    bool is_open_;
};

struct Stored final : sim::PreferencesPorts {
    bool read_value(const char* name, void* to, uint32_t bytes) override {
        const RegistryKey key;
        uint32_t stored = 0;
        const addr value = key ? key.read(name, stored) : 0;
        if (!value) return false;
        std::memcpy(to, ptr(value), std::min(stored, bytes));
        sim::host().release(ptr(value));                // the original forgets this
        return true;
    }
    void store_value(const char* name, const void* from, uint32_t bytes) override { if (const RegistryKey key; key) key.write(name, to_guest(from), bytes); }
    sim::SoundOptions& sound_options() override { return ref<sim::SoundOptions>(kSoundOptions); }
    int32_t portrait_pictures(int32_t part) override { return ref<int32_t>(kPortraitPictures + uint32_t(part) * 4); }
} g_preferences;
struct Boxes final : sim::BoxPorts {
    sim::gui::MenuSystem& menu() override { return ref<sim::gui::MenuSystem>(ref<addr>(kMenu)); }
    sim::gui::Window* open(sim::Window w, uint32_t& number) override { return ptr<sim::gui::Window>(build_window(w, number)); }
    sim::Ptr<sim::gui::Window>& box() override { return ref<sim::Ptr<sim::gui::Window>>(kBox); }
    int32_t& note_was_read() override { return ref<int32_t>(kNoteWasRead); }
} g_boxes;

sim::Preferences& preferences() { return ref<sim::Preferences>(kPreferences); }
void show_note(Call& c) {
    constexpr uint32_t kLongest = 4096;
    const StackMemory text(kLongest);
    call(kFormat, {text.at(), c.args[1], to_guest(c.args + 2)});
    sim::show_note(ptr<char>(c.args[0]), ptr<char>(text.at()));
}
constexpr Replacement kFunctions[] = {
    {0x406910, "show loading box", {0x6a, 0xff, 0x68, 0x3b, 0x7d}, [](Call& c) { sim::show_loading_box(c.args[0]); }, 0, true},
    {0x406a60, "hide loading box", {0x8b, 0x0d, 0xe0, 0xc5, 0x57}, [](Call&) { sim::hide_loading_box(); }, 0, true},
    {0x406a90, "read preferences", {0x57, 0xb9, 0x59, 0x00, 0x00}, [](Call&) { preferences().read(); }, 0, true},
    {0x406cd0, "store preferences", {0x6a, 0xff, 0x68, 0x78, 0x7d}, [](Call&) { preferences().store(); }, 0, true},
    {0x406d70, "show note", {0xb8, 0x04, 0x10, 0x00, 0x00}, show_note, 0, true},
};
} // namespace
std::span<const Replacement> preferences_functions() { return kFunctions; }
void connect_preferences() {
    sim::set_preferences_ports(g_preferences);
    sim::set_box_ports(g_boxes);
}
void install_preferences() { install(kFunctions); }
} // namespace pc2::port
