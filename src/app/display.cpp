#include "app/display.h"
#include "app/keys.h"
#include "app/script.h"
#include "core/log.h"
#include "formats/png.h"
#include "game/game.h"
#include "game/internal.h"
#include "mirror/art.h"
#include "mirror/mirror.h"
#include "runtime/guest.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <ctime>
#include <numeric>
#include <sys/resource.h>
#include <thread>
#include <utility>

namespace fs = std::filesystem;
namespace pc2::app {
using clock = std::chrono::steady_clock;
namespace {
constexpr std::chrono::seconds kRemarkTime{9};
constexpr int kHiddenPeriodMs = 83;     // nobody sees the town, but people only walk when it is drawn
} // namespace

Display::Display(const Settings& s, const Paths& p) : settings_(s), paths_(p), overlay_on_(s.overlay) {}
Display::~Display() { close(); }
void Display::close() {
    if (backdrop_loader_.joinable()) backdrop_loader_.join();
    release_canvas();
    if (pad_) SDL_CloseGamepad(pad_);
    SDL_DestroyCursor(arrow_); SDL_DestroyCursor(wait_);
    pad_ = nullptr; arrow_ = wait_ = nullptr;
}
void Display::release_canvas() {
    player_.reset();
    if (canvas_) {
        overlay_.release(*canvas_);
        remark_box_.release(*canvas_);
        if (backdrop_) canvas_->destroy_texture(backdrop_);
        if (layer_) canvas_->destroy_layer(layer_);
    }
    backdrop_ = 0; layer_ = 0; shown_ = 0;
    menu_ = {};
    canvas_.reset();
    if (window_) SDL_DestroyWindow(window_);
    window_ = nullptr;
}

bool Display::open(std::string& error) {
    SDL_SetHint(SDL_HINT_APP_ID, "pizza2-native");
    SDL_SetHint(SDL_HINT_APP_NAME, "Pizza Connection 2");
    SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
    if (!SDL_Init(SDL_INIT_VIDEO)) { error = std::string("no display: ") + SDL_GetError(); return false; }
    if (settings_.controller && !SDL_InitSubSystem(SDL_INIT_GAMEPAD)) log::warn(log::Cat::Input, "no controller support: {}", SDL_GetError());
    wake_event_ = SDL_RegisterEvents(1);
    arrow_ = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_DEFAULT);
    wait_ = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_WAIT);
    return create_canvas(error);
}
bool Display::create_canvas(std::string& error) {
    WindowRequest r;
    r.title = "Pizza Connection 2";
    r.mode = settings_.window_mode; r.display = settings_.display; r.vsync = settings_.vsync;
    r.w = settings_.width; r.h = settings_.height;
    if (r.w <= 0 || r.h <= 0) {
        // The largest whole multiple of the original size that leaves room for panels and decorations.
        SDL_Rect area{0, 0, 1280, 800};
        int n = 0;
        SDL_DisplayID* ids = SDL_GetDisplays(&n);
        if (n > 0) SDL_GetDisplayUsableBounds(ids[std::clamp(settings_.display, 0, n - 1)], &area);
        SDL_free(ids);
        const int k = std::max(1, std::min((area.w - 40) / 800, (area.h - 60) / 600));
        r.h = 600 * k;
        r.w = settings_.aspect == Aspect::Wide ? std::min(area.w - 40, r.h * 16 / 9) : 800 * k;
    }
    WindowCanvas wc = create_window_and_canvas(r, settings_.renderer);
    if (!wc.canvas) { error = wc.error; return false; }
    if (!wc.error.empty()) log::warn(log::Cat::Renderer, "{}", wc.error);
    window_ = wc.window;
    canvas_ = std::move(wc.canvas);
    SDL_SetWindowMinimumSize(window_, 400, 300);
    SDL_GetWindowSizeInPixels(window_, &win_w_, &win_h_);
    SDL_StartTextInput(window_);
    choose_rate();
    log::info(log::Cat::Renderer, "{} window {}x{} px", renderer_name(), win_w_, win_h_);
    return true;
}
void Display::set_backdrop(const fs::path& png) {
    backdrop_loader_ = std::jthread([this, png] {
        auto image = std::make_shared<formats::Image>();
        std::string error;
        if (!mirror::read_png(png, *image, error)) { log::warn(log::Cat::Resources, "{}: {}", png.string(), error); return; }
        on_main([this, image] { backdrop_image_ = image; dirty_ = true; });
    });
}
bool Display::fit_player() {
    if (settings_.art != Art::Enhanced) return false;
    const int k = std::clamp(int(std::ceil(std::min(win_w_ / 800.0, win_h_ / 600.0))), 1, 4); // smallest whole scale at least as fine as the window
    const bool wide = settings_.aspect == Aspect::Wide && int64_t(win_w_) * 600 > int64_t(win_h_) * 800;
     if (player_ && player_->requested_scale() == k && wide_menu_ == wide) return false;
    shown_ = 0;
    player_.reset(); // before the new one: they share the recorder
    player_ = std::make_unique<mirror::Player>(*canvas_, k, wide_menu_ = wide);
    return true;
}
void Display::choose_rate() {
    const SDL_DisplayMode* const mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window_));
    const double screen = mode && mode->refresh_rate > 0 ? mode->refresh_rate : FrameClock::kUsualRate;
    const int limit = focused_ ? settings_.fps_limit : settings_.background_fps;
    clock_.set_rate(limit <= 0 ? screen : settings_.vsync ? std::min<double>(limit, screen) : limit);
}
std::string Display::renderer_name() const { if (!canvas_) return "none"; const auto s = canvas_->stats(); return s.backend + " (" + s.device + ")"; }

