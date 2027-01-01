// Worker thread: replays the recorded drawing at original size (the reference check) and as GPU operations.
#include "core/log.h"
#include "mirror/internal.h"
#include "runtime/guest.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <deque>
#include <set>
#include <unordered_map>
#include <utility>
#include <variant>
#include "sim/mixing.h"

namespace pc2::mirror {
namespace {
using clock = std::chrono::steady_clock;
constexpr size_t kMostTextures = 1 << 15;           // and how many: a driver has a limit of its own, however small they are
constexpr uint64_t kMainMenu = 0xfb8ed888fb56ad7f;  // the picture that every start shows first
// For the art of the first page or of a town or restaurant that opens, and of a later page. A view shows up to a hundred pictures at once, a page only
// a few. Whoever waits longer than that has a very slow disk, and a view that does not answer to the mouse is worse than some pictures in their old look.
constexpr std::chrono::seconds kLongestWait{3}, kLongestTurn{1};
constexpr size_t kMostWaiting = size_t(8) << 20;    // art for the next frame of the player, before more is loaded ahead
constexpr int kMostAhead = 2;                       // files loaded ahead at a time: one thread stays free for what is needed now
constexpr size_t kMaxPending = 90;                 // batches kept for a player that does not run
// For a pack that lists its pages. In BC7 with all levels our own has 78 MiB that stay on the card, at most 25 MiB for one page, and up to 84 MiB for what
// stands in one town. A quarter is for pages, so the last three or so are kept until a town needs the room, and the rest for the game's own pictures.
// Without BC7 everything is four times as large.
constexpr size_t kPackBudget = size_t(192) << 20;
constexpr size_t object_budget(size_t all) { return all / 16 * 7; }
// A ground at three times the size has 48 MiB in BC1. Its largest level is left out on a small card, and where it would be pixels: 384 MiB.
constexpr int kSmallGround = 8192;

// Kinds of textures, in the order in which they are given back when there are too many: the game's own pictures are made again at once, a page waits
// for its art, and what stands in a town would be seen in its old look for a moment, as would the rest, which every page uses.
enum class Kind : uint8_t { Own, Page, Object, Rest };
struct Texture {
    Handle handle = 0;
    int w = 0, h = 0;
    size_t bytes = 0;
    uint64_t used = 0;
    Kind kind = Kind::Own;
    bool replaced() const { return kind != Kind::Own; }
};
struct Surface {                    // a canvas or picture the game draws into
    int w = 0, h = 0;
    std::vector<uint16_t> px;       // what it holds at original size
    uint16_t color = 0;             // before anything in `list`
    std::vector<Cmd> list;          // what made it, for redrawing at high resolution
    Handle layer = 0;               // instead of the list: a copy of screen content
    uint64_t page = 0;              // it is a copy of this whole page
    View view() { return {px.data(), w, h, w}; }
};
struct Ground {
    ImagePtr base;
    int w = 0, h = 0;
    std::vector<uint16_t> px;       // with shadows, original size
    std::vector<uint8_t> shade;
    std::array<uint16_t, 256> palette{};
    Handle plain = 0, shades = 0, art = 0; // art needs shades and no plain
    int art_w = 0, art_h = 0;
    std::vector<Box> stale;         // areas not yet in the textures
};
struct Pending { int turn = 0, recolour = -1; bool ahead = false; Kind kind = Kind::Rest; uint64_t ground = 0; }; // ground: hash of the city picture
struct Loaded { uint64_t key; ArtPicture picture; };

struct Queue {
    std::mutex mutex;
    std::condition_variable_any wake, drained;
    std::deque<std::variant<UiBatch, IsoBatch>> work;
    std::vector<Loaded> loaded;
    std::vector<std::pair<uint64_t, std::string>> replacements;
    std::vector<std::vector<uint16_t>> spare;
    int attach = 0;                 // scale of a new player, -1 = detached
    bool wide_menu = false, ahead = true;
    Card card;
    size_t budget = kTextureBudget;
    std::vector<Batch> out;
    Stats stats;
} g_queue;
std::jthread g_thread;
std::atomic<bool> g_alive = false;

uint32_t light_rgba(uint8_t light) { // average of the 16 dither steps of 0x53c130: colour * (light + dither >> 3) / 32
    static const std::array<uint32_t, 256> table = [] {
        std::array<uint32_t, 256> t{};
        for (int l = 0; l < 256; ++l) {
            int sum = 0;
            for (int i = 0; i < 16; ++i) {
                const int v = l + sim::kLightPattern[i / 4][i % 4];
                sum += (v > 255 ? 255 : v < 0 ? v + 256 : v) >> 3;
            }
            const uint32_t c = uint32_t(std::lround(sum / 16.0 / 32 * 255));
            t[size_t(l)] = c | c << 8 | c << 16 | 0xff000000u;
        }
        return t;
    }();
    return table[light];
}

size_t texture_size(int w, int h, size_t texel, bool mipmaps) {
    size_t sum = 0;
    for (;; w = std::max(1, w / 2), h = std::max(1, h / 2)) {
        sum += size_t(w) * size_t(h) * texel;
        if (!mipmaps || (w == 1 && h == 1)) return sum;
    }
}

// Turn: bit 2 swaps the axes first, then bit 0 mirrors x and bit 1 mirrors y.
template <class T> std::vector<T> turned(const std::vector<T>& in, int w, int h, int turn, int& ow, int& oh) {
    ow = turn & 4 ? h : w; oh = turn & 4 ? w : h;
    std::vector<T> out(in.size());
    for (int y = 0; y < oh; ++y)
        for (int x = 0; x < ow; ++x) {
            const int u = turn & 1 ? ow - 1 - x : x, v = turn & 2 ? oh - 1 - y : y;
            out[size_t(y) * size_t(ow) + size_t(x)] = turn & 4 ? in[size_t(u) * size_t(w) + size_t(v)] : in[size_t(v) * size_t(w) + size_t(u)];
        }
    return out;
}
int find_turn(const Image& from, const Image& to) {
    for (int t = 0; t < 8; ++t) {
        int w, h;
        if ((t & 4 ? from.h : from.w) != to.w || (t & 4 ? from.w : from.h) != to.h) continue;
        if (turned(from.px, from.w, from.h, t, w, h) == to.px && (from.level.empty() ? to.level.empty() : turned(from.level, from.w, from.h, t, w, h) == to.level)) return t;
    }
    return -1;
}
void recolour(formats::Image& m, int variant) { // 0x48ce70 on 8-bit channels
    for (uint32_t& p : m.rgba) {
        const uint32_t r = p & 255, g = p >> 8 & 255, b = p >> 16 & 255, m2 = (r + g) / 2;
        uint32_t x = r, y = g, z = b;
        switch (variant) {
        case 0: y = b; break;
        case 1: y = r; break;
        case 2: x = g; z = r; break;
        case 3: x = b; y = r; z = g; break;
        case 4: x = m2; z = m2; break;
        case 5: x = b; y = r; z = r; break;
        case 7: x = b; y = m2; z = m2; break;
        default: break;
        }
        p = (p & 0xff000000u) | x | y << 8 | z << 16;
    }
}

class Replay {
public:
    explicit Replay(const Options& o) : options_(o) {
        if (std::getenv("PC2_MIRROR_VERIFY")) options_.verify = true;
        std::string error;
        if (!o.art_dir.empty()) {
            if (art_.open(o.art_dir, [](uint64_t key, ArtPicture m) {
                    { std::lock_guard l(g_queue.mutex); g_queue.loaded.push_back({key, std::move(m)}); }
                    g_queue.wake.notify_one();
                }, error)) log::info(log::Cat::Resources, "replacement art: {} images", art_.size());
            else log::info(log::Cat::Resources, "no replacement art: {}", error);
        }
    }
    void run(std::stop_token stop) {
        for (;;) {
            std::variant<UiBatch, IsoBatch> job;
            std::vector<Loaded> loaded;
            std::vector<std::pair<uint64_t, std::string>> scene, ahead;
            int attach = 0;
            bool work = false, back = false, wide_menu = false;
            {
                std::unique_lock l(g_queue.mutex);
                const auto something = [this] { return !g_queue.work.empty() || !g_queue.loaded.empty() || g_queue.attach || may_load_ahead() || player_is_back(); };
                if (waits_since_ == clock::time_point{}) g_queue.wake.wait(l, stop, something);
                else g_queue.wake.wait_until(l, stop, waits_since_ + longest_wait(), something);
                if (stop.stop_requested()) return;
                attach = std::exchange(g_queue.attach, 0);
                if (attach) { wide_menu = g_queue.wide_menu; loads_ahead_ = g_queue.ahead; card_ = g_queue.card; budget_ = g_queue.budget; }
                if (attach && art_.has_pages()) budget_ = card_.takes(BlockFormat::Bc7) ? std::min(budget_ / 4, kPackBudget) : std::min(budget_, kPackBudget * 4);
                back = !attach && player_is_back();
                loaded.swap(g_queue.loaded);
                scene.swap(g_queue.replacements);
                for (; !attach && may_load_ahead(); ahead_.pop_back()) {
                    ahead.push_back(std::move(ahead_.back()));
                    ++ahead_now_;
                }
                if (!g_queue.work.empty()) { job = std::move(g_queue.work.front()); g_queue.work.pop_front(); work = true; }
            }
            g_queue.drained.notify_all();
            const auto begin = clock::now();
            if (attach) restart(attach, wide_menu);
            else if (back) go_on();
            for (auto& a : loaded) use_art(std::move(a));
            for (auto& [hash, file] : scene) {              // before the work that draws them
                art_.add_image(hash, file);
                if (scale_) load(hash, file);
                scene_comes_ = true;
                complete_ = false;
            }
            for (const auto& [key, file] : ahead) {
                --ahead_now_;
                if (!textures_.contains(key)) load(key, file, {.ahead = true});
            }
            if (is_loading_ahead_ && ahead_.empty() && !ahead_now_) {
                is_loading_ahead_ = false;
                log::info(log::Cat::Resources, "replacement art is ready: {} pictures, {} MiB", textures_.size(), texture_bytes_ >> 20);
            }
            if (waits_since_ != clock::time_point{} && clock::now() >= waits_since_ + longest_wait()) { page_is_complete(); redraw_expected_ = false; if (frame_layer_ && !ground_left_out_) compose(); }
            if (work) {
                if (auto* ui = std::get_if<UiBatch>(&job)) frame(*ui);
                else iso(std::get<IsoBatch>(job));
            }
            finish(work ? std::chrono::duration<double, std::milli>(clock::now() - begin).count() : -1);
        }
    }

private:
    // ---- output ------------------------------------------------------------------------------------------
    GpuOp& op(GpuOp::Kind k, Handle a) { GpuOp& o = out_.ops.emplace_back(); o.kind = k; o.a = a; return o; }
    void sprite(Handle layer, const SpriteDraw& d) {
        if (out_.ops.empty() || out_.ops.back().kind != GpuOp::Draw || out_.ops.back().a != layer || out_.ops.back().first + out_.ops.back().count != out_.sprites.size()) {
            GpuOp& o = op(GpuOp::Draw, layer);
            o.first = uint32_t(out_.sprites.size());
        }
        out_.sprites.push_back(d);
        ++out_.ops.back().count;
    }
    void upload(Handle layer, Box b, std::shared_ptr<const std::vector<uint16_t>> px, size_t offset, int pitch) {
        GpuOp& o = op(GpuOp::Upload, layer);
        o.rect = b.rect(); o.flag = false; o.stride = size_t(pitch) * 2;
        o.data = std::shared_ptr<const void>(px, px->data() + offset);
    }
    void upload_view(Handle layer, const View& v, Box b) {
        auto px = std::make_shared<std::vector<uint16_t>>(size_t(b.w()) * size_t(b.h()));
        for (int y = 0; y < b.h(); ++y) std::memcpy(px->data() + y * b.w(), v.px + (b.t + y) * v.pitch + b.l, size_t(b.w()) * 2);
        upload(layer, b, std::move(px), 0, b.w());
    }
    Handle new_layer(int w, int h) {
        const Handle a = ++handles_;
        op(GpuOp::CreateLayer, a).rect = {0, 0, w, h};
        return a;
    }
    template <class T> Handle new_texture(int w, int h, PixelFormat f, std::shared_ptr<std::vector<T>> px, bool mipmaps) {
        const Handle a = ++handles_;
        GpuOp& o = op(GpuOp::CreateTexture, a);
        o.rect = {0, 0, w, h}; o.format = f; o.flag = mipmaps; o.stride = size_t(w) * sizeof(T);
        o.data = std::shared_ptr<const void>(px, px->data());
        return a;
    }
    Handle new_texture(formats::BlockPicture m) {
        const Handle a = ++handles_;
        GpuOp& o = op(GpuOp::CreateTexture, a);
        o.rect = {0, 0, m.width, m.height}; o.blocks = m.size; o.block_format = m.format;
        o.data = std::shared_ptr<const void>(m.levels, m.levels.get());
        return a;
    }
    void finish(double ms) {
        std::unique_lock l(g_queue.mutex);
        Stats& s = g_queue.stats;
        if (ms >= 0) s.worker_ms += (ms - s.worker_ms) / 16;
        if (waits_since_ != clock::time_point{}) return;    // the player draws into the picture that is on the screen: it gets all at once
        if (scale_ > 0 && !g_queue.attach && !out_.ops.empty()) {
            const bool shown = out_.shown || out_.loaded;       // art that only waits for the player keeps the next from being loaded
            if (g_queue.out.size() >= kMaxPending) pause();
            out_.ready = clock::now().time_since_epoch().count();
            g_queue.out.push_back(std::move(out_));
            l.unlock();
            if (shown && options_.on_ready) options_.on_ready();
        }
        out_ = {};
    }
    // Nobody runs the batches, for example because the window is minimized. The player gets those that wait when he is back, and new layers then.
    // His textures stay: loading all art again would take seconds.
    void pause() {
        const auto give_back = [&](Handle& t) { if (t) op(GpuOp::DestroyTexture, std::exchange(t, 0)); };
        for (auto& [a, g] : grounds_) { give_back(g.plain); give_back(g.shades); g.stale.clear(); }
        give_back(light_texture_);
        // New layers follow, so nothing has to be drawn on the old ones. Their last picture stays on the screen until then.
        const auto keep_textures = [](Batch& b) {
            std::erase_if(b.ops, [](const GpuOp& o) { return o.kind != GpuOp::CreateTexture && o.kind != GpuOp::UpdateTexture && o.kind != GpuOp::DestroyTexture; });
            b.sprites.clear();
            b.shown = false;
        };
        for (Batch& b : g_queue.out) keep_textures(b);
        keep_textures(out_);
        paused_scale_ = std::exchange(scale_, 0);
        for (auto& [a, s] : surfaces_) if (s.layer) s.layer = ~0u;
    }
    bool player_is_back() const { return paused_scale_ && g_queue.out.empty(); } // with the lock of the queue
    void go_on() {
        scale_ = std::exchange(paused_scale_, 0);
        out_ = {};
        out_.new_layers = true;
        for (const Handle t : left_on_card_) op(GpuOp::DestroyTexture, t);
        left_on_card_.clear();
        make_layers();
        for (const auto& [a, g] : grounds_) if (g.base) open_town(g);  // it may have opened meanwhile, or its art have come
    }
    void destroy_texture(Handle t) {                // of a ground; also while nobody runs the batches
        if (!t) return;
        if (paused_scale_) left_on_card_.push_back(t);
        else if (scale_) op(GpuOp::DestroyTexture, t);
    }
    void restart(int scale, bool wide_menu) {
        scale_ = scale > 0 ? scale : 0;
        // One image hash can name different files in the two layouts. Keep reads across
        // same-layout resizes, even when the previous player detached in between.
        if (scale_ && wide_menu_ != wide_menu) {
            wide_menu_ = wide_menu;
            art_generation_ = art_.discard_requests();
            pending_.clear();
            loading_ = ahead_now_ = 0;
        }
        paused_scale_ = 0;
        left_on_card_.clear();
        out_ = {};
        textures_.clear();
        passing_.clear();
        patches_.clear();
        texture_bytes_ = 0;
        kind_bytes_.fill(0);
        for (auto& [a, g] : grounds_) { g.plain = g.shades = g.art = 0; g.stale.clear(); }
        light_texture_ = 0;
        if (scale_ && first_) load_first_page();
        if (scale_) for (const auto& [a, g] : grounds_) if (g.base) open_town(g);
        plan_ahead();
        if (!scale_) { for (auto& [a, s] : surfaces_) if (s.layer) s.layer = ~0u; return; }
        out_.reset = true;
        make_layers();
    }
    void make_layers() {
        frame_layer_ = iso_layer_ = 0;
        menu_ready_ = false;
        iso_canvas_ = 0;
        for (auto& [a, s] : surfaces_) if (s.layer) { s.layer = new_layer(s.w, s.h); upload_view(s.layer, s.view(), {0, 0, s.w, s.h}); }
        if (!frame_.empty()) {
            frame_layer_ = new_layer(w_, h_);
            upload_view(frame_layer_, screen(), {0, 0, w_, h_});
            show();
            request_full_redraw();
        }
    }
    View screen() { return {frame_.data(), w_, h_, w_}; }

