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
#include "app/frame_clock.h"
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
 struct DisplayPointer {
     double guest_x = 400, guest_y = 300; // may be fractional while scrolling
     double px = 0, py = 0;              // physical pixels, for edge scrolling
     bool inside = false, relative = false;
 
     void move_guest(const Layout&, double x, double y);
     // No event: the same window position under a new layout or pixel density.
     bool remap(const Layout&, float density, const SDL_Event* event = nullptr);
 private:
     float window_x = 0, window_y = 0;
 };
 
 struct FrameStats {
    // What a present showed that the one before did not. Repeat: nothing, or something of the window itself.
    enum class New : uint8_t { Town, Windows, Repeat };
    std::vector<float> intervals;                     // milliseconds between presents
    std::vector<New> what;                            // of the same presents
    uint64_t presents = 0, content = 0;
    double seconds = 0, draw_ms = 0, waited_ms = 0, gpu_ms = 0; // all but the first are sums; draw_ms contains the wait for the screen
    std::vector<float> delays;                        // ms from a move of the mouse to the present of the first town drawn after it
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
    FrameStats take_stats();                          // main thread
    // Another thread, for scripts: the presents of that time in one line. moves: with small moves of the mouse meanwhile.
    std::string measure(std::chrono::milliseconds, bool moves);
    void push_pointer(int window_x, int window_y);    // any thread, for scripts: as if the mouse was there
    std::string renderer_name() const;
    Canvas* canvas() { return canvas_.get(); }

    // win32::Host, on guest threads
    void present(const win32::Frame&) override;
    void set_cursor(uint32_t) override;
    void warp_mouse(int x, int y) override;
    int message_box(std::string_view text, std::string_view caption, uint32_t flags) override;

private:
    Layout layout() const;
    void draw();                                      // the newest picture
    void show();                                      // the one that was taken
    void take_picture(int64_t newest_town = INT64_MAX);
    void take_what_is_due();                          // for the next turn of the clock; the rest waits
    bool take_turn();                                 // in the new look: asks the game and shows what is due. false: nothing was shown
    std::chrono::steady_clock::time_point next_wake(std::chrono::steady_clock::time_point now) const;
    void choose_rate();
    void set_visible(bool);
    void nudge();                                     // any thread: the main thread looks what there is to do
    bool create_canvas(std::string& error);
    void release_canvas();                            // everything that lives on the GPU
    bool fit_player();                                // mirror detail that suits the window; true: a new player
    void handle(const SDL_Event&);
     void remap_pointer(float density, const SDL_Event* event = nullptr);
    void button(win32::Button, bool down);
    void pad_update(double dt);
    void update_scroll();
    void set_fullscreen(bool);

    Settings settings_;
    Paths paths_;
    SDL_Window* window_ = nullptr;
    std::unique_ptr<Canvas> canvas_;
    std::unique_ptr<mirror::Player> player_;
    FrameClock clock_;                                // for the pictures of the player
    LayerId shown_ = 0;                               // the player's picture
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
    FrameStats::New new_ = FrameStats::New::Repeat;   // since the last present
    int64_t new_town_ = 0, mouse_moved_ = 0;          // steady clock, ns: the town in it was begun; first move that no town has shown yet
    bool fresh_ = false;                              // picture_ has other pixels since then
    int win_w_ = 0, win_h_ = 0;
    bool focused_ = true, visible_ = true, dirty_ = true, overlay_on_ = false;
     DisplayPointer pointer_;
    std::atomic<uint32_t> cursor_{0x7f00};
    SDL_Cursor* arrow_ = nullptr; SDL_Cursor* wait_ = nullptr;
    SDL_Gamepad* pad_ = nullptr;
    uint32_t wake_event_ = 0;
    std::atomic<bool> wake_pending_{false}, picture_waits_{false}, player_shows_{false};
    std::mutex tasks_mutex_;
    std::vector<std::function<void()>> tasks_;
    std::jthread backdrop_loader_;                    // last: ends before anything it uses
};
} // namespace pc2::app