// ---- guest side ----------------------------------------------------------------------------------------------
void Display::wake() {
    picture_waits_ = true;
    nudge();
}
void Display::nudge() {
    if (wake_pending_.exchange(true)) return;
    SDL_Event e{};
    e.type = wake_event_;
    SDL_PushEvent(&e);
}
void Display::present(const win32::Frame& f) { if (frames_.store(f.pixels, f.width, f.height, f.pitch, game::current_view()) && !player_shows_) wake(); }
void Display::set_cursor(uint32_t c) { cursor_ = c; on_main([this] {
    const uint32_t now = cursor_;
    if (!now) { SDL_HideCursor(); return; }
    SDL_SetCursor(now == 0x7f02 ? wait_ : arrow_);
    SDL_ShowCursor();
}); }
void Display::warp_mouse(int x, int y) {
    script_pointer_warped(x, y);
    on_main([this, x, y] {
         pointer_.guest_x = x; pointer_.guest_y = y;
         // While scrolling the pointer is locked; otherwise put the real one there too, where the system allows it.
         if (pointer_.relative) return;
        const Layout l = layout();
        const float density = SDL_GetWindowPixelDensity(window_);
        SDL_WarpMouseInWindow(window_, float(l.window_x(x + 0.5) / density), float(l.window_y(y + 0.5) / density));
    });
}
int Display::message_box(std::string_view text, std::string_view caption, uint32_t flags) {
    const auto answer = std::make_shared<std::promise<int>>(); // the caller may give up first when the game is told to exit
    auto result = answer->get_future();
    on_main([this, answer, t = std::string(text), c = std::string(caption), flags] {
        const uint32_t kind = flags & 0xf; // 1 OK/Cancel, 4 Yes/No
        const SDL_MessageBoxButtonData yes_no[] = {{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 7, "No"}, {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 6, "Yes"}};
        const SDL_MessageBoxButtonData ok_cancel[] = {{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 2, "Cancel"}, {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "OK"}};
        const SDL_MessageBoxButtonData ok[] = {{SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT | SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 1, "OK"}};
        SDL_MessageBoxData d{};
        d.flags = flags & 0x10 ? SDL_MESSAGEBOX_ERROR : SDL_MESSAGEBOX_INFORMATION;
        d.window = window_; d.title = c.c_str(); d.message = t.c_str();
        d.buttons = kind == 4 ? yes_no : kind == 1 ? ok_cancel : ok;
        d.numbuttons = kind == 4 || kind == 1 ? 2 : 1;
        int id = 1;
        if (!SDL_ShowMessageBox(&d, &id)) id = kind == 4 ? 7 : 1;
        answer->set_value(id);
    });
    while (result.wait_for(std::chrono::milliseconds(100)) != std::future_status::ready) if (guest::has_exited()) return 2;
    return result.get();
}
void Display::on_main(std::function<void()> f) { { std::lock_guard l(tasks_mutex_); tasks_.push_back(std::move(f)); } nudge(); }
void Display::show_remark(std::string text) { on_main([this, t = std::move(text)] { remark_ = t; remark_ends_ = clock::now() + kRemarkTime; dirty_ = true; }); }

