#pragma once
// Replacement art: index.json lookup and reading of the pictures on background threads.
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "formats/blocks.h"
#include "formats/sprite.h"

namespace pc2::mirror {
// Key of a font glyph: width and height in pixels and the encoded .fnt data. bytes receives the encoded length.
uint64_t glyph_hash(int width, int height, const uint8_t* data, size_t size, size_t* bytes = nullptr);

struct WideArt { std::string file; float x = 0, y = 0, w = 0, h = 0; };
// A menu picture whose controls, from column `split` on, move to the right edge of a wide window (mirror.h).
struct MenuArt { int split = 0; bool live = false; std::vector<WideArt> scene, overlay; std::vector<std::pair<uint64_t, std::string>> replace; };
struct SceneArt { WideArt art; std::string base; };
struct ArtPicture {
    formats::Image image;
    formats::BlockPicture blocks; // one of them, or none when the file could not be read
    uint64_t generation = 0;
};

class Art {
public:
    using Done = std::function<void(uint64_t key, ArtPicture)>; // called on a loader thread
    ~Art();
    bool open(const std::filesystem::path& dir, Done, std::string& error); // false: no usable index
    const std::string* image(uint64_t hash) const { return find(images_, hash); }
    const std::string* glyph(uint64_t hash) const { return find(glyphs_, hash); }
    const std::string* ground(uint64_t hash) const { return find(grounds_, hash); }
    const std::vector<WideArt>* wide(uint64_t hash) const { const auto i = wide_.find(hash); return i == wide_.end() ? nullptr : &i->second; }
    const MenuArt* menu(uint64_t hash) const { const auto i = menus_.find(hash); return i == menus_.end() ? nullptr : &i->second; }
    const std::string* menu_image(uint64_t hash) const { return find(menu_images_, hash); } // used instead of image() in that layout
    const std::unordered_map<uint64_t, std::string>& images() const { return images_; }
    const std::unordered_map<uint64_t, MenuArt>& menus() const { return menus_; }
    void add_image(uint64_t hash, std::string file) { images_[hash] = std::move(file); }
    bool is_page(const std::string& file) const { return pages_.contains(file); }
    bool is_object(const std::string& file) const { return objects_.contains(file); }
    const std::vector<uint64_t>* town(uint64_t ground) const { const auto i = towns_.find(ground); return i == towns_.end() ? nullptr : &i->second; }
    bool has_pages() const { return !pages_.empty(); }
    // as_pixels: never blocks. side: a larger picture comes without its largest levels, or not at all when it has none; 0 = no limit.
    void request(uint64_t key, const std::string& file, bool as_pixels, int side = 0);
    // Drops queued reads. Reads already started still call Done with the old generation.
    uint64_t discard_requests();
    size_t size() const { return images_.size() + glyphs_.size() + grounds_.size(); }

private:
    using Map = std::unordered_map<uint64_t, std::string>;
    static const std::string* find(const Map& m, uint64_t h) { const auto i = m.find(h); return i == m.end() ? nullptr : &i->second; }
    void run(std::stop_token);
    std::filesystem::path dir_;
    Map images_, glyphs_, grounds_, menu_images_;
    std::unordered_set<std::string> pages_, objects_;
    std::unordered_map<uint64_t, std::vector<uint64_t>> towns_;
    std::unordered_map<uint64_t, MenuArt> menus_;
    std::unordered_map<uint64_t, std::vector<WideArt>> wide_;
    Done done_;
    std::mutex mutex_;
    std::condition_variable_any wake_;
    struct Job { uint64_t key; std::string file; bool as_pixels; int side; };
    std::deque<Job> queue_;
    uint64_t generation_ = 0;
    std::vector<std::jthread> threads_;
};
std::map<std::string, std::vector<SceneArt>> read_scenes(const std::filesystem::path& dir); // the index's "scenes"
bool read_png(const std::filesystem::path&, formats::Image&, std::string& error);
} // namespace pc2::mirror
