#include "llm/prompt.h"
#include <algorithm>
#include <format>
#include <ranges>

namespace pc2::llm {
using sim::MindView;
namespace {
// Bounds of the text, so that also a big game fits into a small context.
constexpr size_t kPlaces = 12, kSites = 8, kUsersPlaces = 6, kOthersPlaces = 4, kNews = 8, kWords = 4, kName = 32, kSentence = 120;
constexpr const char* kSizes[] = {"small", "middle", "large"};
constexpr int kMostTokens = 4096;               // of an answer, with the thoughts of models that think

std::string words(const std::vector<std::string>& all, size_t most = kWords) {
    std::string out;
    for (size_t i = 0; i < std::min(all.size(), most); ++i) out += (i ? ", " : "") + one_line(all[i], 48);
    if (all.size() > most) out += std::format(" and {} more", all.size() - most);
    return out;
}
std::string name(std::string_view s) { return one_line(s, kName); }
std::string where(const auto& p) { return p.district.empty() ? name(p.city) : name(p.city) + "/" + name(p.district); }

void add_places(std::string& out, const MindView& v) {
    if (v.places.empty()) { out += "\nYou have no restaurant yet.\n"; return; }
    out += "\nYour restaurants (number name; place; style; seats; staff; price percent; guests today, yesterday; profit today, yesterday, last 7 days; sales, ingredients, staff yesterday; what guests think of 100: overall, menu, prices, room, service):\n";
    // Those with problems and the worst ones first, when there are too many.
    std::vector<const MindView::Place*> places;
    for (const auto& p : v.places) places.push_back(&p);
    if (places.size() > kPlaces) {
        std::ranges::stable_sort(places, {}, [](const MindView::Place* p) { return std::pair(p->problems.empty(), p->profit_week); });
        places.resize(kPlaces);
        std::ranges::sort(places, {}, &MindView::Place::number);
    }
    for (const auto* p : places) {
        out += std::format("{} {}; {}; {}; {} seats; {} staff; {}%; {}, {} guests; {:.0f}, {:.0f}, {:.0f}; {}, -{}, -{}; {}, {}, {}, {}, {}", p->number, name(p->name), where(*p), name(p->style), p->seats, p->staff, p->price_percent, p->guests_today, p->guests_yesterday, p->profit_today, p->profit_yesterday, p->profit_week, p->sales_yesterday, p->ingredients_yesterday, p->staff_yesterday, p->rating, p->menu, p->prices, p->room, p->service);
        if (p->advertising) out += std::format("; advertising {} a day", p->advertising);
        if (p->posters || p->free_walls) out += std::format("; {} posters, {} free walls", p->posters, p->free_walls);
        if (!p->is_open && p->problems.empty()) out += "; CLOSED";
        if (!p->frequent_guests.empty()) out += "; guests: " + words(p->frequent_guests, 3);
        if (!p->problems.empty()) out += "; PROBLEMS: " + words(p->problems);
        out += '\n';
    }
    if (v.places.size() > kPlaces) out += std::format("and {} more that do better.\n", v.places.size() - kPlaces);
}
void add_others(std::string& out, const MindView& v) {
    out += "\nOther companies (number name; place; style; rating percent):\n";
    for (const auto& o : v.others) {
        out += std::format("{}{} of {}, rank {}, score {}", o.is_user ? "USER: " : "", name(o.company), name(o.player), o.rank, o.score);
        if (o.places.empty()) { out += ", no restaurants\n"; continue; }
        out += std::format(", restaurants: {}\n", o.places.size());
        std::vector<const MindView::OtherPlace*> best;
        for (const auto& p : o.places) best.push_back(&p);
        std::ranges::stable_sort(best, std::greater{}, &MindView::OtherPlace::rating);
        for (const auto* p : best | std::views::take(o.is_user ? kUsersPlaces : kOthersPlaces)) out += std::format("  {} {}; {}; {}; {}%\n", p->number, name(p->name), where(*p), name(p->style), p->rating);
    }
}
} // namespace

std::string instructions(Mode mode, const MindView& v) {
    std::string out =
        "You are the boss of a pizza company in the business game Pizza Connection 2. You play to win: become richer and better known than every other company, "
        "and above all beat the USER, the human player. Fair or unfair, both is allowed.\n"
        "You are shown your company and what is known about the others. Decide on your next 1 to 5 moves, the most important first. "
        "They are carried out in this order and cost real money of the game.\n"
        "Rules:\n"
        "- Staff, deliveries and guards are managed for you. You decide the strategy.\n"
        "- Use only numbers and names that you are shown.\n"
        "- Learn from the results of your last moves. Do not repeat what did not work.\n"
        "- Rent is paid at midnight and most guests come in the afternoon and evening, so every morning looks bad. Judge a day by the figures of yesterday. What you change shows after one or two days.\n"
        "- Bankrupt is only who is in debt for 48 hours without a break. Being in debt for a night is normal.\n"
        "Experience of other bosses:\n"
        "- A new restaurant gets furniture and staff without you, for 20000 to 35000. It loses money for some days, until people know it. In its first two days "
        "leave its furniture and prices alone and save your money.\n"
        "- From the third day on, prices of 120 to 140 percent earn most, though guests rate them lower. Below 100 percent you ruin yourself. Then keep them.\n"
        "- Advertising of about 1000 a day for a restaurant pays, but only day after day. Enlarge when guests found no seat and you have 40000. "
        "Open another restaurant when you have 60000 and earn money. Money that lies around wins nothing.\n"
        "- Sometimes also say one short sentence to the USER, in English and in character: proud, teasing, funny. "
        "Never help the USER, never give advice and never tell your plans.\n"
        "- You may keep one short note for yourself about your plan.\n";
    if (mode == Mode::Tools) return out + "Answer only with calls of the tools, several in one answer if you can.";
    out += "Answer only with one JSON object like this, without any other text:\n"
           "{\"moves\":[{\"move\":\"set_prices\",\"percent\":130},{\"move\":\"wait\",\"hours\":6}],\"say\":\"My oven is hotter than yours!\",\"note\":\"open a second restaurant next\"}\n"
           "\"say\" and \"note\" may be left out. The moves and their fields:\n";
    return out + list_of_moves(v);
}

std::string situation(const MindView& v, const Memory& memory) {
    std::string out = std::format("Year {}, quarter {}, {} o'clock, day {} of the game (a quarter of a year is one day).\nYou are {}, boss of {}, rank {} of {}, score {}.\n", v.year, v.quarter, v.hour, v.days_played + 1, name(v.name), name(v.company), v.rank, v.others.size() + 1, v.score);
    if (!v.goal.empty()) out += "Goal of the game: " + one_line(v.goal, 300) + "\n";
    out += std::format("Money {:.0f}, debts {:.0f}, costs a day {:.0f}. Headquarters level {}, gangsters {}, your anger {} of 100.\n", v.money, v.debts, v.costs_a_day, v.headquarters_level, v.gangsters, v.anger);
    if (v.advertising) out += std::format("Advertising for the whole company: {} a day.\n", v.advertising);
    if (v.mayor_money) out += std::format("The mayor gets {} a day.\n", v.mayor_money);
    if (v.most_pizzas) out += std::format("Your menu has {} of at most {} pizzas.\n", v.pizzas, v.most_pizzas);
    add_places(out, v);
    if (!v.sites.empty()) {
        out += "\nSites for a new restaurant (number; place; price, or rent and size of the building; guests expected; competitors nearby):\n";
        for (const auto& s : v.sites | std::views::take(kSites))
            out += std::format("{}; {}; {}; {} guests; {}\n", s.number, where(s), s.rent ? std::format("rent {} a day, {}", s.rent, kSizes[std::clamp(s.size, 0, 2)]) : std::format("buy {}", s.price), s.guests_nearby, s.competitors_nearby.empty() ? "none" : words(s.competitors_nearby, 2));
    }
    add_others(out, v);
    if (!v.news.empty()) {
        out += "\nNews:\n";
        for (const auto& n : v.news | std::views::drop(v.news.size() - std::min(v.news.size(), kNews))) out += "- " + one_line(n, kSentence) + "\n";
    }
    if (!memory.moves.empty()) {
        out += "\nYour last moves:\n";
        for (const auto& m : memory.moves) out += "- " + m + "\n";
    }
    if (!memory.note.empty()) out += "\nYour note: " + memory.note + "\n";
    return out + "\nYour next moves?";
}

Json request(Mode mode, const std::string& model, const MindView& v, const Memory& memory, const std::string& mistake) {
    std::string state = situation(v, memory);
    if (!mistake.empty()) state += "\nYour last answer could not be used. " + mistake + (mode == Mode::Tools ? " Answer with tool calls." : " Answer with the JSON object.");
    Json out = {{"model", model},
                {"messages", Json::array({{{"role", "system"}, {"content", instructions(mode, v)}}, {{"role", "user"}, {"content", std::move(state)}}})},
                {"max_tokens", kMostTokens}, {"stream", false}};
    if (mode == Mode::Tools) {
        out["tools"] = tools(v);
        out["tool_choice"] = "auto";
        out["parallel_tool_calls"] = true;      // llama.cpp allows only one without it
    } else if (mode == Mode::Schema) out["response_format"] = {{"type", "json_schema"}, {"json_schema", {{"name", "moves"}, {"schema", answer_schema(v)}}}};
    return out;
}
} // namespace pc2::llm
