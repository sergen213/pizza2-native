#pragma once
#include <filesystem>
#include <string>
#include <vector>
#include "formats/archive.h"

namespace pc2::assets {
struct Item {
    std::string archive;      // "main", "iso", ... or "loose" for files next to the executable
    std::string name;         // UTF-8 with forward slashes
    formats::Bytes data;
};

struct ExportOptions {
    bool raw = true, png = true, index = true;
};
struct ExportSummary { size_t files = 0, images = 0, failures = 0; };

// Names inside the archives use a Western single-byte code page.
std::string from_latin1(std::string_view);
// Extension without the dot, in lower case.
std::string extension(std::string_view name);
// One JSON object describing an entry; writes its picture below png_root unless that is empty.
std::string describe(const Item&, const std::filesystem::path& png_root, bool& drew_image, bool& failed);
ExportSummary export_items(const std::vector<Item>&, const std::filesystem::path& out, const ExportOptions&, std::string& error);
} // namespace pc2::assets
