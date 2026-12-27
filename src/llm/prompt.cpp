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

std::string words(const std::vector<std::string>& all, size_t most = kWords) {
    std::string out;
    for (size_t i = 0; i < std::min(all.size(), most); ++i) out += (i ? ", " : "") + one_line(all[i], 48);
    if (all.size() > most) out += std::format(" and {} more", all.size() - most);
    return out;
}
std::string name(std::string_view s) { return one_line(s, kName); }
std::string where(const auto& p) { return p.district.empty() ? name(p.city) : name(p.city) + "/" + name(p.district); }

void add_places(std::string& out, const MindView& v) {
    if (v.places.empty()) { out += "You have no restaurant yet.\n"; return; }
    out += "Your restaurants (number name; place; style; seats; staff; price percent; guests today, yesterday; profit today, yesterday, last 7 days; sales, ingredients, staff yesterday; what guests think of 100: overall, menu, prices, room, service):\n";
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
    out += "Other companies (number name; place; style; rating percent):\n";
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
        "- You may keep one short note for yourself about your plan.\n"
        "- Later you are told what came of your moves and what has changed. What is not mentioned is as before.\n";
    if (mode == Mode::Tools) return out + "Answer only with calls of the tools, several in one answer if you can.";
    out += "Answer only with one JSON object like this, without any other text:\n"
           "{\"moves\":[{\"move\":\"set_prices\",\"percent\":130},{\"move\":\"wait\",\"hours\":6}],\"say\":\"My oven is hotter than yours!\",\"note\":\"open a second restaurant next\"}\n"
           "\"say\" and \"note\" may be left out. The moves and their fields:\n";
    return out + list_of_moves(v);
}

namespace {
struct Part { const char* name; std::string text; bool always; }; // always: also when nothing has changed

std::vector<Part> parts(const MindView& v) {
    std::vector<Part> out;
    std::string who = std::format("You are {}, boss of {}.\n", name(v.name), name(v.company));
    if (!v.goal.empty()) who += "Goal of the game: " + one_line(v.goal, 300) + "\n";
    out.push_back({"who", std::move(who), false});
    std::string now = std::format("Year {}, quarter {}, {} o'clock, day {} of the game (a quarter of a year is one day). Rank {} of {}, score {}.\n", v.year, v.quarter, v.hour, v.days_played + 1, v.rank, v.others.size() + 1, v.score);
    now += std::format("Money {:.0f}, debts {:.0f}, costs a day {:.0f}. Headquarters level {}, gangsters {}, your anger {} of 100.\n", v.money, v.debts, v.costs_a_day, v.headquarters_level, v.gangsters, v.anger);
    if (v.advertising) now += std::format("Advertising for the whole company: {} a day.\n", v.advertising);
    if (v.mayor_money) now += std::format("The mayor gets {} a day.\n", v.mayor_money);
    if (v.most_pizzas) now += std::format("Your menu has {} of at most {} pizzas.\n", v.pizzas, v.most_pizzas);
    out.push_back({"now", std::move(now), true});
    out.push_back({"possible", possible_moves(v) + "\n", false});
    std::string own;
    add_places(own, v);
    out.push_back({"own", std::move(own), true});
    std::string sites = "Sites for a new restaurant (number; place; price, or rent and size of the building; guests expected; competitors nearby):\n";
    for (const auto& s : v.sites | std::views::take(kSites))
        sites += std::format("{}; {}; {}; {} guests; {}\n", s.number, where(s), s.rent ? std::format("rent {} a day, {}", s.rent, kSizes[std::clamp(s.size, 0, 2)]) : std::format("buy {}", s.price), s.guests_nearby, s.competitors_nearby.empty() ? "none" : words(s.competitors_nearby, 2));
    out.push_back({"sites", v.sites.empty() ? "There is no site that you can pay now.\n" : std::move(sites), false});
    std::string others;
    add_others(others, v);
    out.push_back({"others", std::move(others), false});
    if (!v.news.empty()) {
        std::string news = "News:\n";
        for (const auto& n : v.news | std::views::drop(v.news.size() - std::min(v.news.size(), kNews))) news += "- " + one_line(n, kSentence) + "\n";
        out.push_back({"news", std::move(news), false});
    }
    return out;
}
constexpr const char* kQuestion = "Your next moves?";
} // namespace

std::string situation(const MindView& v, const Memory& memory, std::map<std::string, uint64_t>* told) {
    std::string out;
    for (const auto& p : parts(v)) {
        out += p.text + "\n";
        if (told && !p.always) (*told)[p.name] = mark_of(p.text);
    }
    if (!memory.moves.empty()) {
        out += "Your last moves:\n";
        for (const auto& m : memory.moves) out += "- " + m + "\n";
        out += "\n";
    }
    if (!memory.note.empty()) out += "Your note: " + memory.note + "\n\n";
    return out + kQuestion;
}
std::string changes(const MindView& v, const std::vector<Talk::Outcome>& outcomes, std::map<std::string, uint64_t>& told) {
    std::string out;
    for (const auto& o : outcomes)
        if (o.id.empty() && !o.result.empty()) out += (out.empty() ? "What came of your last moves:\n- " : "- ") + (o.move.empty() ? "" : o.move + ": ") + o.result + "\n";
    if (!out.empty()) out += "\n";
    for (const auto& p : parts(v)) {
        const uint64_t mark = mark_of(p.text);
        if (!p.always) { if (auto& before = told[p.name]; before != mark) before = mark; else continue; }
        out += p.text + "\n";
    }
    return out + kQuestion;
}
std::string complaint(const std::string& mistake, Mode mode) {
    return "Your last answer could not be used. " + mistake + (mode == Mode::Tools ? " Answer with tool calls." : " Answer with the JSON object.");
}
} // namespace pc2::llm