// ---- presentation ----------------------------------------------------------------------------------------------
Layout Display::layout() const {
    const game::View& v = picture_.view; // that of the picture on screen, not of the scene the game prepares
    Layout l = Layout::fit(win_w_, win_h_, v.x, v.w, picture_.height ? picture_.height : 600, settings_.filter == Filter::Integer);
    if (menu_.split && !v.wide && l.x > 0) l.split_at(menu_.split, win_w_);
    return l;
}
void Display::take_picture(int64_t newest_town) {
    const game::View before = picture_.view;
    const int split = std::exchange(menu_, {}).split;
    shown_ = player_ ? player_->update(newest_town) : 0;
    using enum FrameStats::New;
    if (shown_) { // the game's own picture is not needed
        menu_ = player_->menu();
        picture_.view = player_->view();
        if (player_->new_town_began()) { new_ = Town; new_town_ = player_->new_town_began(); }
        else if (player_->has_new_picture() && new_ == Repeat) new_ = Windows;
    } else if (frames_.take(picture_)) {
        fresh_ = true;
        new_ = Windows;
    }
    player_shows_ = player_ && (shown_ || player_->starts());
     if (picture_.view != before || menu_.split != split) remap_pointer(SDL_GetWindowPixelDensity(window_));
}
void Display::draw() {
    if (canvas_ && canvas_->lost()) {
        log::warn(log::Cat::Renderer, "the graphics device was lost; starting it again");
        release_canvas();
        std::string error;
        if (!create_canvas(error)) {
            log::error(log::Cat::Renderer, "{}", error);
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Pizza Connection 2", ("The graphics device was lost and could not be started again.\n" + error).c_str(), nullptr);
            guest::request_exit(1);
        }
    }
    if (!canvas_ || win_w_ <= 0 || win_h_ <= 0) return;
    fit_player();
    take_picture();
    show();
}
void Display::show() {
    LayerId shown = shown_;
    const bool fresh = std::exchange(fresh_, false);
    if (new_ != FrameStats::New::Repeat) ++stats_.content;
    if (!shown && picture_.width && !(player_ && player_->starts())) {
        const bool created = !layer_;
        if (created) layer_ = canvas_->create_layer(picture_.width, picture_.height, 1);
         if (layer_ && (fresh || created)) canvas_->upload_layer(layer_, {0, 0, picture_.width, picture_.height}, picture_.pixels.data(), size_t(picture_.width) * 2, PixelFormat::RGB565, false);
        shown = layer_;
    }
    const Layout l = layout();
    std::vector<PresentQuad> quads;
    const bool backdrop_seen = backdrop_image_ && (l.x > 0 || l.y > 0) && !game::playing_film();
    if (backdrop_seen && !backdrop_) { // presenting reads no smaller levels
        backdrop_ = canvas_->create_texture(backdrop_image_->width, backdrop_image_->height, PixelFormat::RGBA8, false);
        canvas_->update_texture(backdrop_, {0, 0, backdrop_image_->width, backdrop_image_->height}, backdrop_image_->rgba.data(), size_t(backdrop_image_->width) * 4);
    } else if (!backdrop_seen && backdrop_) canvas_->destroy_texture(std::exchange(backdrop_, 0));
    if (backdrop_) { // cropped to fill, never stretched
        const int image_w = backdrop_image_->width, image_h = backdrop_image_->height;
        const double k = std::max(double(win_w_) / image_w, double(win_h_) / image_h);
        const float w = float(win_w_ / k), h = float(win_h_ / k);
        quads.push_back({0, backdrop_, {(float(image_w) - w) / 2, (float(image_h) - h) / 2, w, h}, {0, 0, float(win_w_), float(win_h_)}, Filter::Smooth, Blend::Opaque});
    }
    const auto place = [&](const mirror::Player::Backdrop& b, double left, Blend blend) {
        quads.push_back({0, b.texture, b.source, {float(left), float(l.y + b.dest.y * l.scale), float(b.dest.w * l.scale), float(b.dest.h * l.scale)}, Filter::Smooth, blend});
    };
    if (player_ && !picture_.view.wide) for (const auto& b : player_->backdrop()) place(b, l.x + b.dest.x * l.scale, Blend::Opaque);
    if (l.split) {
        for (const auto& b : menu_.scene) place(b, l.x + b.dest.x * l.scale, Blend::Opaque);
        if (menu_.live) quads.push_back({shown, 0, {0, 0, float(l.split), float(l.view_h)}, {float(l.x), float(l.y), float(l.split * l.scale), float(l.view_h * l.scale)}, settings_.filter, Blend::Opaque});
        const float w = float(l.view_w - l.split);
        quads.push_back({shown, 0, {float(l.split), 0, w, float(l.view_h)}, {float(l.column_x), float(l.y), float(w * l.scale), float(l.view_h * l.scale)}, settings_.filter, Blend::Opaque});
        for (const auto& b : menu_.overlay) place(b, l.column_x + (b.dest.x - l.split) * l.scale, Blend::Alpha);
    } else if (shown) quads.push_back({shown, 0, {float(l.view_x), 0, float(l.view_w), float(l.view_h)}, {float(l.x), float(l.y), float(l.view_w * l.scale), float(l.view_h * l.scale)}, settings_.filter, Blend::Opaque});
    if (overlay_on_) {
        const auto s = canvas_->stats();
        const auto& iv = stats_.intervals;
        float mean = 0;
        const size_t n = std::min<size_t>(iv.size(), 120);
        for (size_t i = iv.size() - n; i < iv.size(); ++i) mean += iv[i];
        mean = n ? mean / float(n) : 0;
        std::vector<std::string> lines{
            std::format("{} {}", s.backend, s.device),
            std::format("present {:.1f}/s  {:.2f} ms  gpu {:.2f} ms", mean > 0 ? 1000 / mean : 0, mean, s.gpu_ms),
            std::format("game pictures {}  changed {}", frames_.stored(), frames_.changed()),
            std::format("window {}x{}  view {}x{}  scale {:.3f}", win_w_, win_h_, l.view_w, l.view_h, l.scale),
             std::format("mouse {:.0f},{:.0f}  speed {}x", pointer_.guest_x, pointer_.guest_y, game::speed()),
            std::format("draws {}  upload {} KiB  textures {} MiB", s.draws, s.uploaded_bytes / 1024, s.texture_bytes >> 20)};
        if (player_) { const auto m = player_->stats(); lines.push_back(std::format("mirror x{} draws {} hd {} uploads {}", player_->scale(), m.draws, m.replaced, m.uploads)); }
        if (more_lines_) for (const auto& text : more_lines_()) for (auto& line : wrap(text, size_t(overlay_.width() / Overlay::kLetter - 1))) lines.push_back(std::move(line));
        overlay_.update(*canvas_, lines, iv);
        const double scale = std::max(1.0, std::round(win_h_ / 900.0));
        quads.push_back(overlay_.quad(8 * scale, 8 * scale, scale));
    }
    if (!remark_.empty()) {
        remark_box_.update(*canvas_, wrap(remark_, size_t(remark_box_.width() / Overlay::kLetter - 2)), {});
        // Over the map, which leaves 200 pixels at the right and 50 at the bottom to the panels.
        const double map = (l.view_w - 200) * l.scale, scale = std::max(1.0, std::floor(600 * l.scale / remark_box_.width()));
        quads.push_back(remark_box_.quad(l.x + (map - remark_box_.width() * scale) / 2, l.y + (l.view_h - 56) * l.scale - remark_box_.height() * scale, scale));
    }
    canvas_->present(quads);
    clock_.presented(clock::now(), std::chrono::nanoseconds(int64_t(canvas_->stats().waited_ms * 1e6)));
}
// Everything is prepared as soon as it is there, so that nothing but the present is left for the turn.
void Display::take_what_is_due() {
    const auto now = clock::now();
    const auto ns = [](clock::time_point t) { return int64_t(t.time_since_epoch().count()); };
    take_picture(clock_.town_lives(now) ? ns(clock_.newest_to_show()) : INT64_MAX);
    for (const mirror::Player::Town& t : player_->arrived()) {
        clock_.town_arrived(clock::time_point(clock::duration(t.began)), clock::time_point(clock::duration(t.ready)));
        clock_.town_took(std::chrono::nanoseconds(game::town_drawing_took));
    }
    if (new_ != FrameStats::New::Repeat || player_->starts_again()) dirty_ = true;
}
clock::time_point Display::next_wake(clock::time_point now) const {
    using namespace std::chrono_literals;
    clock::time_point wake = now + (pad_ ? 8ms : overlay_on_ ? 100ms : 250ms);
    if (!visible_) return wake;
    const bool town_lives = clock_.town_lives(now);
    if (town_lives) wake = std::min(wake, clock_.next_question());
    if (town_lives || dirty_ || player_->waits()) wake = std::min(wake, clock_.next_turn());
    return wake;
}
bool Display::take_turn() {
    if (!visible_) return false;
    if (picture_waits_.exchange(false)) take_what_is_due();
    const auto now = clock::now();
    const bool town_lives = clock_.town_lives(now);
    if (town_lives && now >= clock_.next_question() && clock_.ask(now)) game::ask_for_town();
    if (canvas_ && canvas_->lost()) { draw(); return true; }        // also when nothing is new: the window is black now
    if (now < clock_.next_turn() || !(town_lives || dirty_ || player_->waits())) return false;
    if (const bool other_player = fit_player(); other_player || player_->waits()) take_what_is_due(); // or what was too young for the turn before
    clock_.turn(now);
    if (new_ == FrameStats::New::Windows && clock_.windows_wait(now)) return false;
    if (!std::exchange(dirty_, false) || !canvas_ || win_w_ <= 0 || win_h_ <= 0) return false;
    show();
    return true;
}
void Display::set_visible(bool on) {
    if (std::exchange(visible_, on) == on || !player_) return;
    game::set_redraw_period(on ? game::kUsualPeriodMs : kHiddenPeriodMs);
    if (!on) clock_.rest();
}

