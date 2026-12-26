#pragma once
// The window: presents the newest guest picture, translates input, and runs requests from guest threads that need
// the main thread. Presentation never blocks the guest.
#include <atomic>
#include <chrono>
#include <filesystem>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "app/frame_store.h"
#include "app/overlay.h"
#include "core/config.h"
#include "core/paths.h"
#include "renderer/canvas.h"
#include "win32/host.h"

union SDL_Event;
struct SDL_Cursor;
struct SDL_Gamepad;

namespace pc2::mirror { class Player; }
#include "app/layout.h"
#include "mirror/mirror.h"
namespace pc2::formats { struct Image; }
namespace pc2::app {
struct FrameStats { // milliseconds between presents
    std::vector<float> intervals;
    uint64_t presents = 0, content = 0;
    double seconds = 0;
};

class Display final : public win32::Host {
public:
    Display(const Settings&, const Paths&);
    ~Display() override;
    bool open(std::string& error);
    void close();                                     // main thread: window and GPU objects; other threads may still call in
    void set_backdrop(const std::filesystem::path& png); // shown behind screens that do not fill the window; decoded in the background
    // Returns when the game has exited. While `uncapped` is set every iteration presents, for benchmarks.
    void run(const std::function<bool()>& keep_going, bool uncapped = false);
    bool save_window(const std::filesystem::path&);   // any thread; waits for the main thread
    void wake();                                      // any thread; a new picture is ready
    void on_main(std::function<void()>);              // any thread; runs soon, does not wait
    void show_remark(std::string);                    // any thread; a rival says something, for some seconds
    void set_overlay_lines(std::function<std::vector<std::string>()> f) { more_lines_ = std::move(f); } // before run()
    int window_width() const { return win_w_; }
    int window_height() const { return win_h_; }
    FrameStore& frames() { return frames_; }
    FrameStats take_stats();
    std::string renderer_name() const;
    Canvas* canvas() { return canvas_.get(); }

    // win32::Host, on guest threads
    void present(const win32::Frame&) override;
    void set_cursor(uint32_t) override;
    void warp_mouse(int x, int y) override;
    int message_box(std::string_view text, std::string_view caption, uint32_t flags) override;

private:
    Layout layout() const;
    void draw();
    bool create_canvas(std::string& error);
    void release_canvas();                            // everything that lives on the GPU
    void fit_player();                                // mirror detail that suits the window
    void handle(const SDL_Event&);
    void pointer(double window_x, double window_y);   // physical pixels
    void move_guest(double x, double y);
    void button(win32::Button, bool down);
    void pad_update(double dt);
    void update_scroll();
    void set_fullscreen(bool);

    Settings settings_;
    Paths paths_;
    SDL_Window* window_ = nullptr;
    std::unique_ptr<Canvas> canvas_;
    std::unique_ptr<mirror::Player> player_;
    mirror::Player::Menu menu_;                       // of the picture on screen
    bool wide_menu_ = false;
    TextureId backdrop_ = 0;
    std::shared_ptr<const formats::Image> backdrop_image_; // null until decoded
    LayerId layer_ = 0;
    Picture picture_;
    FrameStore frames_;
    Overlay overlay_{400, 240}, remark_box_{400, 75};
    std::string remark_;
    std::chrono::steady_clock::time_point remark_ends_{};
    std::function<std::vector<std::string>()> more_lines_;
    FrameStats stats_;
    int win_w_ = 0, win_h_ = 0;
    bool focused_ = true, visible_ = true, dirty_ = true, overlay_on_ = false;
    double guest_x_ = 400, guest_y_ = 300;            // may be fractional while scrolling
    double pointer_px_ = 0, pointer_py_ = 0;          // last real position, physical pixels
    bool pointer_inside_ = false;
    bool relative_ = false;
    std::atomic<uint32_t> cursor_{0x7f00};
    SDL_Cursor* arrow_ = nullptr; SDL_Cursor* wait_ = nullptr;
    SDL_Gamepad* pad_ = nullptr;
    uint32_t wake_event_ = 0;
    std::atomic<bool> wake_pending_{false};
    std::mutex tasks_mutex_;
    std::vector<std::function<void()>> tasks_;
    std::jthread backdrop_loader_;                    // last: ends before anything it uses
};
} // namespace pc2::app
