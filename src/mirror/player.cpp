// Main thread: runs the replay's operations on a Canvas.
#include "core/log.h"
#include "mirror/internal.h"
#include <algorithm>
#include <chrono>
#include <deque>
#include <unordered_map>
#include <utility>

namespace pc2::mirror {
struct Player::Impl {
    Canvas& canvas;
    const int requested_scale;
    int scale = requested_scale;
    std::unordered_map<Handle, TextureId> textures{};
    std::unordered_map<Handle, LayerId> layers{};
    Batch state{};                  // of the last Show; ops and sprites unused
    LayerId last = 0;               // of the layers before the present ones: stays until there is another picture
    LayerId composed = 0, result = 0; // composed: the screen with the sprite cursor on it
    int composed_w = 0, composed_h = 0;
    int cursor_failures = 0;
    bool fallback = false;
    double ms = 0;
    bool wide_menu = false;
    std::deque<Batch> waiting{};
    std::vector<Town> arrived{};
    int64_t arrives = 0;            // a town whose picture has not arrived yet
    int64_t town_is_drawn = 0;      // since the last picture
    bool new_picture = false;       // these two: by the last update()
    int64_t new_town = 0;
    size_t budget = kTextureBudget;
    bool ahead = true;
    // When the card has no room for a picture, all are given back and the replay starts again. A few frames later: until then the card uses them.
    static constexpr int kFramesUntilFree = 8;
    static constexpr size_t kLeastBudget = size_t(256) << 20;
    static constexpr std::chrono::seconds kFirstPause{2}, kLongestPause{64};
    bool refused = false;
    int restart_in = 0;
    std::chrono::seconds pause = kFirstPause;
    std::chrono::steady_clock::time_point no_restart_before{};

    void make_room() {
        const auto now = std::chrono::steady_clock::now();
        if (!canvas.lost() && now < no_restart_before) return;  // later, also when nothing is refused any more: pictures are missing
        refused = false;
        if (canvas.lost()) return;
        if (now > no_restart_before + kLongestPause) pause = kFirstPause;
        log::warn(log::Cat::Renderer, "the graphics card takes no more pictures ({} are there): all are loaded anew", textures.size());
        for (const auto& [h, t] : textures) canvas.destroy_texture(t);
        textures.clear();
        budget = std::max(budget / 2, kLeastBudget);
        ahead = false;                                          // only what is seen
        restart_in = kFramesUntilFree;
        no_restart_before = now + pause;
        pause = std::min(pause * 2, kLongestPause);
    }
    void forget_last() { if (last) canvas.destroy_layer(std::exchange(last, 0)); }
    void forget_composed() {
        if (composed) canvas.destroy_layer(std::exchange(composed, 0));
        cursor_failures = 0;
    }
    void start() {
        Card card{{canvas.takes_blocks(BlockFormat::Bc7), canvas.takes_blocks(BlockFormat::Bc1)}};
        if (const uint32_t side = canvas.stats().largest_texture) card.side = int(side);
        attach(scale, wide_menu, budget, ahead, card);
    }
    void fetch();
    void clear() {
        for (const auto& [h, t] : textures) canvas.destroy_texture(t);
        for (const auto& [h, l] : layers) canvas.destroy_layer(l);
        textures.clear(); layers.clear();
        forget_last();
        forget_composed();
        state = {};
        result = 0;
    }
    void layer_failed() {
        // The replay has already assigned this handle. No later batch can repair the missing layer.
        detach();
        clear();
        waiting.clear();
        arrived.clear();
        arrives = town_is_drawn = new_town = 0;
        new_picture = refused = ahead = false;
        // Give even a player starting at 1x one retry after releasing the old resources.
        if (canvas.lost() || (scale == 1 && fallback)) scale = 0;
        else scale = std::max(1, scale - 1);
        fallback = true;
        if (scale) {
            log::warn(log::Cat::Renderer, "cannot allocate a replay layer; restarting at {}x", scale);
            restart_in = kFramesUntilFree;
        } else log::warn(log::Cat::Renderer, "cannot allocate a replay layer; showing the original picture");
    }
    TextureId texture(Handle h) const { const auto i = textures.find(h); return i == textures.end() ? 0 : i->second; }
    LayerId layer(Handle h) const { const auto i = layers.find(h); return i == layers.end() ? 0 : i->second; }