    // ---- textures ------------------------------------------------------------------------------------------
    Texture& remember(uint64_t key, Texture t) {
        t.used = ++ticks_;
        if (const auto it = textures_.find(key); it != textures_.end()) discard(it);
        texture_bytes_ += t.bytes;
        kind_bytes_[size_t(t.kind)] += t.bytes;
        return textures_[key] = t;
    }
    void trim() {
        for (const uint64_t key : passing_) if (const auto it = textures_.find(key); it != textures_.end()) discard(it);
        passing_.clear();
        std::erase_if(patches_, [&](const auto& p) {
            if (!p.second.expired()) return false;
            if (const auto it = textures_.find(p.first); it != textures_.end()) discard(it);
            return true;
        });
        for (const auto& [kind, most] : {std::pair{Kind::Page, budget_ / 4}, {Kind::Object, object_budget(budget_)}})
            if (const size_t& bytes = kind_bytes_[size_t(kind)]; bytes > most) drop([&](const Texture& t) { return t.kind == kind; }, [&] { return bytes <= most; });
        if (texture_bytes_ > budget_ || textures_.size() > kMostTextures) drop([](const Texture&) { return true; }, [&] { return texture_bytes_ <= budget_ / 4 * 3 && textures_.size() <= kMostTextures / 4 * 3; });
    }
    // What this batch did not use, by kind, and of a kind first what was not used for the longest time.
    template <class Which, class Enough> void drop(Which&& which, Enough&& enough) {
        std::vector<std::tuple<Kind, uint64_t, uint64_t>> order;
        for (const auto& [k, t] : textures_) if (t.used < batch_start_ && which(t)) order.push_back({t.kind, t.used, k});
        std::sort(order.begin(), order.end());
        for (const auto& [kind, used, k] : order) {
            if (enough()) return;
            discard(textures_.find(k));
        }
    }
    void discard(std::unordered_map<uint64_t, Texture>::iterator it) {
        op(GpuOp::DestroyTexture, it->second.handle);
        texture_bytes_ -= it->second.bytes;
        kind_bytes_[size_t(it->second.kind)] -= it->second.bytes;
        textures_.erase(it);
    }
    void load(uint64_t key, const std::string& file, Pending how = {}) {
        how.kind = art_.is_page(file) ? Kind::Page : art_.is_object(file) ? Kind::Object : Kind::Rest;
        const auto [it, fresh] = pending_.try_emplace(key, how);
        if (!fresh) {
            if (it->second.ahead && !how.ahead) { it->second.ahead = false; --ahead_now_; ++loading_; } // now somebody waits for it
            return;
        }
        ++(how.ahead ? ahead_now_ : loading_);
        const BlockFormat format = file.ends_with(".bc1") ? BlockFormat::Bc1 : BlockFormat::Bc7;
        art_.request(key, file, !card_.takes(format) || how.recolour >= 0 || how.turn, how.ground ? ground_side(format) : 0);
    }
    int ground_side(BlockFormat f) const { return card_.takes(f) && budget_ >= kPackBudget ? card_.side : std::min(card_.side, kSmallGround); }
    void load_ground(const Ground& g) { if (const auto* file = g.art ? nullptr : art_.ground(g.base->hash)) load(key_of(*file), *file, {.ground = g.base->hash}); }
    uint64_t key_of_ground(const Ground& g) const { const auto* file = art_.ground(g.base->hash); return file ? key_of(*file) : 0; }
    // Everything that stands in it, too, so nothing is loaded while the user moves the view. What he left behind goes first: both together are too much.
    // With little memory a picture is loaded when it is seen.
    void open_town(const Ground& g) {
        load_ground(g);
        const auto* objects = art_.town(g.base->hash);
        if (!objects || !loads_ahead_ || budget_ < kPackBudget) return;
        const std::unordered_set<uint64_t> here(objects->begin(), objects->end());
        for (auto it = textures_.begin(); it != textures_.end();) {
            const auto t = it++;
            if (t->second.kind == Kind::Object && !here.contains(t->first)) discard(t);
        }
        for (const uint64_t hash : here) if (const auto it = textures_.find(hash); it == textures_.end() || !it->second.replaced()) if (const auto* file = art_.image(hash)) load(hash, *file);
    }
    static uint64_t key_of(const std::string& file) { return std::hash<std::string>{}(file) | 3ull << 62; }
    static uint64_t key_of(const WideArt& a) { return key_of(a.file); } // pages share the scene around them
    void load_piece(const WideArt& a) { sides_of_.insert(key_of(a)); load(key_of(a), a.file); }
    // Before the game shows it: large pictures take a moment, and the original would be seen meanwhile.
    void load_first_page() {
        if (const MenuArt* menu = wide_menu_ ? art_.menu(kMainMenu) : nullptr) {
            for (const auto* pieces : {&menu->scene, &menu->overlay}) for (const WideArt& a : *pieces) load_piece(a);
            for (const auto& [hash, file] : menu->replace) load(hash, file);
        } else {
            if (const auto* wide = art_.wide(kMainMenu)) for (const WideArt& a : *wide) load_piece(a);
            if (const auto* file = art_.image(kMainMenu)) load(kMainMenu, *file);
        }
    }
    // The rest of the art, when nothing else is to do: single pictures, which nothing waits for in a town, the pages around the main menu, and those
    // of the towns. Not what the pack lists as pages, which come when they are shown, and what stands in the towns.
    void plan_ahead() {
        ahead_.clear();
        is_loading_ahead_ = false;
        if (!scale_ || !loads_ahead_) return;
        const auto pages = [&](bool near) {
            const MenuArt* const first = art_.menu(kMainMenu);
            for (const auto& [hash, menu] : art_.menus()) {
                if ((first && menu.scene.front().file == first->scene.front().file) != near) continue;
                for (const auto* pieces : {&menu.scene, &menu.overlay}) for (const WideArt& a : *pieces) if (!art_.is_page(a.file)) { sides_of_.insert(key_of(a)); ahead_.emplace_back(key_of(a), a.file); }
                std::ranges::copy_if(menu.replace, std::back_inserter(ahead_), [this](const auto& r) { return !art_.is_page(r.second); });
            }
        };
        if (wide_menu_) { pages(false); pages(true); }          // the last one is loaded first
        for (const auto& [hash, file] : art_.images()) if (!art_.is_page(file) && !art_.is_object(file) && (!wide_menu_ || !art_.menu_image(hash))) ahead_.emplace_back(hash, file);
        is_loading_ahead_ = !ahead_.empty();
    }
    // With the lock of the queue. No frame of the player gets much at once.
    bool may_load_ahead() const {
        if (ahead_.empty() || ahead_now_ >= kMostAhead || loading_ || scale_ <= 0 || texture_bytes_ >= budget_ / 8 * 7) return false;
        size_t waiting = 0;
        for (const Batch& b : g_queue.out) waiting += b.loaded;
        return waiting < kMostWaiting && g_queue.out.size() < kMaxPending / 4;
    }
    // Art for an image, directly or through what it was recoloured or rotated from.
    const std::string* find_art(Image& m, Pending& how) {
        if (m.glyph) return art_.glyph(m.hash);
        if (wide_menu_) if (const auto* f = art_.menu_image(m.hash)) return f;
        if (const auto* f = art_.image(m.hash)) return f;
        if (m.upright) {
            decode(*m.upright);
            const std::string* f = find_art(*m.upright, how);
            if (!f) return nullptr;
            how.turn = find_turn(*m.upright, m);
            return how.turn < 0 ? nullptr : f;
        }
        if (m.recolour >= 0 && m.plain_hash) { how.recolour = m.recolour; return art_.image(m.plain_hash); }
        return nullptr;
    }
    const Texture& texture_of(Image& m, bool mipmaps) {
        if (const auto it = textures_.find(m.texture); it != textures_.end()) { it->second.used = ++ticks_; return it->second; }
        Pending how;
        if (m.passing) passing_.push_back(m.texture);
        else if (art_.size())
            if (const auto* file = find_art(m, how)) load(m.texture, *file, how);
        const size_t n = size_t(m.w) * size_t(m.h);
        Texture t{0, m.w, m.h, texture_size(m.w, m.h, m.opaque ? 2 : 4, mipmaps)};
        if (m.opaque) {
            t.handle = new_texture(m.w, m.h, PixelFormat::RGB565, std::make_shared<std::vector<uint16_t>>(m.px), mipmaps);
        } else {
            auto px = std::make_shared<std::vector<uint32_t>>(n);
            for (size_t i = 0; i < n; ++i)
                if (const uint32_t l = m.level[i]) {
                    const uint16_t c = m.glyph ? 0xffff : l == 15 ? m.px[i] : uint16_t((m.px[i] & 0x7fe0) << 1 | (m.px[i] & 31));
                    (*px)[i] = (rgba_565(c) & 0xffffff) | l * 17 << 24;
                }
            t.handle = new_texture(m.w, m.h, PixelFormat::RGBA8, std::move(px), mipmaps);
        }
        return remember(m.texture, t);
    }
    void use_art(Loaded a) {
        if (a.picture.generation != art_generation_) return; // never consume the new layout's request
        const auto it = pending_.find(a.key);
        if (it == pending_.end()) return;
        --(it->second.ahead ? ahead_now_ : loading_);
        const Pending how = std::exchange(it->second, {});
        formats::Image& image = a.picture.image;
        // Asked for by the player before, whose card was another one.
        if (how.ground) formats::leave_out_levels(a.picture.blocks, ground_side(a.picture.blocks.format));
        if (!card_.takes(a.picture.blocks.format) && a.picture.blocks.size) { image = formats::decode_blocks(a.picture.blocks); a.picture.blocks = {}; }
        if (image.rgba.empty() && !a.picture.blocks.size) return; // stays pending, so a broken file is tried only once
        pending_.erase(it);
        if (!scale_ || (how.ahead && !loads_ahead_)) return;
        if (how.recolour >= 0) recolour(image, how.recolour);
        if (how.turn) { int w, h; image.rgba = turned(image.rgba, image.width, image.height, how.turn, w, h); image.width = w; image.height = h; }
        Texture t{.kind = how.kind};
        if (formats::BlockPicture& b = a.picture.blocks; b.size) {
            t.w = b.width; t.h = b.height; t.bytes = b.size;
            t.handle = new_texture(std::move(b));
        } else {
            t.w = image.width; t.h = image.height; t.bytes = texture_size(t.w, t.h, 4, true);
            t.handle = new_texture(t.w, t.h, PixelFormat::RGBA8, std::make_shared<std::vector<uint32_t>>(std::move(image.rgba)), true);
        }
        out_.loaded += t.bytes;
        if (how.ground) { use_ground(how.ground, t); return; }
        const bool was_drawn = textures_.contains(a.key);
        remember(a.key, t);
        if (sides_of_.contains(a.key)) { show(); return; }
        if (!was_drawn) return;
        redraw_expected_ = true;
        request_full_redraw();
    }

