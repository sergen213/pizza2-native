// Inspects and exports the resources of an installed game. Output is derived from the user's own files: keep it private.
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <print>
#include "export.h"

namespace fs = std::filesystem;
using namespace pc2;

namespace {
constexpr const char* kUsage =
    "usage: pc2-assets list <game-dir> [filter]\n"
    "       pc2-assets info <game-dir> <name>              describe one resource, named as the game does or by path\n"
    "       pc2-assets extract <game-dir> <out-dir> [filter]          original files below raw/\n"
    "       pc2-assets sprites-to-png <game-dir> <out-dir> [filter]   pictures below png/\n"
    "       pc2-assets export <game-dir> <out-dir> [filter]           raw/, png/ and index.json\n"
    "filter is a part of \"archive/path\", e.g. main/sprites/bg or .fnt\n";

std::string slashes(std::string name) { std::ranges::replace(name, '\\', '/'); return name; }

std::string lowered(std::string_view text) {
    std::string out(text);
    std::ranges::transform(out, out.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; });
    return out;
}

std::vector<uint8_t> read_file(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
} // namespace

int main(int argc, char** argv) {
    const std::string_view command = argc > 1 ? argv[1] : "";
    const bool writes = command == "extract" || command == "sprites-to-png" || command == "export";
    if (!(command == "list" ? argc == 3 || argc == 4 : command == "info" ? argc == 4 : writes && (argc == 4 || argc == 5))) {
        std::fputs(kUsage, stderr);
        return 2;
    }
    const fs::path game = argv[2];
    std::string error;
    const auto archives = formats::GameArchives::open(game, error);
    if (!archives) { std::println(stderr, "{}", error); return 1; }

    std::vector<assets::Item> items;
    for (const auto& m : archives->archives())
        for (const auto& e : m.archive.entries()) items.push_back({m.name, slashes(assets::from_latin1(e.name)), m.archive.data(e)});
    std::vector<std::vector<uint8_t>> loose; // file contents; inner buffers keep their address when this grows
    std::error_code ec;
    std::vector<fs::path> paths;
    for (const auto& dir : {game, game / "Isokarten"})
        for (const auto& f : fs::directory_iterator(dir, ec)) {
            const std::string type = assets::extension(f.path().filename().string());
            if (f.is_regular_file(ec) && (type == "ldf" || type == "iso" || type == "sty" || type == "db" || type == "idx")) paths.push_back(f.path());
        }
    std::ranges::sort(paths);
    for (const fs::path& p : paths) {
        loose.push_back(read_file(p));
        items.push_back({"loose", lowered(p.lexically_relative(game).generic_string()), loose.back()});
    }

    if (command == "info") {
        const std::string_view wanted = argv[3];
        const assets::Item* found = nullptr;
        const std::string path = lowered(slashes(std::string(wanted)));
        for (const auto& i : items)
            if (!found && (i.name == path || i.archive + "/" + i.name == path)) found = &i;
        assets::Item by_game_name;
        for (const auto c : {formats::Container::Main, formats::Container::Iso, formats::Container::Sound}) {
            if (found) break;
            if (const auto hit = archives->find(c, wanted)) {
                by_game_name = {hit->source->name, slashes(assets::from_latin1(hit->entry->name)), hit->data};
                found = &by_game_name;
            }
        }
        if (!found) { std::println(stderr, "{} not found", wanted); return 1; }
        bool drew = false, failed = false;
        std::println("{}", assets::describe(*found, {}, drew, failed));
        return failed;
    }

    const int filter_at = command == "list" ? 3 : 4;
    if (argc > filter_at) {
        const std::string filter = lowered(slashes(argv[filter_at]));
        std::erase_if(items, [&](const assets::Item& i) { return (i.archive + "/" + i.name).find(filter) == std::string::npos; });
    }
    if (command == "list") {
        for (const auto& i : items) std::println("{:>10}  {}/{}", i.data.size(), i.archive, i.name);
        return 0;
    }
    assets::ExportOptions options{command != "sprites-to-png", command != "extract", command == "export"};
    if (command == "sprites-to-png")
        std::erase_if(items, [](const assets::Item& i) {
            const std::string t = assets::extension(i.name);
            return t != "spr" && t != "ani" && t != "tga" && t != "pcx" && t != "fnt";
        });
    const auto result = assets::export_items(items, argv[3], options, error);
    std::println("{} files, {} pictures, {} failures", result.files, result.images, result.failures);
    if (result.failures) std::print(stderr, "{}", error);
    return result.failures ? 1 : 0;
}
