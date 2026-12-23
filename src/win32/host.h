#pragma once
// Boundary between the guest's Windows API (guest threads) and the application (main thread).
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace pc2::win32 {
struct Frame { const uint16_t* pixels; int width, height, pitch /* pixels */; };

// Implemented by the application. Called on guest threads; implementations copy what they keep and return quickly.
class Host {
public:
    virtual ~Host() = default;
    virtual void present(const Frame&) = 0;                   // the primary surface changed
    virtual void set_cursor(uint32_t cursor) = 0;             // 0 = hidden, 0x7f00 arrow, 0x7f02 hourglass
    virtual void warp_mouse(int x, int y) = 0;                // game coordinates
    virtual int message_box(std::string_view text, std::string_view caption, uint32_t flags) = 0; // blocks; UTF-8
};

struct Options {
    std::filesystem::path game_dir;    // read-only original data
    std::filesystem::path overlay_dir; // everything the game writes; shadows game_dir
    std::filesystem::path registry_file;
    int screen_width = 800, screen_height = 600;
    int master_volume = 100, music_volume = 100, effects_volume = 100;
    std::string audio_device;
};

void install(const Options&, Host&);   // registers every export; call before loading the executable
void shutdown();                       // stops audio and flushes the registry
void set_volumes(int master, int music, int effects);
void set_audio_paused(bool);

// Input from the application, in game coordinates. Safe from any thread.
enum class Button { Left, Right, Middle };
void post_mouse_move(int x, int y);
void post_mouse_button(Button, bool down, int x, int y);
void post_mouse_wheel(int delta, int x, int y);              // 120 per notch
void post_key(uint32_t vk, uint32_t scancode, bool extended, bool down, bool repeat);
void post_text(std::string_view utf8);
void post_control_char(uint32_t c);                          // Ctrl+letter, 1..26
void post_focus(bool focused);
void post_close();
bool window_ready();
bool key_down(uint32_t vk);

// Text conversion between the game's code page 1252 and UTF-8.
std::string to_utf8(std::string_view cp1252);
std::string to_cp1252(std::string_view utf8);                // unmappable characters are dropped

// Guest path ("Save\\Games\\x", "C:\\PizzaConnection2\\...") to a host path; empty when outside the game drive.
std::filesystem::path host_path(std::string_view guest_path, bool for_write);
} // namespace pc2::win32