    void use_ground(uint64_t hash, const Texture& t) {
        const auto it = std::ranges::find_if(grounds_, [&](const auto& g) { return g.second.base && g.second.base->hash == hash && !g.second.art; });
        if (it == grounds_.end()) { op(GpuOp::DestroyTexture, t.handle); return; } // the city is gone
        Ground& g = it->second;
        g.art = t.handle; g.art_w = t.w; g.art_h = t.h;
        log::debug(log::Cat::Resources, "ground {:016x}: {}x{}, {} MiB", hash, t.w, t.h, t.bytes >> 20);
        if (!g.plain) return;
        op(GpuOp::DestroyTexture, std::exchange(g.plain, 0));
        redraw_expected_ = true;
        request_full_redraw();
    }

    // ---- high-resolution drawing -----------------------------------------------------------------------------
    // Draws cmd moved by dx, dy into a layer. key: transparent colour of the canvas the command belongs to, or -1.
    void emit(Handle layer, const Cmd& c, int dx, int dy, Box clip, int key) {
        clip = clip & c.clip.moved(dx, dy);
        if (clip.empty()) return;
        SpriteDraw d;
        d.clip = clip.rect();
        const auto whole = [&](int w, int h, const Texture& t) {
            d.texture = t.handle;
            d.source = {0, 0, float(t.w), float(t.h)};
            d.dest = {float(c.x + dx), float(c.y + dy), float(w), float(h)};
            d.linear = t.replaced(); // original pixels stay as sharp as without the mirror
            if (t.replaced()) ++replaced_;
        };
        switch (c.op) {
        case Cmd::Draw: {
            if (!c.image->hash) return;
            const Texture& t = texture_of(*c.image, false);
            if (wide_menu_ && !t.replaced() && art_.menu_image(c.image->hash)) menu_ready_ = false; // still loading
            whole(c.image->w, c.image->h, t);
            break;
        }
        case Cmd::Glyph:
            if (!c.image->hash) return;
            whole(c.image->w, c.image->h, texture_of(*c.image, false));
            d.color = rgba_565(c.color);
            break;
        case Cmd::Fill:
            if (key >= 0 && c.color == uint16_t(key)) return;
            d.color = rgba_565(c.color);
            d.dest = {float(clip.l), float(clip.t), float(clip.w()), float(clip.h())};
            d.blend = Blend::Opaque;
            break;
        case Cmd::Patch: {
            Pixels& p = *c.pixels;
            const int hole = c.key >= 0 ? c.key : key;
            if (hole < 0) {
                const std::shared_ptr<const std::vector<uint16_t>> px(c.pixels, &p.px);
                upload(layer, clip, px, size_t(clip.t - c.y - dy) * size_t(p.w) + size_t(clip.l - c.x - dx), p.w);
                return;
            }
            if (!p.texture) p.texture = ++serial_ | 1ull << 62;
            auto it = textures_.find(p.texture);
            if (it == textures_.end()) {
                auto px = std::make_shared<std::vector<uint32_t>>(p.px.size());
                for (size_t i = 0; i < p.px.size(); ++i) if (p.px[i] != hole) (*px)[i] = rgba_565(p.px[i]);
                Texture t{0, p.w, p.h, p.px.size() * 4};
                t.handle = new_texture(p.w, p.h, PixelFormat::RGBA8, std::move(px), false);
                remember(p.texture, t);
                patches_.emplace_back(p.texture, c.pixels);
                it = textures_.find(p.texture);
            }
            it->second.used = ++ticks_;
            whole(p.w, p.h, it->second);
            break;
        }
        case Cmd::Surface: emit_surface(layer, c, dx, dy, clip); return;
        default: return;
        }
        sprite(layer, d);
    }
    // While a picture waits, the game draws the view again and again, and the player would have to draw hundreds of them at once. Only the last one counts:
    // what was drawn on the layer of the view for an earlier one is left out.
    void forget_view(std::vector<GpuOp>::iterator from, std::vector<GpuOp>::iterator to) {
        const auto of_view = [this](const GpuOp& o) {
            return ((o.kind == GpuOp::Draw || o.kind == GpuOp::Upload) && o.a == iso_layer_) || (o.kind == GpuOp::UpdateTexture && o.a == light_texture_) || shows_view(o);
        };
        out_.ops.erase(std::remove_if(from, to, of_view), to);
    }
    bool shows_view(const GpuOp& o) const { return o.kind == GpuOp::Copy && o.b == iso_layer_ && o.a == frame_layer_; }
    std::vector<GpuOp>::iterator after_last_view() { return std::find_if(out_.ops.rbegin(), out_.ops.rend(), [this](const GpuOp& o) { return shows_view(o); }).base(); }
    void view_is_shown(const Box& clip) {   // before it is copied to the frame
        view_redraws_ = iso_redraws_;
        const auto last = after_last_view();
        if (waits_since_ == clock::time_point{} || last == out_.ops.begin()) return;
        const GpuOp& before = *std::prev(last);
        const bool is_hidden = clip.contains({before.x, before.y, before.x + before.rect.w, before.y + before.rect.h});
        const bool is_kept = std::any_of(out_.ops.begin(), out_.ops.end(), [this](const GpuOp& o) { return o.kind == GpuOp::Copy && o.b == frame_layer_; });
        if (is_hidden && !is_kept) forget_view(out_.ops.begin(), last);
    }
    void emit_surface(Handle layer, const Cmd& c, int dx, int dy, Box clip) {
        const int x = c.x + dx, y = c.y + dy;
        Handle from = 0;
        if (c.pixels) { // the iso view
            if (!iso_layer_ || iso_canvas_ != c.source) { emit_pixels(layer, c, dx, dy, clip); return; }
            from = iso_layer_;
            clip = clip & Box{x, y, x + iso_w_, y + iso_h_};
            if (layer == frame_layer_) view_is_shown(clip);
        } else {
            const auto it = surfaces_.find(c.source);
            if (it == surfaces_.end()) return;
            Surface& s = it->second;
            clip = clip & Box{x, y, x + s.w, y + s.h};
            if (clip.empty()) return;
            if (!s.layer) {
                if (c.key < 0 || s.color != uint16_t(c.key)) {
                    SpriteDraw d;
                    d.dest = {float(clip.l), float(clip.t), float(clip.w()), float(clip.h())};
                    d.color = rgba_565(s.color); d.blend = Blend::Opaque;
                    sprite(layer, d);
                }
                for (const Cmd& k : s.list) emit(layer, k, x, y, clip, c.key);
                return;
            }
            from = s.layer;
        }
        if (clip.empty()) return;
        GpuOp& o = op(GpuOp::Copy, layer);
        o.b = from; o.x = clip.l; o.y = clip.t;
        o.rect = clip.moved(-x, -y).rect();
    }
    void emit_pixels(Handle layer, const Cmd& c, int dx, int dy, Box clip) {
        const Box at = c.clip.moved(dx, dy);
        const std::shared_ptr<const std::vector<uint16_t>> px(c.pixels, &c.pixels->px);
        upload(layer, clip, px, size_t(clip.t - at.t) * size_t(c.pixels->w) + size_t(clip.l - at.l), c.pixels->w);
    }