    std::vector<Backdrop> placed(const std::vector<Side>& sides) const {
        std::vector<Backdrop> out;
        for (const Side& s : sides) if (const TextureId t = texture(s.texture)) out.push_back({t, s.source, s.dest});
        return out;
    }

    // The game shows its screen again and again, also when it has drawn nothing.
    bool changes(const Batch& b) const {
        if (b.ops.size() != 1 || b.reset || b.new_layers || last) return true;      // more than the Show
        const auto same = [](const std::vector<Side>& x, const std::vector<Side>& y) { return std::ranges::equal(x, y, {}, &Side::texture, &Side::texture); };
        const RectF &x = b.cursor_dest, &y = state.cursor_dest;
        return b.screen != state.screen || b.cursor != state.cursor || x.x != y.x || x.y != y.y || b.w != state.w || b.h != state.h || b.view != state.view || b.split != state.split ||
               b.live != state.live || !same(b.sides, state.sides) || !same(b.scene, state.scene) || !same(b.overlay, state.overlay);
    }
    bool run(Batch& b) {
        if (b.reset) clear();
        if (b.new_layers) {
            const LayerId screen = layer(state.screen);
            if (screen) forget_last();
            for (const auto& [h, l] : layers) if (l != screen) canvas.destroy_layer(l);
            layers.clear();
            if (screen) last = screen;
        }
        std::vector<SpriteDraw> draws;
        for (const GpuOp& o : b.ops) switch (o.kind) {
            case GpuOp::CreateTexture:
                if (o.blocks) {
                    if (const TextureId t = canvas.create_compressed_texture(o.rect.w, o.rect.h, o.block_format, {static_cast<const std::byte*>(o.data.get()), o.blocks})) textures[o.a] = t;
                    else refused = true;
                    break;
                }
                if (const TextureId t = canvas.create_texture(o.rect.w, o.rect.h, o.format, o.flag)) textures[o.a] = t;
                else { refused = true; break; }
                [[fallthrough]];
            case GpuOp::UpdateTexture: if (const TextureId t = texture(o.a)) canvas.update_texture(t, o.rect, o.data.get(), o.stride); break;
            case GpuOp::DestroyTexture: if (const TextureId t = texture(o.a)) canvas.destroy_texture(t); textures.erase(o.a); break;
            case GpuOp::CreateLayer:
                if (const LayerId l = canvas.create_layer(o.rect.w, o.rect.h, scale)) layers[o.a] = l;
                else return false;
                break;
            case GpuOp::DestroyLayer: canvas.destroy_layer(layer(o.a)); layers.erase(o.a); break;
            case GpuOp::Upload: canvas.upload_layer(layer(o.a), o.rect, o.data.get(), o.stride, PixelFormat::RGB565, o.flag); break;
            case GpuOp::Copy: if (const LayerId from = layer(o.b)) canvas.copy_layer(layer(o.a), o.x, o.y, from, o.rect); break;
            case GpuOp::Draw:
                draws.clear();
                for (uint32_t i = 0; i < o.count; ++i) {
                    SpriteDraw d = b.sprites[o.first + i];
                    if (d.texture && !(d.texture = texture(d.texture))) continue; // never a solid box for a missing image
                    draws.push_back(d);
                }
                canvas.draw(layer(o.a), draws);
                break;
            case GpuOp::Show: break;
        }
        if (b.town_began) town_is_drawn = b.town_began;
        if (!b.shown) return true;
        new_picture |= changes(b);
        if (town_is_drawn) new_town = std::exchange(town_is_drawn, 0);
        b.ops.clear(); b.sprites.clear();
        state = std::move(b);
        forget_last();
        return true;
    }
    void compose() {
        result = last ? last : layer(state.screen);
        const TextureId cursor = state.cursor ? texture(state.cursor) : 0;
        if (!result || !cursor || composed_w != state.w || composed_h != state.h) forget_composed();
        if (!result || !cursor) return;
        if (!composed) {
            // Keep the screen intact. Retry once, then wait for a new cursor session or size.
            if (cursor_failures >= 2) return;
            composed = canvas.create_layer(composed_w = state.w, composed_h = state.h, scale);
            if (!composed) { ++cursor_failures; return; }
            cursor_failures = 0;
            new_picture = true;
        }
        canvas.copy_layer(composed, 0, 0, result, {0, 0, state.w, state.h});
        SpriteDraw d;
        d.texture = cursor; d.source = state.cursor_source; d.dest = state.cursor_dest;
        canvas.draw(composed, {&d, 1});
        result = composed;
    }
};

void Player::Impl::fetch() {
    arrived.clear();
    for (Batch& b : take_batches()) {
        if (b.town_began) arrives = b.town_began;
        if (b.shown && arrives) arrived.push_back({std::exchange(arrives, 0), b.ready});
        waiting.push_back(std::move(b));
    }
}
Player::Player(Canvas& c, int scale, bool wide_menu) : impl_(new Impl{c, std::max(scale, 1)}) {
    impl_->wide_menu = wide_menu;
    // For a pack of PNG files, which can need nearly 2 GiB. The replay takes less for one that lists its pages.
    if (const uint64_t memory = c.stats().memory_bytes) impl_->budget = size_t(std::clamp<uint64_t>(memory / 3, uint64_t(683) << 20, uint64_t(2048) << 20));
    impl_->start();
}
Player::~Player() {
    detach();
    impl_->clear();
}
LayerId Player::update(int64_t newest_town) {
    impl_->new_picture = false;
    impl_->new_town = 0;
    if (!impl_->scale) return 0;
    impl_->fetch();
    auto& batches = impl_->waiting;
    if (impl_->restart_in) {                        // what comes meanwhile is void
        batches.clear();
        if (!--impl_->restart_in) impl_->start();
        return impl_->result;
    }
    if (impl_->refused) impl_->make_room();
    if (impl_->restart_in) return impl_->result;
    if (batches.empty() || batches.front().town_began > newest_town) {
        if (impl_->cursor_failures == 1) impl_->compose();
        return impl_->result;
    }
    const auto begin = std::chrono::steady_clock::now();
    for (; !batches.empty() && batches.front().town_began <= newest_town; batches.pop_front()) {
        if (!impl_->run(batches.front())) {
            impl_->layer_failed();
            return 0;
        }
    }
    impl_->compose();
    if (impl_->refused) impl_->make_room();
    impl_->ms += (std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count() - impl_->ms) / 16;
    return impl_->result;
}
bool Player::waits() const { return !impl_->waiting.empty() || impl_->restart_in || impl_->cursor_failures == 1; }
bool Player::starts_again() const { return impl_->restart_in; }
const std::vector<Player::Town>& Player::arrived() const { return impl_->arrived; }
bool Player::has_new_picture() const { return impl_->new_picture; }
int64_t Player::new_town_began() const { return impl_->new_town; }
bool Player::starts() const { return !impl_->result && !impl_->fallback && replay_alive(); }
int Player::requested_scale() const { return impl_->requested_scale; }
int Player::scale() const { return impl_->scale; }
const game::View& Player::view() const { return impl_->state.view; }
Stats Player::stats() const { Stats s = recorder_stats(); s.replay_ms = impl_->ms; return s; }
std::vector<Player::Backdrop> Player::backdrop() const {
    return impl_->placed(impl_->state.sides);
}
Player::Menu Player::menu() const {
    if (!impl_->state.split) return {};
    return {impl_->state.split, impl_->state.live, impl_->placed(impl_->state.scene), impl_->placed(impl_->state.overlay)};
}
} // namespace pc2::mirror
