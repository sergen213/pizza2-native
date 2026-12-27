// Makes the art pack for a release out of a PNG pack: BC7, and BC1 for the grounds of the cities, for the graphics card, compressed with zstd.
#include <algorithm>
#include <atomic>
#include <charconv>
#include <fstream>
#include <map>
#include <mutex>
#include <nlohmann/json.hpp>
#include <print>
#include <set>
#include <thread>
#include "encode.h"
#include "mirror/art.h"

namespace fs = std::filesystem;
using namespace pc2;
namespace {
constexpr const char* kUsage = "usage: pc2-art-bc7 [--threads N] [--least DECIBELS] [--report FILE] PNG_PACK NEW_PACK\n"
                               "  --least    a picture that comes out worse stays a PNG file (default 36)\n"
                               "  --report   one line for each picture: decibels, worst block, width, height, file\n";
// A page is only loaded when it is shown (mirror.h). What towns are made of has to be there before.
constexpr int kPagePixels = 2'000'000;
bool part_of_a_town(const std::string& name) { return name.contains("/bg00"); } // side bar and status bar are cut out of these

// BC1 at three times the size of the original looks better than BC7 at 2.5 times, which needs more room (docs/mirror.md). Its limit is lower for that reason.
constexpr double kLeastGround = 30;
// Leaves and roof tiles are noise to the measure. As pixels they would take four times the room, in a town where hundreds of pictures are on the card.
constexpr double kLeastObject = 30;
struct Picture { bool page = true, ground = false; double least = 100; };
// Every "file", and the pictures of "replace", which are plain names. "base" pictures are read by the game itself and stay as they are.
template <class F> void each_file(nlohmann::json& j, F&& use) {
    if (j.is_array()) for (auto& e : j) each_file(e, use);
    if (!j.is_object()) return;
    for (auto& [key, value] : j.items()) {
        if (key == "file" && value.is_string()) use(value, j);
        else if (key == "replace" && value.is_object()) for (auto& e : value) { if (e.is_string()) use(e, j); else each_file(e, use); }
        else each_file(value, use);
    }
}
bool take_over(const fs::path& from, const fs::path& to) {
    std::error_code ec;
    fs::create_directories(to.parent_path(), ec);
    return fs::copy_file(from, to, ec);
}
} // namespace

int main(int argc, char** argv) {
    unsigned threads = std::max(1u, std::thread::hardware_concurrency());
    double least = 36;
    fs::path report;
    std::vector<fs::path> paths;
    for (int i = 1; i < argc; ++i) {
        const std::string_view a = argv[i], value = i + 1 < argc ? argv[i + 1] : "";
        const auto number = [&](auto& n) { ++i; return std::from_chars(value.data(), value.data() + value.size(), n).ec == std::errc(); };
        if (a == "--threads" ? number(threads) && threads : a == "--least" ? number(least) : a == "--report" ? !(report = argv[++i] ? argv[i] : "").empty() : !a.starts_with("--")) {
            if (!a.starts_with("--")) paths.emplace_back(a);
        } else { std::print(stderr, "{}", kUsage); return 2; }
    }
    if (paths.size() != 2) { std::print(stderr, "{}", kUsage); return 2; }
    const fs::path from = paths[0], to = paths[1];
    if (fs::exists(to)) { std::println(stderr, "{} is already there", to.string()); return 1; }

    std::ifstream in(from / "index.json");
    nlohmann::json index = nlohmann::json::parse(in, nullptr, false);
    if (index.is_discarded() || !index.is_object() || index.value("schema", 0) != 1) { std::println(stderr, "{} is not an art pack", from.string()); return 1; }
    std::map<std::string, Picture> pictures;
    each_file(index, [&](const nlohmann::json& file, const nlohmann::json& entry) {
        Picture& p = pictures[file.get<std::string>()];
        p.page &= !part_of_a_town(entry.value("name", "")) && !entry.value("object", false);
        p.least = std::min(p.least, entry.value("object", false) ? kLeastObject : 100.0);
    });
    if (index.contains("grounds")) each_file(index["grounds"], [&](const nlohmann::json& file, const nlohmann::json&) { pictures[file.get<std::string>()] = {.page = false, .ground = true, .least = kLeastGround}; });

    std::vector<std::pair<const std::string, Picture>*> work;
    for (auto& p : pictures) work.push_back(&p);
    std::atomic<size_t> next = 0, failed = 0;
    std::mutex mutex;
    struct Row { formats::BlockPicture size; art::Difference difference; bool blocks; };
    std::map<std::string, Row> rows;
    const auto run = [&] {
        for (size_t i; (i = next++) < work.size();) {
            const auto& [name, picture] = *work[i];
            formats::Image image;
            std::string error;
            Row row{};
            if (!mirror::read_png(from / name, image, error)) { std::println(stderr, "{}: {}", name, error); ++failed; continue; }
            formats::BlockPicture blocks = art::encode_blocks(image, picture.ground ? BlockFormat::Bc1 : BlockFormat::Bc7);
            row.difference = art::compare(image, blocks);
            row.blocks = row.difference.psnr >= std::min(least, picture.least);
            std::error_code ec;
            const fs::path target = to / fs::path(name).replace_extension(picture.ground ? ".bc1" : ".bc7");
            fs::create_directories(target.parent_path(), ec);
            if (row.blocks ? !formats::write_blocks(target, blocks, 19, error) : !take_over(from / name, to / name)) { std::println(stderr, "{}: {}", name, error.empty() ? "cannot be copied" : error); ++failed; continue; }
            blocks.levels.reset();
            row.size = std::move(blocks);
            const std::lock_guard lock(mutex);
            rows[name] = std::move(row);
            if (rows.size() % 100 == 0) std::println("{} of {}", rows.size(), work.size());
        }
    };
    {
        std::vector<std::jthread> pool;
        for (unsigned i = 0; i < threads; ++i) pool.emplace_back(run);
    }
    if (failed) return 1;

    std::set<std::string> pages, bases;
    each_file(index, [&](nlohmann::json& file, const nlohmann::json& entry) {
        const std::string name = file.get<std::string>();
        const Row& row = rows.at(name);
        if (row.blocks) file = fs::path(name).replace_extension(pictures.at(name).ground ? ".bc1" : ".bc7").string();
        if (pictures.at(name).page && row.size.width * row.size.height >= kPagePixels) pages.insert(file.get<std::string>());
        if (entry.contains("base")) bases.insert(entry["base"].get<std::string>());
    });
    for (const std::string& name : bases) if (!take_over(from / name, to / name)) { std::println(stderr, "{}: cannot be copied", name); return 1; }
    index["pages"] = pages;
    std::ofstream(to / "index.json") << index.dump();

    if (!report.empty()) {
        std::ofstream out(report);
        for (const auto& [name, r] : rows) out << std::format("{:.2f} {:.2f} {} {} {} {}\n", r.difference.psnr, r.difference.worst_block, r.size.width, r.size.height, !r.blocks ? "png" : pictures.at(name).ground ? "bc1" : "bc7", name);
    }
    std::println("{}: {} pictures, {} of them stay PNG, {} pages, {} small copies", to.string(), rows.size(), std::ranges::count_if(rows, [](const auto& r) { return !r.second.blocks; }), pages.size(), bases.size());
    return 0;
}