    // ---- original size ------------------------------------------------------------------------------------------
    void draw(const View& v, const Cmd& c) {
        switch (c.op) {
        case Cmd::Draw: decode(*c.image); draw_image(v, *c.image, c.x, c.y, c.clip); break;
        case Cmd::Glyph: decode(*c.image); draw_glyph(v, *c.image, c.x, c.y, c.clip, c.color, c.tint); break;
        case Cmd::Fill: draw_fill(v, c.clip, c.color); break;
        case Cmd::Patch: draw_pixels(v, c.pixels->px.data(), c.pixels->w, c.pixels->h, c.pixels->w, c.x, c.y, c.clip, c.key); break;
        case Cmd::Surface:
            if (c.pixels) draw_pixels(v, c.pixels->px.data(), c.pixels->w, c.pixels->h, c.pixels->w, c.clip.l, c.clip.t, c.clip, -1);
            else if (const auto it = surfaces_.find(c.source); it != surfaces_.end())
                draw_pixels(v, it->second.px.data(), it->second.w, it->second.h, it->second.w, c.x, c.y, c.clip, c.key);
            break;
        default: break;
        }
    }

    // ---- canvases --------------------------------------------------------------------------------------------------
    static bool covers(const Cmd& c, Box b) { // hides everything drawn earlier in b
        if (!c.clip.contains(b)) return false;
        return c.op == Cmd::Fill || (c.op == Cmd::Patch && c.key < 0) || (c.op == Cmd::Draw && c.image->opaque && c.image->hash);
    }
    void append(Surface& s, Cmd c) {
        c.clip = c.clip & Box{0, 0, s.w, s.h};
        if (c.clip.empty()) return;
        if (covers(c, {0, 0, s.w, s.h})) {
            s.list.clear();
            if (c.op == Cmd::Fill) { s.color = c.color; return; }
        } else if (s.list.size() >= 24) std::erase_if(s.list, [&](const Cmd& k) { return covers(c, k.clip); });
        s.list.push_back(std::move(c));
        if (s.list.size() > 4000) flatten(s);
    }
    void flatten(Surface& s) {
        Cmd& c = (s.list.clear(), s.list.emplace_back());
        c.op = Cmd::Patch; c.clip = {0, 0, s.w, s.h};
        c.pixels = std::make_shared<Pixels>(s.w, s.h, s.px);
    }
    void forget(uint32_t a) {
        if (iso_canvas_ == a) iso_canvas_ = 0;
        const auto it = surfaces_.find(a);
        if (it == surfaces_.end()) return;
        if (it->second.layer && scale_) op(GpuOp::DestroyLayer, it->second.layer);
        surfaces_.erase(it);
    }
    void canvas(const Cmd& c) {
        switch (c.op) {
        case Cmd::Drop: forget(c.target); return;
        case Cmd::Base: {
            forget(c.target);
            Surface& s = surfaces_[c.target];
            s.w = c.w; s.h = c.h; s.color = c.color;
            if (c.pixels) { s.px = c.pixels->px; flatten(s); }
            else s.px.assign(size_t(s.w) * size_t(s.h), c.color);
            return;
        }
        case Cmd::Capture: {
            forget(c.target);
            if (c.x + c.w > w_ || c.y + c.h > h_) return;
            Surface& s = surfaces_[c.target];
            s.w = c.w; s.h = c.h;
            s.px.resize(size_t(s.w) * size_t(s.h));
            for (int y = 0; y < s.h; ++y) std::memcpy(s.px.data() + y * s.w, frame_.data() + (c.y + y) * w_ + c.x, size_t(s.w) * 2);
            s.layer = ~0u;
            if (c.x == 0 && c.y == 0 && c.w >= 800 && c.h >= 600 && box_.empty()) s.page = picture_;
            if (scale_) {
                s.layer = new_layer(s.w, s.h);
                GpuOp& o = op(GpuOp::Copy, s.layer);
                o.b = frame_layer_; o.rect = {c.x, c.y, c.w, c.h};
            }
            return;
        }
        default: break;
        }
        const auto it = surfaces_.find(c.target);
        if (it == surfaces_.end()) return;
        Surface& s = it->second;
        draw(s.view(), c);
        if (s.layer) { if (scale_) emit(s.layer, c, 0, 0, {0, 0, s.w, s.h}, -1); return; }
        if (c.op != Cmd::Surface) { append(s, c); return; }
        // Copy what the other canvas holds now; it may change before this one is shown.
        const auto from = surfaces_.find(c.source);
        const Box clip = c.clip & Box{0, 0, s.w, s.h};
        if (c.pixels || from == surfaces_.end() || from->second.layer || from == it) {
            Cmd p;
            p.op = Cmd::Patch; p.x = clip.l; p.y = clip.t; p.clip = clip;
            p.pixels = std::make_shared<Pixels>(clip.w(), clip.h(), std::vector<uint16_t>());
            for (int y = clip.t; y < clip.b; ++y) p.pixels->px.insert(p.pixels->px.end(), s.px.begin() + y * s.w + clip.l, s.px.begin() + y * s.w + clip.r);
            append(s, std::move(p));
            return;
        }
        const Surface& f = from->second;
        if (c.key < 0 || f.color != uint16_t(c.key)) {
            Cmd fill;
            fill.op = Cmd::Fill; fill.color = f.color;
            fill.clip = clip & Box{c.x, c.y, c.x + f.w, c.y + f.h};
            append(s, std::move(fill));
        }
        for (Cmd k : f.list) {
            if (k.op == Cmd::Fill && c.key >= 0 && k.color == uint16_t(c.key)) continue;
            k.x += c.x; k.y += c.y;
            k.clip = k.clip.moved(c.x, c.y) & clip;
            if (k.op == Cmd::Patch && k.key < 0) k.key = c.key;
            append(s, std::move(k));
        }
    }