// ---- input --------------------------------------------------------------------------------------------------------
 void DisplayPointer::move_guest(const Layout& l, double x, double y) {
     guest_x = std::clamp(x, double(l.view_x), double(l.view_x + l.view_w - 1));
     guest_y = std::clamp(y, 0.0, double(l.view_h - 1));
 }
 bool DisplayPointer::remap(const Layout& l, float density, const SDL_Event* e) {
     if (relative) return false;
     if (e) {
         switch (e->type) {
         case SDL_EVENT_MOUSE_MOTION: window_x = e->motion.x; window_y = e->motion.y; break;
         case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP: window_x = e->button.x; window_y = e->button.y; break;
         case SDL_EVENT_MOUSE_WHEEL: window_x = e->wheel.mouse_x; window_y = e->wheel.mouse_y; break;
         default: return false;
         }
         inside = true;
     }
     if (!inside || l.scale <= 0) return false;
     px = window_x * density;
     py = window_y * density;
     const double old_x = guest_x, old_y = guest_y;
     move_guest(l, std::floor(l.guest_x(px)), std::floor(l.guest_y(py)));
     return (e && e->type != SDL_EVENT_MOUSE_WHEEL) || guest_x != old_x || guest_y != old_y;
 }
 void Display::remap_pointer(float density, const SDL_Event* e) {
     if (pointer_.remap(layout(), density, e)) win32::post_mouse_move(int(pointer_.guest_x), int(pointer_.guest_y));
 }
 void Display::button(win32::Button b, bool down) {
     log::debug(log::Cat::Input, "button {} {} at {:.1f},{:.1f}", int(b), down ? "down" : "up", pointer_.guest_x, pointer_.guest_y);
     win32::post_mouse_button(b, down, int(pointer_.guest_x), int(pointer_.guest_y));
     if (b == win32::Button::Right) { // the original recentres the pointer on every move while the map is dragged
         pointer_.relative = down;
        SDL_SetWindowRelativeMouseMode(window_, down);
    }
}
void Display::update_scroll() {
    float x = 0, y = 0;
     if (settings_.edge_scroll && focused_ && !pointer_.relative && pointer_.inside) {
        const Layout l = layout();
        // In a window the outermost pixels of the picture count, on a full screen those of the screen.
        const double left = l.x > 0 ? l.x : 0, top = l.y > 0 ? l.y : 0, right = std::min<double>(win_w_, l.x + l.view_w * l.scale), bottom = std::min<double>(win_h_, l.y + l.view_h * l.scale);
        const double margin = std::max(1.0, l.scale);
         x = pointer_.px <= left + margin ? -1.f : pointer_.px >= right - margin ? 1.f : 0.f;
         y = pointer_.py <= top + margin ? -1.f : pointer_.py >= bottom - margin ? 1.f : 0.f;
    }
    if (pad_) {
        const auto axis = [&](SDL_GamepadAxis a) { const float v = SDL_GetGamepadAxis(pad_, a) / 32767.f; return std::abs(v) < 0.2f ? 0.f : v; };
        if (const float ax = axis(SDL_GAMEPAD_AXIS_RIGHTX), ay = axis(SDL_GAMEPAD_AXIS_RIGHTY); ax || ay) { x = ax; y = ay; }
    }
    game::set_scroll(x, y);
}
void Display::set_fullscreen(bool on) {
    if (on && settings_.window_mode != WindowMode::Fullscreen) SDL_SetWindowFullscreenMode(window_, nullptr);
    SDL_SetWindowFullscreen(window_, on);
}
void Display::pad_update(double dt) {
    if (!pad_) return;
    const auto axis = [&](SDL_GamepadAxis a) { const double v = SDL_GetGamepadAxis(pad_, a) / 32767.0; const double m = std::abs(v); return m < 0.15 ? 0 : std::copysign(std::pow((m - 0.15) / 0.85, 1.8), v); };
    const double x = axis(SDL_GAMEPAD_AXIS_LEFTX), y = axis(SDL_GAMEPAD_AXIS_LEFTY);
    if (x || y) {
        const double speed = 700 * settings_.mouse_sensitivity * dt;
         const Layout l = layout();
         pointer_.move_guest(l, pointer_.guest_x + x * speed, pointer_.guest_y + y * speed);
         win32::post_mouse_move(int(pointer_.guest_x), int(pointer_.guest_y));
         const float density = SDL_GetWindowPixelDensity(window_);
         if (!pointer_.relative) SDL_WarpMouseInWindow(window_, float(l.window_x(pointer_.guest_x) / density), float(l.window_y(pointer_.guest_y) / density));
    }
}
void Display::handle(const SDL_Event& e) {
    const float density = SDL_GetWindowPixelDensity(window_);
    switch (e.type) {
    case SDL_EVENT_QUIT: case SDL_EVENT_WINDOW_CLOSE_REQUESTED: win32::post_close(); break;
     case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
         SDL_GetWindowSizeInPixels(window_, &win_w_, &win_h_);
         if (canvas_ && e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) canvas_->resize();
         remap_pointer(density);
         dirty_ = true;
         break;
    case SDL_EVENT_WINDOW_DISPLAY_CHANGED: case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED: choose_rate(); break;
    case SDL_EVENT_WINDOW_EXPOSED: case SDL_EVENT_WINDOW_RESTORED: case SDL_EVENT_WINDOW_SHOWN: set_visible(true); dirty_ = true; break;
    case SDL_EVENT_WINDOW_MINIMIZED: case SDL_EVENT_WINDOW_OCCLUDED: case SDL_EVENT_WINDOW_HIDDEN:
        set_visible(false); // the player stays with its textures and is given no more than a few frames to catch up with
        break;
     case SDL_EVENT_WINDOW_MOUSE_LEAVE: pointer_.inside = false; break;
    case SDL_EVENT_WINDOW_FOCUS_GAINED: focused_ = true; choose_rate(); win32::post_focus(true); dirty_ = true; break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        focused_ = false;
        choose_rate();
         if (pointer_.relative) button(win32::Button::Right, false);
        win32::post_focus(false);
        break;
    case SDL_EVENT_MOUSE_MOTION:
        if (!mouse_moved_) mouse_moved_ = clock::now().time_since_epoch().count();
         if (pointer_.relative) {
             const double scale = layout().scale;
             if (scale <= 0) break;
             const double k = density / scale * settings_.mouse_sensitivity;
             pointer_.guest_x += e.motion.xrel * k; pointer_.guest_y += e.motion.yrel * k;
             win32::post_mouse_move(int(pointer_.guest_x), int(pointer_.guest_y));
         } else remap_pointer(density, &e);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP: {
         remap_pointer(density, &e);
        const bool down = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        if (e.button.button == SDL_BUTTON_LEFT) button(win32::Button::Left, down);
        else if (e.button.button == SDL_BUTTON_RIGHT) button(win32::Button::Right, down);
        break;
    }
     case SDL_EVENT_MOUSE_WHEEL: {
         remap_pointer(density, &e);
         static float rest = 0; // high-resolution wheels report fractions of a notch
         rest += e.wheel.y;
         for (; rest >= 1; rest -= 1) win32::post_mouse_wheel(120, int(pointer_.guest_x), int(pointer_.guest_y));
         for (; rest <= -1; rest += 1) win32::post_mouse_wheel(-120, int(pointer_.guest_x), int(pointer_.guest_y));
        break;
    }
    case SDL_EVENT_KEY_DOWN: case SDL_EVENT_KEY_UP: {
        const bool down = e.type == SDL_EVENT_KEY_DOWN;
        if (down && !e.key.repeat) {
            const bool alt = e.key.mod & SDL_KMOD_LALT;
            if (e.key.scancode == SDL_SCANCODE_F11 || (alt && e.key.scancode == SDL_SCANCODE_RETURN)) { set_fullscreen(!(SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN)); break; }
            if (e.key.scancode == SDL_SCANCODE_F10) { overlay_on_ = !overlay_on_; dirty_ = true; break; }
            if (e.key.scancode == SDL_SCANCODE_F6) { game::request_quick_save(); break; }
            if (e.key.scancode == SDL_SCANCODE_F8) { game::request_quick_load(); break; }
            if (e.key.scancode == SDL_SCANCODE_F12) {
                char name[64];
                const time_t t = time(nullptr);
                tm v; localtime_r(&t, &v);
                std::strftime(name, sizeof name, "pizza2-%Y%m%d-%H%M%S.png", &v);
                if (!canvas_) break;
                int w, h;
                const auto px = canvas_->read_window(w, h);
                formats::Image image{w, h, px};
                std::string err;
                std::error_code ec;
                fs::create_directories(paths_.data / "screenshots", ec);
                if (!px.empty() && formats::write_png(paths_.data / "screenshots" / name, image, err)) log::info(log::Cat::App, "saved screenshot {}", name);
                else log::warn(log::Cat::App, "screenshot not saved: {}", err);
                break;
            }
        }
        const auto k = from_scancode(e.key.scancode);
        if (!k) break;
        win32::post_key(k->vk, k->scan, k->extended, down, e.key.repeat);
        // Ctrl+letter arrives as a control character in Windows; SDL sends no text for it.
        if (down && e.key.mod & SDL_KMOD_CTRL && !(e.key.mod & SDL_KMOD_ALT) && k->vk >= 'A' && k->vk <= 'Z') win32::post_control_char(k->vk - 'A' + 1);
        break;
    }
    case SDL_EVENT_TEXT_INPUT: win32::post_text(e.text.text); break;
    case SDL_EVENT_GAMEPAD_ADDED: if (!pad_ && settings_.controller) pad_ = SDL_OpenGamepad(e.gdevice.which); break;
    case SDL_EVENT_GAMEPAD_REMOVED: if (pad_ && SDL_GetGamepadID(pad_) == e.gdevice.which) { SDL_CloseGamepad(pad_); pad_ = nullptr; } break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN: case SDL_EVENT_GAMEPAD_BUTTON_UP: {
        const bool down = e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
        const auto key = [&](uint32_t vk, uint32_t scan, bool ext) { win32::post_key(vk, scan, ext, down, false); };
        switch (e.gbutton.button) {
        case SDL_GAMEPAD_BUTTON_SOUTH: button(win32::Button::Left, down); break;
        case SDL_GAMEPAD_BUTTON_EAST: case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: button(win32::Button::Right, down); break;
        case SDL_GAMEPAD_BUTTON_START: key(0x13, 0x45, false); break;   // pause dialog
        case SDL_GAMEPAD_BUTTON_BACK: key(27, 1, false); break;
        case SDL_GAMEPAD_BUTTON_DPAD_UP: key(0x26, 0x48, true); break;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: key(0x28, 0x50, true); break;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: key(0x25, 0x4b, true); break;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: key(0x27, 0x4d, true); break;
         case SDL_GAMEPAD_BUTTON_WEST: if (down) win32::post_mouse_wheel(120, int(pointer_.guest_x), int(pointer_.guest_y)); break;
         case SDL_GAMEPAD_BUTTON_NORTH: if (down) win32::post_mouse_wheel(-120, int(pointer_.guest_x), int(pointer_.guest_y)); break;
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: if (down) { if (SDL_ScreenKeyboardShown(window_)) SDL_StopTextInput(window_); else SDL_StartTextInput(window_); } break;
        default: break;
        }
        break;
    }
    default: break;
    }
}

