// Somebody outside of the game decides for a computer player: when he is asked, and what he sees.
#include "sim/rival_mind.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <format>
#include <numeric>
#include "sim/account.h"
#include "sim/ad_campaign.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/game.h"
#include "sim/items.h"
#include "sim/lock.h"
#include "sim/new_list.h"
#include "sim/player.h"
#include "sim/restaurant.h"
#include "sim/rival_mind_state.h"
#include "sim/rounding.h"
#include "sim/score.h"
#include "sim/texts.h"
#include "sim/warehouse.h"

namespace pc2::sim {
namespace {
std::atomic<RivalMind*> g_mind;
std::atomic<bool> g_forget;
std::atomic<bool> g_decides[Rivals::kPlayers];
std::mutex g_lock;
MindMemory g_memory[Rivals::kPlayers];

constexpr int32_t kNumbersPerCompany = 1'000;

int32_t now() { return int32_t(game().clock().total_hours); }

std::string text(const char* words) {               // from code page 1252
    static constexpr uint16_t kSpecial[32] = {0x20ac, 0x81, 0x201a, 0x192, 0x201e, 0x2026, 0x2020, 0x2021, 0x2c6, 0x2030, 0x160, 0x2039, 0x152, 0x8d, 0x17d,
        0x8f, 0x90, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014, 0x2dc, 0x2122, 0x161, 0x203a, 0x153, 0x9d, 0x17e, 0x178};
    std::string out;
    for (; *words; ++words) {
        const auto c = uint8_t(*words);
        const uint32_t u = c >= 0x80 && c < 0xa0 ? kSpecial[c - 0x80] : c;
        if (u < 0x80) out += char(u);
        else if (u < 0x800) { out += char(0xc0 | u >> 6); out += char(0x80 | (u & 0x3f)); }
        else { out += char(0xe0 | u >> 12); out += char(0x80 | (u >> 6 & 0x3f)); out += char(0x80 | (u & 0x3f)); }
    }
    return out;
}
std::string style_name(int32_t style) { return style >= 0 && style < phrases::kFurnitureStyles.count ? text(phrases::kFurnitureStyles[style]) : std::string{}; }
} // namespace

void set_rival_mind(RivalMind* m) { g_mind = m; }
RivalMind* rival_mind() { return g_mind; }
bool mind_decides(int32_t player) { return player >= 0 && player < Rivals::kPlayers && g_decides[player]; }
std::mutex& mind_lock() { return g_lock; }
MindMemory& mind_memory(int32_t player) { return g_memory[player]; }

int32_t mind_number(Restaurant& r) { return r.company() * kNumbersPerCompany + r.number() - List::kFirstId + 1; }
Restaurant* restaurant_with_mind_number(int32_t n) {
    if (n <= 0) return nullptr;
    Company* const c = game().company_or_none(n / kNumbersPerCompany);
    return c ? c->restaurants().at<Restaurant>(List::kFirstId + n % kNumbersPerCompany - 1) : nullptr;
}

// ---- What the mind wants while the computer player works ---------------------------------------------------------------------------
namespace {
// Of the restaurant's owner. Call it with the lock.
MindMemory* memory_of(Restaurant& r) {
    Company* const c = game().company_or_none(r.company());
    return c && c->player() >= 0 && c->player() < Rivals::kPlayers ? &g_memory[c->player()] : nullptr;
}
} // namespace

FurnishingOrder ordered_by_mind(Restaurant& r, FurnishingOrder order) {
    if (order.style != -1 || order.grade != -1) return order;
    const std::lock_guard l(g_lock);
    Company* const c = game().company_or_none(r.company());
    if (!c || !mind_decides(c->player())) return order;
    const MindMemory& m = g_memory[c->player()];
    const auto wish = m.rooms.find(mind_number(r));
    return wish == m.rooms.end() ? order : wish->second;
}
MindPrices::MindPrices(Restaurant& r) : restaurant_(r) {
    const std::lock_guard l(g_lock);
    MindMemory* const m = memory_of(r);
    if (!m) return;
    const auto found = m->prices.find(mind_number(r));
    if (found == m->prices.end() || !found->second.applied) return;
    r.margin_percent() = found->second.own_percent;
    r.margin_fixed() = found->second.own_fixed;
    r.menu_rated() = 0;
    found->second.applied = false;
}
MindPrices::~MindPrices() {
    constexpr int32_t kMostFixed = 99;                  // for the user as well
    Restaurant& r = restaurant_;
    const std::lock_guard l(g_lock);
    MindMemory* const m = memory_of(r);
    if (!m) return;
    const auto found = m->prices.find(mind_number(r));
    if (found == m->prices.end()) return;
    MindMemory::Prices& p = found->second;
    if ((p.percent == 100 && p.next_change <= int32_t(game().clock().total_hours)) || !mind_decides(game().company_or_none(r.company())->player())) {
        m->prices.erase(found);
        return;
    }
    p.own_percent = r.margin_percent();
    p.own_fixed = r.margin_fixed();
    p.applied = true;
    r.margin_percent() = p.own_percent * p.percent / 100;
    r.margin_fixed() = std::min(p.own_fixed * p.percent / 100, kMostFixed);
    r.menu_rated() = 0;
}

// ---- The turn ---------------------------------------------------------------------------------------------------------------------------
void Rivals::forget_minds() { g_forget = true; }

namespace {
// In the first hour of a day the figures of the last one are still being moved.
bool books_are_open() { return game().clock().hour == 0 && game().quarter() > 0; }
bool is_strategy(Plan p) {
    switch (p) {
    case Plan::BuyRestaurant: case Plan::GiveUpRestaurant: case Plan::Annoy: case Plan::ManageGangsters: case Plan::Advertise: case Plan::ImproveSecurity:
    case Plan::BribeMayor: case Plan::CheckHeadquarters: return true;
    default: return false;
    }
}
} // namespace
bool Rivals::mind_takes_turn(int32_t player) {
    RivalMind* const mind = rival_mind();
    if (g_forget.exchange(false)) {
        for (std::atomic<bool>& d : g_decides) d = false;
        {
            const std::lock_guard l(g_lock);
            for (MindMemory& m : g_memory) m = {};
        }
        if (mind) mind->forget_everything();
        restore_minds();
    }
    using State = RivalMind::State;
    const State state = mind ? mind->state(player) : State::Absent;
    Rival& r = rival(player);
    if (r.state() == Plan::CloseDown) {                 // his last ideas come too late
        g_decides[player] = false;
        {
            const std::lock_guard l(g_lock);
            g_memory[player] = {};
        }
        if (state == State::HasMove) mind->tell(player, {mind->take(player), MoveResult::Kind::Impossible, "the company has gone bankrupt"});
        return false;
    }
    g_decides[player] = state != State::Absent;
    if (state == State::Absent) return false;

    for (int32_t i = Rival::kIntentions; i-- > 0;) if (is_strategy(r.intentions()[i].plan)) forget(player, i);
    // At the start of a game everybody waits for some hours.
    const bool sleeps = r.intentions()[0].plan == Plan::Sleep && now() < r.sleeps_until();
    if (state == State::HasMove && !sleeps) {
        const Move m = mind->take(player);
        mind->tell(player, make_move(player, m));
    } else if (state == State::WantsView && now() >= g_memory[player].waits_until && !books_are_open()) mind->look(view_for(player));
    choose_daily_plan(player);
    carry_out(player);
    return true;
}

// ---- The view ---------------------------------------------------------------------------------------------------------------------------
namespace {
struct Compass {                                    // where something is in the city: "north-west", "centre"
    int32_t left = INT32_MAX, top = INT32_MAX, right = INT32_MIN, bottom = INT32_MIN;
    explicit Compass(City& city) {
        for (Building* b : items<Building>(city.buildings())) {
            left = std::min(left, b->x()); right = std::max(right, b->x());
            top = std::min(top, b->y()); bottom = std::max(bottom, b->y());
        }
    }
    std::string operator()(Building& b) const {
        const auto third = [](int32_t v, int32_t from, int32_t to) { return to <= from ? 1 : std::clamp((v - from) * 3 / (to - from), 0, 2); };
        const int32_t row = third(b.y(), top, bottom), column = third(b.x(), left, right);
        const std::string ns = row == 0 ? "north" : row == 2 ? "south" : "", ew = column == 0 ? "west" : column == 2 ? "east" : "";
        return ns.empty() && ew.empty() ? "centre" : ns + (ns.empty() || ew.empty() ? "" : "-") + ew;
    }
};
std::vector<int32_t> guests_of(const Restaurant::GuestTable& day) {
    std::vector<int32_t> by_group(kGuestGroups);
    for (int group = 0; group < kGuestGroups; ++group) by_group[size_t(group)] = std::accumulate(day[group], day[group] + kSlots, 0);
    return by_group;
}
int32_t rating_of(Restaurant& r) {
    int32_t sum = 0;
    for (int group = 0; group < kGuestGroups; ++group) sum += r.rating(group, true);
    return sum / kGuestGroups;
}
int32_t costs_a_day(Company& c) {                    // daily_costs(), by which the computer players go, forgets most of the rents
    int32_t sum = 0;
    for (Restaurant* r : items<Restaurant>(c.restaurants())) {
        sum += r->rent();
        for (Shift* s : items<Shift>(r->staff())) if (Employee* const e = s->employee.get()) sum += e->wage();
    }
    for (Warehouse* w : items<Warehouse>(c.warehouses())) if (!w->is_built()) sum += w->rent();
    return sum;
}
int32_t score_of(Company& c) { return c.scores().count ? c.scores().at<Score>(c.scores().count - 1)->sums.total : 0; }
int32_t rank_of(Company& c) {
    int32_t rank = 1;
    for (int i = 0; i < kCompanies; ++i) if (Company* const other = game().company_or_none(i)) rank += score_of(*other) > score_of(c);
    return rank;
}
std::vector<std::string> problems_of(Restaurant& r, int32_t guests) {
    constexpr int32_t kDirty = 40, kWorn = 34, kIll = 5, kUnhappy = 4, kManyWithoutSeat = 9;
    std::vector<std::string> out;
    if (const int32_t hours = r.building()->hours_of_work(); hours > 0) return {std::format("is being built, {} hours left", hours)};
    if (r.pending_change() == Restaurant::Hold) return {"is being closed for good"};
    if (r.pending_change() != Restaurant::NoChange) return {"is being furnished, opens again soon"};
    if (r.warnings() & Restaurant::EquipmentMissing) return {"is not furnished yet, that happens without you"};
    if (r.warnings() & Restaurant::StaffMissing) out.emplace_back("staff missing, somebody is looked for");
    if (r.warnings() & Restaurant::PizzaMissing) out.emplace_back("no pizza to sell");
    if (r.count_vermin() > 0) out.emplace_back("vermin");
    if (r.cleanliness() < kDirty) out.emplace_back("dirty");
    if (r.furniture().count && r.condition() < kWorn) out.emplace_back("worn furniture");
    if (const int problem = r.staff_problem(); problem == kIll) out.emplace_back("somebody of the staff is ill");
    else if (problem == kUnhappy) out.emplace_back("somebody of the staff is unhappy");
    const auto& no_seat = r.statistics()[Restaurant::NoSeat][1];
    if (std::accumulate(no_seat, no_seat + kSlots, 0) >= kManyWithoutSeat) out.emplace_back("too few seats: guests left yesterday");
    if (!guests && r.opened_on() < game().quarter()) out.emplace_back("no guests yesterday");
    return out;
}
// One restaurant of the company, for the view.
MindView::Place describe(Rivals& rivals, Restaurant& r, Company& own, const std::string& city_name, const Compass& where, MindMemory& memory) {
    constexpr int32_t kWeek = 7;
    constexpr size_t kGroupsShown = 3;
    MindView::Place p;
    p.number = mind_number(r);
    p.name = text(r.name());
    p.city = city_name;
    p.district = where(*r.building());
    p.style = style_name(r.style());
    p.size = r.size();
    p.seats = r.map() ? r.count_usable_chairs() : 0;
    p.staff = r.staff().count;
    std::vector<int32_t> groups = guests_of(r.guests_yesterday());
    const std::vector<int32_t> today = guests_of(r.guests_today());
    p.guests_today = std::accumulate(today.begin(), today.end(), 0);
    p.guests_yesterday = std::accumulate(groups.begin(), groups.end(), 0);
    for (size_t i = 0; i < groups.size(); ++i) groups[i] += today[i];
    std::vector<size_t> order(groups.size());
    std::iota(order.begin(), order.end(), 0uz);
    std::ranges::stable_sort(order, std::greater{}, [&](size_t i) { return groups[i]; });
    for (size_t i = 0; i < kGroupsShown && groups[order[i]] > 0; ++i) p.frequent_guests.push_back(text(phrases::kGuestGroups[int32_t(order[i])]));
    int32_t sum, each[kWeek];
    rivals.last_profits(r, sum, each, kWeek);
    p.profit_yesterday = each[0];
    p.profit_week = sum;
    p.rating = rating_of(r);
    p.menu = r.menu_rating(kAll);
    p.prices = r.price_rating(kAll);
    p.room = r.room_rating(kAll);
    p.service = r.staff_rating(kAll);
    constexpr int kStaff = 1, kIngredients = 2;     // groups of expenses
    for (int kind = 0; kind < kSales; ++kind) p.sales_yesterday += truncate(r.income(kind, kAll, game().quarter() - 1));
    p.ingredients_yesterday = truncate(r.expense_group(kIngredients, game().quarter() - 1));
    p.staff_yesterday = truncate(r.expense_group(kStaff, game().quarter() - 1));
    p.profit_today = r.income(kAll, kAll, game().quarter()) - r.expenses(kAll, kAll, game().quarter());
    if (AdCampaign* const a = own.advertising_of(r.number()); a && a->running()) p.advertising = a->daily_cost();
    for (AdCampaign* a : items<AdCampaign>(own.campaigns())) p.posters += a->kind() == AdCampaign::Kind::Poster && a->restaurant() == r.number();
    p.free_walls = int32_t(rivals.poster_walls(r).size());
    {
        const std::lock_guard l(g_lock);
        if (const auto price = memory.prices.find(p.number); price != memory.prices.end()) p.price_percent = price->second.percent;
    }
    p.is_open = !r.closed() && !r.building()->hours_of_work() && r.pending_change() == Restaurant::NoChange;
    p.needs_furniture = r.warnings() & Restaurant::EquipmentMissing;
    p.problems = problems_of(r, p.guests_yesterday);
    return p;
}
// Places for a new restaurant that the company can pay, the best first.
std::vector<MindView::Site> sites_for(Rivals& rivals, int32_t player, const std::string& city_name, const Compass& where, double money) {
    City& city = game().played_city();
    Company& own = *rivals.rival(player).company();
    std::vector<MindView::Site> sites;
    // All empty restaurants, and one of every sixteen buildings that are for sale, as for every computer player.
    constexpr size_t kOfEachKind = 4, kMostNeighbours = 4;
    constexpr int32_t kOneOf = 16;
    struct Candidate { Building* b; City::Quote quote; int32_t value; };
    const auto best = [&](List* list, int32_t one_of, bool rents) {
        const WorkList buildings(list);
        std::vector<Candidate> all;
        for (int32_t i = 0; i < buildings->count / one_of; ++i) {
            Building* const b = buildings->at<Building>(one_of == 1 ? i : int32_t(random().in_range(i * one_of, uint32_t((i + 1) * one_of - 1))));
            if (!b || b->company() != -1 || b->hours_of_work() > 0) continue;
            if (const int32_t value = rivals.site_value(player, city, *b); value > 0) all.push_back({b, {}, value});
        }
        std::ranges::stable_sort(all, std::greater{}, &Candidate::value);
        size_t shown = 0;
        for (Candidate& c : all) {
            if (shown == kOfEachKind) break;
            c.quote = city.quote(*c.b, Work::Restaurant, own.number());
            const int32_t cost = rents ? c.quote.rent : c.quote.price;
            const int32_t number = city.position_of(c.b);
            if (cost <= 0 || cost > money || std::ranges::contains(sites, number, &MindView::Site::number)) continue;
            MindView::Site s;
            s.number = number;
            s.city = city_name;
            s.district = where(*c.b);
            (rents ? s.rent : s.price) = cost;
            s.size = rents ? c.b->size_by_sprite() : 0;
            s.guests_nearby = c.value;
            for (int32_t i = 0; i < kCompanies && s.competitors_nearby.size() < kMostNeighbours; ++i) {
                Company* const other = game().company_or_none(i);
                if (!other || other == &own) continue;
                constexpr double kNear = 400;
                for (Restaurant* r : items<Restaurant>(other->restaurants())) {
                    if (std::hypot((r->building()->x() - c.b->x()) >> 1, r->building()->y() - c.b->y()) >= kNear) continue;
                    s.competitors_nearby.push_back(text(other->name()));
                    break;
                }
            }
            sites.push_back(std::move(s));
            ++shown;
        }
    };
    best(city.empty_restaurants(), 1, true);
    best(city.buildings_of(BuildingType::Any, nullptr, true), kOneOf, false);
    return sites;
}
// What is not as it was in the last view.
std::vector<std::string> news_for(Rivals& rivals, Company& own, MindMemory& memory, int32_t level) {
    std::vector<std::string> news;
    std::map<int32_t, MindMemory::Known> restaurants;
    {
        const Locked figures(game().figures_lock());
        for (Restaurant* r : items<Restaurant>(own.restaurants()))
            restaurants[mind_number(*r)] = {text(r->name()), r->stars(),
                r->visits_by_punks() + r->visits_by_thugs() + r->visits_by_couriers() + r->visits_by_gangsters(), r->victims(), r->count_vermin() > 0};
    }
    std::map<int32_t, int32_t> demands;
    std::vector<int32_t> lost;
    for (int32_t i = 0; i < kCompanies; ++i) if (Company* const c = game().company_or_none(i); c && c != &own) {
        if (const int32_t price = c->protection_price()[own.number()]) demands[i] = price;
        if (rivals.rival_of(*c).state() == Plan::CloseDown) lost.push_back(i);
    }
    if (memory.has_seen) {
        for (const auto& [number, before] : memory.restaurants) {
            const auto now_there = restaurants.find(number);
            if (now_there == restaurants.end()) { news.push_back(before.name + " does not exist any more"); continue; }
            const MindMemory::Known& k = now_there->second;
            if (k.stars != before.stars) news.push_back(std::format("{} has {} gourmet stars now, it had {}", k.name, k.stars, before.stars));
            if (k.attackers > before.attackers) news.push_back(k.name + " was attacked by somebody's criminals");
            if (k.victims > before.victims) news.push_back("somebody was killed in " + k.name);
            if (k.vermin && !before.vermin) news.push_back("there is vermin in " + k.name);
        }
        for (const auto& [number, k] : restaurants) if (!memory.restaurants.contains(number)) news.push_back(k.name + " belongs to the company now");
        for (const auto& [company, price] : demands) if (const auto old = memory.demands.find(company); old == memory.demands.end() || old->second != price)
            news.push_back(std::format("{} demands {} protection money a day", text(game().company(company)->name()), price));
        for (const int32_t company : lost) if (!std::ranges::contains(memory.lost, company))
            news.push_back(text(game().company(company)->name()) + " has gone bankrupt");
        if (level != memory.level) news.push_back(std::format("the headquarters have level {} now", level));
        constexpr size_t kMostNews = 8;
        if (news.size() > kMostNews) news.resize(kMostNews);
    }
    memory.restaurants = std::move(restaurants);
    memory.demands = std::move(demands);
    memory.lost = std::move(lost);
    memory.level = level;
    memory.has_seen = true;
    return news;
}
} // namespace

MindView Rivals::view_for(int32_t player) {
    Game& g = game();
    Rival& rival = this->rival(player);
    Company& own = *rival.company();
    City& city = g.played_city();
    const Compass where(city);
    const std::string city_name = text(city.file().name);
    MindView v;
    v.player = player;
    v.year = g.clock().year;
    v.quarter = g.clock().shown_quarter + 1;
    v.hour = g.clock().hour;
    v.days_played = g.quarter();
    v.company = text(own.name());
    v.name = text(own.leader()->name());
    v.goal = "have the highest score of all companies: money, many good restaurants, satisfied guests";
    const double money = shared(own.money());               // the other thread pays wages from it
    v.money = std::max(money, 0.0);
    v.debts = std::max(-money, 0.0);
    v.costs_a_day = costs_a_day(own);
    if (AdCampaign* const a = own.company_advertising(); a && a->running()) v.advertising = a->daily_cost();
    v.mayor_money = int32_t(city.mayor_donations()[own.number()]);
    v.costs_a_day += v.advertising + v.mayor_money;
    v.pizzas = own.recipes_on_menu();
    v.most_pizzas = menu_size(own);
    v.rank = rank_of(own);
    v.score = score_of(own);
    v.headquarters_level = own.level();
    v.gangsters = own.available(int32_t(Role::Gangster));
    v.anger = rival.anger();
    for (int32_t i = 0; i < kGuestGroups; ++i) v.guests.push_back({i, text(phrases::kGuestGroups[i])});
    for (int32_t i = 0; i < kStyles; ++i) v.styles.push_back({i, style_name(i)});

    MindMemory& memory = mind_memory(player);
    {
        const Locked figures(g.figures_lock());     // people come and go while they are counted
        for (Restaurant* r : items<Restaurant>(own.restaurants())) {
            v.places.push_back(describe(*this, *r, own, city_name, where, memory));
            v.costs_a_day += v.places.back().advertising + v.places.back().posters * Move::kPosterMoney;
        }

        for (int32_t i = 0; i < kCompanies; ++i) {
            Company* const c = g.company_or_none(i);
            if (!c || c == &own) continue;
            MindView::Other o{.company = text(c->name()), .player = text(c->leader()->name()), .is_user = i == g.own_player_company(), .rank = rank_of(*c),
                .score = score_of(*c), .places = {}};
            for (Restaurant* r : items<Restaurant>(c->restaurants()))
                o.places.push_back({mind_number(*r), text(r->name()), city_name, where(*r->building()), style_name(r->style()), r->size(), rating_of(*r)});
            v.others.push_back(std::move(o));
        }
    }

    for (int32_t k = 0; k < Move::kKinds; ++k) if (why_not(player, Move::Kind(k)).empty()) v.possible.push_back(Move::Kind(k));
    if (std::ranges::contains(v.possible, Move::Kind::Sabotage))
        for (int32_t s = 0; s < Move::kSabotages; ++s) if (why_not(player, Move::Sabotage(s)).empty()) v.possible_sabotage.push_back(Move::Sabotage(s));

    if (std::ranges::contains(v.possible, Move::Kind::OpenRestaurant)) {
        v.sites = sites_for(*this, player, city_name, where, money);
        if (v.sites.empty()) std::erase(v.possible, Move::Kind::OpenRestaurant);     // not enough money for any
    }

    v.news = news_for(*this, own, memory, v.headquarters_level);
    return v;
}
} // namespace pc2::sim