    // ---- frames ------------------------------------------------------------------------------------------------------
    void frame(UiBatch& b) {
        batch_start_ = ticks_;
        ++b_count_;
        view_ = b.view;
        if (w_ != b.w || h_ != b.h || frame_.empty()) {
            w_ = b.w; h_ = b.h;
            frame_.assign(size_t(w_) * size_t(h_), 0);
            if (scale_ && frame_layer_) op(GpuOp::DestroyLayer, frame_layer_);
            frame_layer_ = 0;
        }
        if (scale_ && !frame_layer_) frame_layer_ = new_layer(w_, h_);
        const Box all{0, 0, w_, h_};
        bool full = false, covers_all = false, has_view = false;
        uint64_t picture = picture_;
        for (const Cmd& c : b.cmds) {
            if (c.op == Cmd::Cursor) { cursor_ = c; decode(*cursor_.image); continue; }
            if (c.op == Cmd::CursorOff) { cursor_.image.reset(); continue; }
            if (c.target != b.frame || !b.frame) { canvas(c); continue; }
            draw(screen(), c);
            has_view |= c.op == Cmd::Surface && c.pixels;
            // Menus put a sprite of the same size with the button frames over their picture, sometimes one frame later.
            if (c.op == Cmd::Draw && c.x == 0 && c.y == 0 && c.image->w >= 800 && c.image->h >= 600) {
                const bool belongs_to_menu = full || art_.menu_image(c.image->hash);
                if (c.image->opaque || !belongs_to_menu || art_.wide(c.image->hash)) { picture = c.image->hash; picture_image_ = c.image; menu_ready_ = true; }
                if (c.clip.contains(box_)) box_ = {};
                full = true;
                covers_all |= c.clip.contains({0, 0, 800, 600});
            }
            else if (copy_of_page(c, picture)) { if (c.clip.contains(box_)) box_ = {}; }
            else if (const MenuArt* menu = wide_menu_ ? art_.menu(picture) : nullptr; menu && menu->live && crosses(c, menu->split)) box_ = c.clip & Box{0, 0, 800, 600}; // the frame may be wider
            if (scale_) emit(frame_layer_, c, 0, 0, all, -1);
        }
        if (std::exchange(picture_, picture) != picture) complete_ = false;
        if (covers_all && !has_view) view_opens_ = ground_left_out_ = false;   // a page: the user has left the view before it was complete
        // The windows around a view do not change when it does, so the art is in the picture when both have been drawn again.
        if (view_opens_ ? b.redrawn == full_redraws() && view_redraws_ == full_redraws() : full) redraw_expected_ = false;
        check(b);
        if (scale_) { show(); trim(); }
        {
            std::lock_guard l(g_queue.mutex);
            ++g_queue.stats.frames;
            g_queue.stats.replaced += std::exchange(replaced_, 0);
            if (g_queue.spare.size() < 4) g_queue.spare.push_back(std::move(b.picture));
        }
    }
    void check(const UiBatch& b) {
        Box ignore;
        if (cursor_.image) ignore = {cursor_.x, cursor_.y, cursor_.x + cursor_.image->w, cursor_.y + cursor_.image->h};
        const auto wrong = differences(screen(), b.picture.data(), b.w, ignore);
        if (wrong.empty()) return;
        uint64_t pixels = 0;
        std::set<uint32_t> suspects;
        for (const Box& d : wrong) {
            pixels += uint64_t(d.w() * d.h());
            std::string who;
            for (auto c = b.cmds.rbegin(); c != b.cmds.rend(); ++c) {
                if (c->target != b.frame || (c->clip & d).empty()) continue;
                if (c->image) suspects.insert(c->image->guest);
                else if (c->op == Cmd::Surface && !c->pixels) suspects.insert(c->source);
                if (who.size() < 200) who += describe(*c);
            }
            report(std::format("frame {}: {},{} {}x{} differs; drawn there:{}", b_count_, d.l, d.t, d.w(), d.h(), who.empty() ? " nothing" : who));
            for (int y = d.t; y < d.b; ++y) // the cursor's own pixels must not become part of the picture
                for (int x = d.l; x < d.r; ++x)
                    if (!(x >= ignore.l && x < ignore.r && y >= ignore.t && y < ignore.b)) frame_[size_t(y * w_ + x)] = b.picture[size_t(y * b.w + x)];
            if (scale_) upload_view(frame_layer_, screen(), d);
        }
        for (const uint32_t a : suspects) distrust(a);
        std::lock_guard l(g_queue.mutex);
        g_queue.stats.fallbacks += wrong.size();
        g_queue.stats.fallback_pixels += pixels;
    }
    static std::string describe(const Cmd& c) {
        static constexpr const char* names[] = {"image", "glyph", "fill", "pixels", "canvas", "base", "capture", "drop", "cursor", "cursor off", "ground", "marker", "reveal"};
        std::string s = std::format(" {}@{},{}", names[c.op], c.op == Cmd::Fill ? c.clip.l : c.x, c.op == Cmd::Fill ? c.clip.t : c.y);
        if (c.image) s += std::format("[{:x} {}x{} f{:x} b{} {:016x}]", c.image->guest, c.image->w, c.image->h, c.image->flags, c.image->bpp, c.image->hash);
        if (c.op == Cmd::Surface) s += std::format("[{:x} key {}]", c.source, c.key);
        return s;
    }
    void report(const std::string& text) {
        if (options_.verify) log::warn(log::Cat::Renderer, "mirror {}", text);
        else log::debug(log::Cat::Renderer, "mirror {}", text);
        std::lock_guard l(g_queue.mutex);
        g_queue.stats.mismatch = text;
    }
    void show() {
        if (!frame_layer_) return;
        compose();
        const bool is_menu = wide_menu_ && art_.menu(picture_), has_art = is_menu || scene_comes_ || view_opens_ || art_.wide(picture_) || art_.image(picture_);
        if (!has_art || (complete_ && !is_menu)) { waits_since_ = {}; return; }
        // A page appears with all of its art. Until then the one before it is seen. The same for what a menu shows later, and for a town or restaurant
        // when it opens. Afterwards it goes on without the art of what comes into the view: waiting for that would stutter.
        if (loading_ || redraw_expected_ || ground_left_out_) {
            out_.shown = false;
            if (waits_since_ == clock::time_point{}) waits_since_ = clock::now();
            return;
        }
        page_is_complete();
    }
    void page_is_complete() {
        if (view_opens_) log::debug(log::Cat::Resources, "the view is complete after {} ms", std::chrono::duration_cast<std::chrono::milliseconds>(clock::now() - opened_).count());
        complete_ = true; first_ = scene_comes_ = view_opens_ = false; waits_since_ = {};
    }
    clock::duration longest_wait() const { return first_ || view_opens_ ? kLongestWait : kLongestTurn; }
    void compose() {
        op(GpuOp::Show, frame_layer_);
        out_.shown = true;
        out_.screen = frame_layer_;
        out_.w = w_; out_.h = h_;
        out_.view = view_;
        out_.cursor = 0;
        if (cursor_.image && cursor_.image->hash) {
            const Texture& t = texture_of(*cursor_.image, false);
            out_.cursor = t.handle;
            out_.cursor_source = {0, 0, float(t.w), float(t.h)};
            out_.cursor_dest = {float(cursor_.x), float(cursor_.y), float(cursor_.image->w), float(cursor_.image->h)};
        }
        out_.sides.clear(); out_.scene.clear(); out_.overlay.clear();
        out_.split = 0; out_.live = false;
        if (!picture_) return;
        if (const MenuArt* menu = wide_menu_ ? art_.menu(picture_) : nullptr) {
            const bool scene = pieces(menu->scene, out_.scene), overlay = pieces(menu->overlay, out_.overlay);
            // A live page shows its original pixels until its art is loaded, which is quieter than changing the layout twice.
            if (scene && overlay && (menu->live ? box_.empty() : menu_ready_ && untouched(menu->split))) { out_.split = menu->split; out_.live = menu->live; return; }
            out_.scene.clear(); out_.overlay.clear();
        }
        if (const auto* wide = art_.wide(picture_)) pieces(*wide, out_.sides);
    }
    // Art around or under the picture: all or none, so that it does not appear bit by bit.
    bool pieces(const std::vector<WideArt>& from, std::vector<Side>& out) {
        for (size_t i = 0; i < from.size(); ++i) {
            const WideArt& a = from[i];
            if (const auto it = textures_.find(key_of(a)); it != textures_.end()) {
                it->second.used = ++ticks_;
                out.push_back({it->second.handle, {0, 0, float(it->second.w), float(it->second.h)}, {a.x, a.y, a.w, a.h}});
            } else load_piece(a);
        }
        if (out.size() == from.size()) return true;
        out.clear();
        return false;
    }
    bool copy_of_page(const Cmd& c, uint64_t picture) { // the background of a loading box
        if (c.op != Cmd::Surface || c.x || c.y || c.clip.w() < 800 || c.clip.h() < 600) return false;
        const auto from = surfaces_.find(c.source);
        return from != surfaces_.end() && picture && from->second.page == picture;
    }
    // A box on both sides of the split, which must not be cut. Tooltips are lower and stay for a moment only.
    static bool crosses(const Cmd& c, int split) { return c.clip.l < split - 8 && c.clip.r > split + 8 && c.clip.h() >= 60; }
    // Only the picture itself is visible left of the split. A message box there needs the picture in one piece.
    bool untouched(int split) {
        if (!picture_image_ || picture_image_->hash != picture_ || w_ < split) return false;
        const Image& m = *picture_image_;
        const int rows = std::min(h_, m.h);
        for (int y = 0; y < rows; ++y) if (std::memcmp(frame_.data() + size_t(y) * size_t(w_), m.px.data() + size_t(y) * size_t(m.w), size_t(split) * 2)) return false;
        return true;
    }