void Display::run(const std::function<bool()>& keep_going, bool uncapped) {
    auto last = clock::now(), last_pad = last;
    const auto begin = last;
    while (keep_going()) {
        const auto now = clock::now();
        if (pad_) { pad_update(std::min(std::chrono::duration<double>(now - last_pad).count(), 0.1)); }
        last_pad = now;
        const bool by_turns = player_ && !uncapped;     // the old look shows a picture as soon as the game has one
        const int limit = !focused_ ? settings_.background_fps : settings_.fps_limit;
        const auto due = limit > 0 && !uncapped ? last + std::chrono::nanoseconds(1'000'000'000 / limit) : last;
        SDL_Event e;
        // Sleep until something happens: a new guest picture, input, or the frame limiter's slot for a pending picture.
        int timeout = pad_ ? 8 : overlay_on_ ? 100 : 250;
        if (dirty_ && visible_) timeout = std::max(0, int(std::chrono::ceil<std::chrono::milliseconds>(due - now).count()));
        if (uncapped) timeout = 0;
        if (by_turns) {
            const auto left = next_wake(now) - now;
            timeout = std::max(0, int(std::chrono::floor<std::chrono::milliseconds>(left).count()));
            if (timeout == 0 && left > left.zero()) std::this_thread::sleep_for(left); // the system waits for events in whole ms only
        }
        if (SDL_WaitEventTimeout(&e, timeout)) {
            do {
                if (e.type == wake_event_) { wake_pending_ = false; if (!by_turns) dirty_ = true; }
                else handle(e);
            } while (SDL_PollEvent(&e));
        } else if (overlay_on_ && !(by_turns && clock_.town_lives(clock::now()))) dirty_ = true;
        update_scroll();
        std::vector<std::function<void()>> todo;
        { std::lock_guard l(tasks_mutex_); todo.swap(tasks_); }
        for (auto& f : todo) f();
        if (!remark_.empty() && clock::now() > remark_ends_) { remark_.clear(); dirty_ = true; }
        const auto begins = clock::now();
        if (by_turns) { if (!player_ || !take_turn()) continue; }
        else {
            if (!visible_ && !uncapped) continue;
            if ((!dirty_ || begins < due) && !uncapped) continue;
            dirty_ = false;
            draw();
        }
        const auto done = clock::now();
        stats_.intervals.push_back(std::chrono::duration<float, std::milli>(done - last).count());
        stats_.what.push_back(std::exchange(new_, FrameStats::New::Repeat));
        if (const int64_t town = std::exchange(new_town_, 0); mouse_moved_ && town >= mouse_moved_) stats_.delays.push_back(float(done.time_since_epoch().count() - std::exchange(mouse_moved_, 0)) / 1e6f);
        stats_.draw_ms += std::chrono::duration<double, std::milli>(done - begins).count();
        if (canvas_) {
            const RendererStats s = canvas_->stats();
            stats_.gpu_ms += s.gpu_ms;
            stats_.waited_ms += s.waited_ms;
        }
        if (stats_.intervals.size() > 1'000'000) {
            stats_.intervals.erase(stats_.intervals.begin(), stats_.intervals.begin() + 500'000);
            stats_.what.erase(stats_.what.begin(), stats_.what.begin() + 500'000);
        }
        ++stats_.presents;
        last = done;
    }
    stats_.seconds += std::chrono::duration<double>(clock::now() - begin).count();
}
FrameStats Display::take_stats() { return std::exchange(stats_, {}); }
void Display::push_pointer(int x, int y) {
    on_main([this, x, y] {
        SDL_Event e{};
        e.type = SDL_EVENT_MOUSE_MOTION;
        const float density = SDL_GetWindowPixelDensity(window_);
        e.motion.x = float(x) / density; e.motion.y = float(y) / density;
        handle(e);
    });
}
std::string Display::measure(std::chrono::milliseconds time, bool moves) {
     struct Taken { FrameStats frames; game::RedrawStats redraws; mirror::Stats mirror; clock::time_point at; int turns = 0; double lead = 0, cpu = 0; int x = 0, y = 0; };
    const auto cpu_seconds = [] { // of all threads
        rusage u{};
        getrusage(RUSAGE_SELF, &u);
        return double(u.ru_utime.tv_sec + u.ru_stime.tv_sec) + double(u.ru_utime.tv_usec + u.ru_stime.tv_usec) / 1e6;
    };
    const auto take = [&] {
        const auto taken = std::make_shared<std::promise<Taken>>();
        auto result = taken->get_future();
        on_main([this, taken, cpu_seconds] { taken->set_value({take_stats(), game::redraw_stats(true), player_ ? player_->stats() : mirror::Stats{}, clock::now(), clock_.turns_for_a_town(),
             std::chrono::duration<double, std::milli>(clock_.lead()).count(), cpu_seconds(), int(pointer_.px), int(pointer_.py)}); });
        return result.wait_for(std::chrono::seconds(20)) == std::future_status::ready ? result.get() : Taken{};
    };
    const Taken before = take();
    if (moves) for (int i = 0; clock::now() < before.at + time; ++i) { // the time between them fits no refresh rate
         push_pointer(before.x, before.y - (i % 2 == 0));
        std::this_thread::sleep_for(std::chrono::milliseconds(41));
    } else std::this_thread::sleep_for(time);
    Taken t = take();
    std::vector<float>& v = t.frames.intervals;
    const double seconds = std::chrono::duration<double>(t.at - before.at).count();
    if (v.size() < 2 || seconds <= 0) return std::format("{} presents; {} town redraws in {:.1f} s", v.size(), t.redraws.count, seconds);
    std::ranges::sort(v);
    const size_t n = v.size();
    const auto at = [&](double q) { return v[std::min(n - 1, size_t(q * double(n)))]; };
    const float median = at(0.5);
    const auto far = std::ranges::count_if(v, [&](float ms) { return std::abs(ms - median) > 1; });
    const auto rate = [&](FrameStats::New what) { return double(std::ranges::count(t.frames.what, what)) / seconds; };
    const double redraws = double(std::max<uint64_t>(t.redraws.count, 1));
    std::string delays;
    if (auto& d = t.frames.delays; !d.empty()) {
        std::ranges::sort(d);
        delays = std::format("; mouse to town mean {:.1f} 95% {:.1f} ms", std::accumulate(d.begin(), d.end(), 0.0) / double(d.size()), d[d.size() * 95 / 100]);
    }
    using enum FrameStats::New;
    return std::format("{:.1f} presents/s; interval mean {:.2f} median {:.2f} 1% {:.2f} 99% {:.2f} max {:.2f} ms, {:.1f} % further than 1 ms from the median; "
                       "town {:.1f} windows {:.1f} repeated {:.1f} /s; town redraw {:.1f}/s mean {:.2f} max {:.2f} ms, recording {:.2f}, replay {:.2f}, player {:.2f}, draw {:.2f} with {:.2f} of waiting, gpu {:.2f} ms",
        double(n) / seconds, 1000 * seconds / double(n), median, at(0.01), at(0.99), v.back(), 100.0 * double(far) / double(n), rate(Town), rate(Windows), rate(Repeat),
        double(t.redraws.count) / seconds, double(t.redraws.total_ns) / redraws / 1e6, double(t.redraws.max_ns) / 1e6, t.mirror.record_ms, t.mirror.worker_ms, t.mirror.replay_ms,
        t.frames.draw_ms / double(n), t.frames.waited_ms / double(n), t.frames.gpu_ms / double(n)) + std::format("; at the end a town every {} turns, asked {:.1f} ms before; {:.0f} % of a core", t.turns, t.lead, 100 * (t.cpu - before.cpu) / seconds) + delays;
}

bool Display::save_window(const fs::path& file) {
    const auto done = std::make_shared<std::promise<bool>>();
    auto f = done->get_future();
    on_main([this, done, file] {
        draw();
        int w = 0, h = 0;
        auto px = canvas_ ? canvas_->read_window(w, h) : decltype(canvas_->read_window(w, h)){};
        std::string err;
        done->set_value(!px.empty() && formats::write_png(file, formats::Image{w, h, std::move(px)}, err));
    });
    return f.wait_for(std::chrono::seconds(20)) == std::future_status::ready && f.get();
}
} // namespace pc2::app
