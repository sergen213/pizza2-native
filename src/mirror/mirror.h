#pragma once
// High-resolution mirror of the game's software drawing (docs/draw-hooks.md). Hooks on the drawing functions record
// what is drawn, in order, per destination; a worker thread replays it in software at the original size and checks the
// result against the guest's own picture, and turns it into GPU operations that the main thread runs on layers of
// `scale` times the guest resolution, using replacement art where available. The original code always runs too, so
// guest state and pixel reads are unaffected. Whatever the replay does not reproduce is uploaded from the guest's pixels.
//
// Replacement art: <art_dir>/index.json and PNG files, or .bc7 and .bc1 files made of them by tools/art/bc7 (formats/blocks.h).
//   {"schema": 1,
//    "images": {"<hash>": {"file": "ab/<hash>.png", "scale": 4, "w": 62, "h": 251, "name": "mauerbogen.spr"}},
//    "glyphs": {"<hash>": {"file": "..."}},
//    "grounds": {"<hash>": {"file": "..."}},
//    "towns":  {"<hash of a ground>": ["<hash of an image>", ...]},
//    "wide":   {"<hash>": [{"file": "...", "rect": [x, y, w, h]}]},
//    "menus":  {"<hash>": {"split": 596, "live": true, "scene": [as wide], "overlay": [as wide], "replace": {"<hash>": "file"}}},
//    "scenes": {"<name>": [{"file": "...", "base": "...", "rect": [x, y, w, h]}]},
//    "pages":  ["<file>", ...]}
// <hash> is formats::content_hash (glyphs: mirror::glyph_hash in art.h) as 16 hexadecimal digits. Only "file" and "rect"
// are required. PNGs have straight alpha and any size; they cover the rectangle of the original image. "wide" lists art
// around a full-screen picture, placed in guest pixels relative to that picture. "scenes" are backgrounds the game draws
// itself on wide pages (game::SceneArt): "base" has the size of the rectangle and is a PNG, "file" replaces it on the GPU. "pages" lists
// large pictures that are only loaded when they are shown and dropped again after some other pages; all else is loaded ahead and stays.
// An image with "object": true stands in a town. Those that "towns" lists for a city come and go with it, the others when they are seen; all of them have a limit.
// "grounds" are the streets of the cities, without the shadows that the game bakes into them; one is loaded with its city and given back with it.
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "game/game.h"
#include "renderer/canvas.h"

namespace pc2::mirror {
struct Options {
    std::filesystem::path art_dir;                    // may be empty or missing: original pixels only
    int screen_width = 800, screen_height = 600;
    bool verify = false;                              // log every difference between replay and guest picture (also: PC2_MIRROR_VERIFY=1)
    std::function<void()> on_ready;                   // worker thread: Player::update() has something new
};
// After the game image is loaded and before it starts. Fails without changing anything when the code is not the known version.
bool install(const Options&, std::string& error);

// Guest thread: called by DirectDraw when the primary changed; publishes everything recorded so far as one frame.
void publish_frame(const uint16_t* pixels, int width, int height, int pitch, const game::View& = {}); // pitch in pixels

// Any thread, after install(). The small pictures of a scene, or nothing when the pack lacks one of its files.
struct ScenePicture { int x = 0, y = 0, w = 0, h = 0; std::vector<uint16_t> pixels; };
std::vector<ScenePicture> scene(const std::string& name);

struct Stats {
    uint64_t frames = 0, iso_frames = 0, draws = 0, replaced = 0; // recorded draws, and those shown with replacement art
    uint64_t uploads = 0;                             // rectangles taken from guest pixels by design (films, raw writers)
    uint64_t fallbacks = 0;                           // rectangles corrected because the replay differed
    uint64_t fallback_pixels = 0;
    double record_ms = 0, worker_ms = 0, replay_ms = 0; // recent averages: guest thread per frame, worker per frame, update()
    std::string mismatch;                             // last difference
};
Stats recorder_stats();                               // any thread, also without a Player

// Main thread. At most one at a time; a new one starts from the current guest picture.
class Player {
public:
    // wide_menu: the window is wider than 4:3, so menus with a "menus" entry in the art pack may be split.
    Player(Canvas&, int scale, bool wide_menu = false);
    ~Player();
    // Runs newly published work; returns the screen layer (0 = nothing yet). A town or restaurant that the game began to draw after newest_town
    // (steady clock, ns) waits for a later call, and all that came after it.
    LayerId update(int64_t newest_town = INT64_MAX);
    bool waits() const;                               // something does
    bool starts_again() const;                        // the card had no room: update() has to be called for some more presents
    // What the last update() brought: another picture, and when the game began to draw the town or restaurant in it, 0 = not anew.
    bool has_new_picture() const;
    int64_t new_town_began() const;
    struct Town { int64_t began, ready; };            // ready: its picture could be shown
    const std::vector<Town>& arrived() const;         // since the update() before, also those that wait
    bool starts() const;                              // wait for the first picture instead of showing the original
    int requested_scale() const;                     // window setting, unchanged by allocation failures
    int scale() const;                               // actual replay scale, 0 when limited to the original picture
    const game::View& view() const;                   // of the picture that update() returned: a page can wait for its art
    Stats stats() const;
    // Art around the full-screen picture now shown; empty for other screens. dest is in guest pixels.
    struct Backdrop { TextureId texture = 0; RectF source; RectF dest; };
    std::vector<Backdrop> backdrop() const;
    // Split menu: `scene` replaces the picture and its surroundings; the layer from column `split` on and `overlay` (in
    // picture coordinates) belong at the right edge of the window. live: the layer left of the split is shown on the
    // scene as well. split = 0: show the layer in one piece.
    struct Menu { int split = 0; bool live = false; std::vector<Backdrop> scene, overlay; };
    Menu menu() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace pc2::mirror
