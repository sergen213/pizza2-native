// What minds decided and remember, as text for a file beside a saved game. The saved game itself has nothing of it: the original program reads it, too.
#include <algorithm>
#include <charconv>
#include <format>
#include <optional>
#include "sim/game.h"
#include "sim/restaurant.h"
#include "sim/rival_mind.h"
#include "sim/rival_mind_state.h"

namespace pc2::sim {
namespace {
constexpr std::string_view kBegin = "minds 1\n";
constexpr int32_t kLongestText = 1'500'000;
struct Kept { MindMemory memory; std::string text; };       // text: of the mind
using All = std::array<Kept, Rivals::kPlayers>;

std::mutex g_restore_lock;
std::string g_offered;                                      // by the one who loads a game
std::string g_restored;                                     // of the game that was loaded

struct Reader {
    std::string_view rest;
    bool ok = true;
    std::string_view word() {
        const size_t end = std::min(rest.find_first_of(" \n"), rest.size());
        const std::string_view w = rest.substr(0, end);
        rest.remove_prefix(std::min(end + 1, rest.size()));
        return w;
    }
    int32_t number(int32_t least, int32_t most) {
        const std::string_view w = word();
        int32_t n = 0;
        const auto [p, error] = std::from_chars(w.data(), w.data() + w.size(), n);
        if (error != std::errc{} || p != w.data() + w.size() || n < least || n > most) ok = false;
        return n;
    }
};
// Nothing when it is damaged.
std::optional<All> read(std::string_view text) {
    if (!text.starts_with(kBegin)) return {};
    constexpr int32_t kMostNumber = 1'000'000, kMostOwn = 1'000;
    Reader r{text.substr(kBegin.size())};
    All all;
    Kept* k = nullptr;
    while (r.ok && !r.rest.empty()) {
        const std::string_view what = r.word();
        if (what == "player") {
            k = &all[size_t(std::clamp(r.number(0, Rivals::kPlayers - 1), 0, Rivals::kPlayers - 1))];
            k->memory.waits_until = r.number(0, INT32_MAX);
        } else if (!k) return {};
        else if (what == "price") {
            const int32_t n = r.number(1, kMostNumber), percent = r.number(Move::kLeastPercent, Move::kMostPercent);
            const int32_t own_percent = r.number(-kMostOwn, kMostOwn), own_fixed = r.number(-kMostOwn, kMostOwn);
            k->memory.prices[n] = {percent, own_percent, own_fixed, r.number(0, 1) != 0};
        } else if (what == "room") {
            const int32_t n = r.number(1, kMostNumber), style = r.number(-1, kStyles - 1), grade = r.number(-1, Move::kMostGrade);
            k->memory.rooms[n] = {.style = style, .grade = grade, .oven_grade = grade};
        } else if (what == "mind") {
            const auto size = size_t(std::max(r.number(0, kLongestText), 0));
            if (size > r.rest.size()) return {};
            k->text = r.rest.substr(0, size);
            r.rest.remove_prefix(size);
        } else return {};
    }
    return r.ok ? std::optional(std::move(all)) : std::nullopt;
}
} // namespace

std::string keep_minds() {
    RivalMind* const mind = rival_mind();
    std::string out;
    for (int32_t p = 0; p < Rivals::kPlayers; ++p) {
        const std::string text = mind ? mind->memory(p) : std::string{};
        const std::lock_guard l(mind_lock());
        const MindMemory& m = mind_memory(p);
        if (text.empty() && m.prices.empty() && m.rooms.empty()) continue;
        out += std::format("player {} {}\n", p, m.waits_until);
        for (const auto& [n, k] : m.prices) out += std::format("price {} {} {} {} {}\n", n, k.percent, k.own_percent, k.own_fixed, int(k.applied));
        for (const auto& [n, k] : m.rooms) out += std::format("room {} {} {}\n", n, k.style, k.grade);
        if (!text.empty()) out += std::format("mind {}\n{}", text.size(), text);
    }
    return out.empty() ? out : std::string(kBegin) + out;
}
void offer_minds(std::string text) {
    const std::lock_guard l(g_restore_lock);
    g_offered = std::move(text);
}
void minds_of_loaded_game(bool loaded) {
    const std::lock_guard l(g_restore_lock);
    g_restored = loaded ? std::move(g_offered) : std::string{};
    g_offered.clear();
}
void restore_minds() {
    std::optional<All> all;
    {
        const std::lock_guard l(g_restore_lock);
        all = read(g_restored);
        g_restored.clear();
    }
    if (!all) return;
    RivalMind* const mind = rival_mind();
    const int32_t latest = int32_t(game().clock().total_hours) + Move::kMostHours;
    for (int32_t p = 0; p < Rivals::kPlayers; ++p) {
        Kept& k = (*all)[size_t(p)];
        k.memory.waits_until = std::min(k.memory.waits_until, latest);
        std::erase_if(k.memory.prices, [](const auto& e) { return !restaurant_with_mind_number(e.first); });
        std::erase_if(k.memory.rooms, [](const auto& e) { return !restaurant_with_mind_number(e.first); });
        {
            const std::lock_guard l(mind_lock());
            mind_memory(p) = std::move(k.memory);
        }
        if (mind && !k.text.empty()) mind->remember(p, k.text);
    }
}
} // namespace pc2::sim