    // ---- iso view --------------------------------------------------------------------------------------------------------
    void update_ground(GroundUpdate& u) {
        if (u.drop) {
            if (const auto it = grounds_.find(u.picture); it != grounds_.end()) {
                for (const Handle t : {it->second.plain, it->second.shades, it->second.art}) destroy_texture(t);
                if (it->second.art) log::debug(log::Cat::Resources, "ground {:016x} is given back", it->second.base->hash);
                grounds_.erase(it);
            }
            return;
        }
        Ground& g = grounds_[u.picture];
        if (u.base) {
            destroy_texture(std::exchange(g.art, 0));
            g.base = std::move(u.base);
            g.w = g.base->w; g.h = g.base->h;
            g.palette = g.base->palette;
            decode(*g.base);
            g.px = std::exchange(g.base->px, {});
            g.shade.assign(g.px.size(), 255);
            if (g.plain || g.shades) g.stale.push_back({0, 0, g.w, g.h});
            if (scale_) open_town(g);
            return;
        }
        if (g.px.empty()) return;
        for (int y = 0; y < u.h; ++y) {
            const size_t to = size_t(u.y + y) * size_t(g.w) + size_t(u.x), from = size_t(y) * size_t(u.w);
            for (size_t x = 0; x < size_t(u.w); ++x) { g.px[to + x] = g.palette[u.index[from + x]]; g.shade[to + x] = u.shade[from + x]; }
        }
        if (g.plain || g.shades) g.stale.push_back({u.x, u.y, u.x + u.w, u.y + u.h});
    }
    template <class T> static std::shared_ptr<std::vector<T>> part_of(const std::vector<T>& all, int width, Box b) {
        auto px = std::make_shared<std::vector<T>>(size_t(b.w()) * size_t(b.h()));
        for (int y = b.t; y < b.b; ++y) std::copy_n(all.data() + size_t(y) * size_t(width) + size_t(b.l), b.w(), px->data() + size_t(y - b.t) * size_t(b.w()));
        return px;
    }
    void emit_ground(Ground& g, int sx, int sy, int zoom) {
        const Box all{0, 0, g.w, g.h};
        if (g.art) ++replaced_;
        // Its art is on the way, and nobody sees the town before: no need to give the original to the card for that moment.
        ground_left_out_ = !g.art && !g.plain && view_opens_ && loading_ && pending_.contains(key_of_ground(g));
        if (ground_left_out_) return;
        Handle& own = g.art ? g.shades : g.plain;
        for (const Box& b : g.stale)
            for (const bool shades : {false, true})
                if (const Handle t = shades ? g.shades : g.plain) {
                    GpuOp& o = op(GpuOp::UpdateTexture, t);
                    const auto send = [&](auto px) { o.rect = b.rect(); o.stride = size_t(b.w()) * sizeof((*px)[0]); o.data = std::shared_ptr<const void>(px, px->data()); };
                    if (shades) send(part_of(g.shade, g.w, b));
                    else send(part_of(g.px, g.w, b));
                }
        g.stale.clear();
        if (!own) own = g.art ? new_texture(g.w, g.h, PixelFormat::Grey8, part_of(g.shade, g.w, all), true) : new_texture(g.w, g.h, PixelFormat::RGB565, part_of(g.px, g.w, all), true);
        const Box src = Box{sx, sy, sx + (iso_w_ << zoom), sy + (iso_h_ << zoom)} & all;
        if (src.empty()) return;
        const float f = 1.0f / float(1 << zoom);
        SpriteDraw d;
        d.dest = {float(src.l - sx) * f, float(src.t - sy) * f, float(src.w()) * f, float(src.h()) * f};
        d.source = {float(src.l), float(src.t), float(src.w()), float(src.h())};
        if (g.art) {
            const float kx = float(g.art_w) / float(g.w), ky = float(g.art_h) / float(g.h);
            SpriteDraw a = d;
            a.texture = g.art; a.blend = Blend::Opaque;
            a.source = {d.source.x * kx, d.source.y * ky, d.source.w * kx, d.source.h * ky};
            sprite(iso_layer_, a);
        }
        d.texture = own;
        d.linear = g.art || scale_ < 1 << zoom;
        d.blend = g.art ? Blend::Multiply : Blend::Opaque;
        sprite(iso_layer_, d);
    }
    void iso(IsoBatch& b) {
        batch_start_ = ticks_;
        if (b.opens) { view_opens_ = true; complete_ = false; opened_ = clock::now(); }
        out_.town_began = b.began;
        iso_redraws_ = full_redraws();
        if (waits_since_ != clock::time_point{}) forget_view(after_last_view(), out_.ops.end());    // nobody has shown it
        for (GroundUpdate& u : b.ground) update_ground(u);
        if (iso_w_ != b.w || iso_h_ != b.h || iso_px_.empty()) {
            iso_w_ = b.w; iso_h_ = b.h;
            iso_px_.assign(size_t(b.w) * size_t(b.h), 0);
            if (scale_ && iso_layer_) op(GpuOp::DestroyLayer, iso_layer_);
            if (scale_ && light_texture_) op(GpuOp::DestroyTexture, light_texture_);
            iso_layer_ = light_texture_ = 0;
        }
        if (scale_ && !iso_layer_) iso_layer_ = new_layer(b.w, b.h);
        iso_canvas_ = b.canvas;
        const View v{iso_px_.data(), b.w, b.h, b.w};
        const float f = 1.0f / float(1 << b.zoom);
        // Rooms can be smaller than the view, and a new zoom level starts with a new buffer.
        if (std::exchange(iso_zoom_, b.zoom) != b.zoom || (!b.cmds.empty() && b.cmds.front().op != Cmd::Ground)) {
            std::fill(iso_px_.begin(), iso_px_.end(), uint16_t(0));
            SpriteDraw d;
            d.color = 0xff000000u; d.blend = Blend::Opaque; d.dest = {0, 0, float(b.w), float(b.h)};
            if (scale_) sprite(iso_layer_, d);
        }
        for (const Cmd& c : b.cmds) {
            if (c.op == Cmd::Ground) {
                const auto it = grounds_.find(c.source);
                if (it == grounds_.end() || !it->second.base) continue;
                Ground& g = it->second;
                const int step = 1 << b.zoom, first = std::max(0, (step - 1 - c.x) >> b.zoom), last = std::min(b.w, (g.w - c.x + step - 1) >> b.zoom);
                for (int y = 0; y < b.h && first < last; ++y) {
                    const int gy = c.y + (y << b.zoom);
                    if (gy < 0 || gy >= g.h) continue;
                    uint16_t* const to = iso_px_.data() + size_t(y) * size_t(b.w);
                    const uint16_t* const from = g.px.data() + size_t(gy) * size_t(g.w) + c.x;
                    if (step == 1) std::memcpy(to + first, from + first, size_t(last - first) * 2);
                    else for (int x = first; x < last; ++x) to[x] = from[x << b.zoom];
                }
                if (scale_) emit_ground(g, c.x, c.y, b.zoom);
                continue;
            }
            decode(*c.image);
            draw_iso(v, *c.image, c.x, c.y, b.zoom, c.op);
            if (!scale_ || c.op == Cmd::Reveal || !c.image->hash) continue;
            const Texture& t = texture_of(*c.image, true);  // also of what lies just outside, so its art is there when it comes into the view
            if (c.x >= b.w << b.zoom || c.y >= b.h << b.zoom) continue;
            if (t.replaced()) ++replaced_;
            SpriteDraw d;
            d.texture = t.handle;
            d.source = {0, 0, float(t.w), float(t.h)};
            d.dest = {float(c.x) * f, float(c.y) * f, float(c.image->w) * f, float(c.image->h) * f};
            d.linear = t.replaced() || scale_ < 1 << b.zoom;
            sprite(iso_layer_, d);
        }
        const auto wrong = differences(v, b.color.data(), b.w, {});
        uint64_t pixels = 0;
        for (const Box& d : wrong) {
            pixels += uint64_t(d.w() * d.h());
            std::string who;
            for (auto c = b.cmds.rbegin(); c != b.cmds.rend() && who.size() < 300; ++c)
                if (c->image && !(Box{c->x >> b.zoom, c->y >> b.zoom, (c->x + c->image->w) >> b.zoom, (c->y + c->image->h) >> b.zoom} & d).empty()) who += describe(*c);
            report(std::format("iso view zoom {}: {},{} {}x{} differs; drawn there:{}", b.zoom, d.l, d.t, d.w(), d.h(), who));
            for (int y = d.t; y < d.b; ++y) std::memcpy(iso_px_.data() + y * b.w + d.l, b.color.data() + y * b.w + d.l, size_t(d.w()) * 2);
            if (scale_) upload_view(iso_layer_, v, d);
        }
        if (scale_) { emit_light(b); trim(); }
        std::lock_guard l(g_queue.mutex);
        ++g_queue.stats.iso_frames;
        g_queue.stats.fallbacks += wrong.size();
        g_queue.stats.fallback_pixels += pixels;
        g_queue.stats.replaced += std::exchange(replaced_, 0);
    }
    void emit_light(IsoBatch& b) {
        SpriteDraw d;
        d.blend = Blend::Multiply;
        d.dest = {0, 0, float(b.w), float(b.h)};
        if (std::all_of(b.light.begin(), b.light.end(), [l = b.light[0]](uint8_t v) { return v == l; })) {
            d.color = light_rgba(b.light[0]);
            light_.clear();                     // the texture may never get what it was to hold: the views before this one can be left out
        } else {
            // While the view stands still only the shadows of people move. Of the views that wait only the last one stays, so each has all of its light.
            const size_t w = size_t(b.w);
            int top = 0, bottom = b.h;
            if (light_texture_ && light_.size() == b.light.size() && waits_since_ == clock::time_point{}) {
                const auto same = [&](int y) { return std::memcmp(light_.data() + size_t(y) * w, b.light.data() + size_t(y) * w, w) == 0; };
                while (top < bottom && same(top)) ++top;
                while (top < bottom && same(bottom - 1)) --bottom;
            }
            if (top < bottom) {
                const auto from = b.light.begin() + long(size_t(top) * w);
                auto px = std::make_shared<std::vector<uint32_t>>(size_t(bottom - top) * w);
                std::transform(from, from + long(px->size()), px->begin(), light_rgba);
                if (!light_texture_) light_texture_ = new_texture(b.w, b.h, PixelFormat::RGBA8, px, false);
                else {
                    GpuOp& o = op(GpuOp::UpdateTexture, light_texture_);
                    o.rect = {0, top, b.w, bottom - top}; o.stride = w * 4; o.data = std::shared_ptr<const void>(px, px->data());
                }
            }
            light_ = std::move(b.light);
            d.texture = light_texture_;
            d.source = {0, 0, float(b.w), float(b.h)};
            d.linear = false;
        }
        sprite(iso_layer_, d);
    }

    Options options_;
    Art art_;
    int scale_ = 0;                 // 0 = no player, only the reference check runs
    int paused_scale_ = 0;          // of a player that does not run at the moment
    std::vector<Handle> left_on_card_; // textures of grounds that have closed meanwhile
    Batch out_;
    Handle handles_ = 0;
    uint64_t serial_ = 0, ticks_ = 0, batch_start_ = 0, b_count_ = 0, replaced_ = 0;
    std::unordered_map<uint64_t, Texture> textures_;
    std::vector<uint64_t> passing_; // textures that only this batch needs
    std::vector<std::pair<uint64_t, std::weak_ptr<const Pixels>>> patches_; // textures of pixels that are drawn as long as a surface has them
    uint64_t art_generation_ = 0;
    std::unordered_map<uint64_t, Pending> pending_;
    std::set<uint64_t> sides_of_;
    size_t texture_bytes_ = 0;      // with all levels
    std::array<size_t, 4> kind_bytes_{};
    std::unordered_map<uint32_t, Surface> surfaces_;
    std::unordered_map<uint32_t, Ground> grounds_;
    int w_ = 0, h_ = 0;
    std::vector<uint16_t> frame_;
    Handle frame_layer_ = 0;
    Cmd cursor_;
    int loading_ = 0, ahead_now_ = 0; // files requested and not yet here: that something waits for, and others
    std::vector<std::pair<uint64_t, std::string>> ahead_; // to be loaded, from the end
    bool loads_ahead_ = true, is_loading_ahead_ = false;
    Card card_;
    size_t budget_ = kTextureBudget;
    bool first_ = true;             // no page was shown with its art so far
    bool complete_ = false;         // the page on the screen was
    bool scene_comes_ = false;      // the game is about to draw a page with a scene
    bool ground_left_out_ = false;  // the view was drawn without the ground, because its art was not there yet
    bool view_opens_ = false;       // a town or restaurant has opened, and its first picture is not on the screen yet
    uint32_t iso_redraws_ = 0, view_redraws_ = 0; // full_redraws() when the view was drawn: on its layer, and that on the screen
    game::View view_;
    bool redraw_expected_ = false;  // art has come that is not in the picture yet
    clock::time_point waits_since_{}, opened_{};
    uint64_t picture_ = 0;          // last full-screen picture
    ImagePtr picture_image_;
    Box box_;                       // last one that crosses the split of a live menu
    bool wide_menu_ = false;        // the window has room for the split menu
    bool menu_ready_ = false;       // the picture and what was drawn on it since used the art for that layout
    int iso_w_ = 0, iso_h_ = 0, iso_zoom_ = -1;
    uint32_t iso_canvas_ = 0;       // the canvas that iso_layer_ stands for
    std::vector<uint16_t> iso_px_;
    Handle iso_layer_ = 0, light_texture_ = 0;
    std::vector<uint8_t> light_;    // what light_texture_ holds
};
} // namespace

bool start_replay(const Options& o) {
    if (g_alive.exchange(true)) return false;
    g_thread = std::jthread([o](std::stop_token s) { Replay(o).run(s); });
    return true;
}
bool replay_alive() { return g_alive; }
void replace_image(uint64_t hash, std::string file) { std::lock_guard l(g_queue.mutex); g_queue.replacements.emplace_back(hash, std::move(file)); }
void submit(UiBatch&& b) {
    {
        std::unique_lock l(g_queue.mutex);
        g_queue.drained.wait_for(l, std::chrono::milliseconds(100), [] { return g_queue.work.size() < 24; });
        g_queue.work.emplace_back(std::move(b));
    }
    g_queue.wake.notify_one();
}
void submit(IsoBatch&& b) {
    { std::lock_guard l(g_queue.mutex); g_queue.work.emplace_back(std::move(b)); }
    g_queue.wake.notify_one();
}
void attach(int scale, bool wide_menu, size_t budget, bool ahead, Card card) {
    { std::lock_guard l(g_queue.mutex); g_queue.attach = scale; g_queue.wide_menu = wide_menu; g_queue.budget = budget; g_queue.ahead = ahead; g_queue.card = card; g_queue.out.clear(); }
    g_queue.wake.notify_one();
}
void detach() { attach(-1); }
std::vector<Batch> take_batches() {
    std::vector<Batch> out;
    { std::lock_guard l(g_queue.mutex); out.swap(g_queue.out); }
    if (!out.empty()) g_queue.wake.notify_one();
    return out;
}
Stats recorder_stats() { std::lock_guard l(g_queue.mutex); return g_queue.stats; }
void add_record_time(double ms, uint64_t draws, uint64_t uploads) {
    std::lock_guard l(g_queue.mutex);
    Stats& s = g_queue.stats;
    s.record_ms += (ms - s.record_ms) / 16;
    s.draws += draws; s.uploads += uploads;
}
std::vector<uint16_t> take_buffer(size_t n) {
    std::vector<uint16_t> v;
    { std::lock_guard l(g_queue.mutex); if (!g_queue.spare.empty()) { v = std::move(g_queue.spare.back()); g_queue.spare.pop_back(); } }
    v.resize(n);
    return v;
}
} // namespace pc2::mirror
