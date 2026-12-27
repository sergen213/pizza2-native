// What the guests think of a restaurant: menu, prices, staff and room.
#include "sim/ad_campaign.h"
#include "sim/influence.h"
#include "sim/restaurant_internal.h"
#include <cstdlib>

namespace pc2::sim {
namespace {
RestaurantPorts* g_ports;
using ByType = int[kGuestGroups];

constexpr ByType kWantedPizzas = {4, 7, 9, 5, 10, 3, 6, 8};
constexpr ByType kWantedGrade = {0, 60, 0, 40, 90, 100, 80, 20};
constexpr ByType kWantedCondition = {30, 60, 70, 40, 90, 100, 80, 50};
constexpr ByType kWantedUniformity = {0, 10, 20, 30, 90, 80, 40, 50};
constexpr ByType kWantedPurity = {0, 40, 30, 20, 80, 90, 50, 60};
constexpr ByType kWantedEvenness = {30, 50, 70, 40, 90, 100, 80, 60};
constexpr ByType kWantedDecoration = {25, 20, 35, 15, 45, 50, 40, 30};
constexpr ByType kBestFullness = {15, 30, 50, 35, 20, 25, 40, 45};
constexpr ByType kWantedFreeSides = {7, 5, 5, 6, 8, 8, 7, 6};
constexpr ByType kMostChairs = {6, 8, 7, 5, 3, 1, 2, 4};    // per table

// Staff.
enum Quality { Skill, Speed, Motivation, Health, kQualities };
constexpr ByType kWantedQuality[kQualities] = {
    {65, 75, 85, 70, 95, 100, 90, 80}, {80, 85, 95, 90, 100, 70, 65, 75}, {85, 75, 80, 65, 95, 100, 90, 70}, {70, 75, 65, 85, 90, 95, 80, 100}};
constexpr ByType kBestAge = {20, 23, 26, 32, 29, 38, 41, 35};
constexpr ByType kToleratedGuards = {3, 1, 0, 2, 8, 10, 6, 4};
constexpr ByType kWantedStaff = {6, 7, 8, 5, 11, 12, 9, 10};

// Baking.
constexpr ByType kWantedFreshness = {10, 20, 60, 30, 80, 90, 50, 40};
constexpr ByType kWantedOvenGrade = {1, 1, 2, 1, 3, 3, 2, 2};
constexpr int kSmallOvenMalus[kGuestGroups][6] = {{5, 0, 0, 0, 0, 0}, {20, 15, 10, 5, 0, 0}, {25, 15, 10, 5, 0, 0}, {15, 10, 5, 0, 0, 0},
                                                 {40, 30, 20, 10, 5, 0}, {50, 40, 30, 20, 10, 0}, {30, 20, 10, 5, 0, 0}, {30, 15, 0, 0, 0, 0}};
constexpr int kPoorCookMalus[kGuestGroups][9] = {{15, 10, 5, 0, 0, 0, 0, 0, 0}, {30, 20, 10, 5, 0, 0, 0, 0, 0}, {30, 25, 20, 15, 10, 5, 0, 0, 0},
                                                {20, 15, 10, 5, 0, 0, 0, 0, 0}, {50, 40, 30, 20, 15, 10, 5, 0, 0}, {60, 50, 40, 30, 20, 15, 10, 5, 0},
                                                {40, 30, 20, 10, 5, 0, 0, 0, 0}, {35, 25, 15, 5, 0, 0, 0, 0, 0}};

// What the people in the house are worth to the guests.
struct PresenceEffect { Role role; ByType points; };
constexpr PresenceEffect kPeople[] = {{Role::Guard, {0, -3, -5, 0, 4, 5, 3, 2}}, {Role::Punk, {-7, 0, -5, -3, -17, -20, -15, -11}},
                              {Role::Celebrity, {4, 16, 12, 8, 28, 32, 24, 20}}, {Role::CelebrityGuest, {4, 16, 12, 8, 28, 32, 24, 20}}};
constexpr PresenceEffect kVermin[] = {{Role::Rat, {-1, -2, -2, -3, -6, -7, -5, -4}}, {Role::Cockroach, {-1, -3, -2, -4, -7, -8, -6, -5}},
    {Role::Woodworm, {-1, -1, -1, -1, -2, -3, -2, -2}}};
constexpr ByType kStars = {1, 1, 2, 2, 4, 5, 3, 3};

int with_malus(Restaurant& r, int rating) {
    Player& p = player_of(company_of(r));
    return (100 - 3 * p.talent(Talent::Expert)) * rating / 100;
}
int mean(const int32_t* ratings) {
    int sum = 0;
    for (int t = 0; t < kGuestGroups; ++t) sum += ratings[t];
    return sum / kGuestGroups;
}
// 25 points for a quality that is as wanted, a little more above and less below.
int quality_points(int value, int wanted) { const int d = value - wanted; return (d < 0 ? d >> 2 : d / 5) + 25; }
} // namespace

void set_restaurant_ports(RestaurantPorts& p) { g_ports = &p; }
RestaurantPorts& restaurant_ports() { return *g_ports; }

int Restaurant::rating(int type, bool with_advertising) {
    int sum = staff_rating(type) + room_rating(type) + menu_rating(type), parts = 3;
    if (with_advertising) {
        int32_t advertised;
        const int advertising = advertising_rating(type, &advertised);
        if (advertised) { sum += advertising; ++parts; }
    }
    return clamp_percent(sum / parts + people_bonus(type));
}

int Restaurant::menu_rating(int type) {
    if (!menu_rated()) rate_menu();
    return clamp_percent(with_malus(*this, type == kAll ? mean(menu_ratings()) : menu_ratings()[type]));
}
int Restaurant::price_rating(int type) {
    if (!menu_rated()) rate_menu();
    return clamp_percent(type == kAll ? mean(price_ratings()) : price_ratings()[type]);
}
int Restaurant::advertising_rating(int type, int32_t* exists) {
    Company& c = company_of(*this);
    AdCampaign* const own = c.advertising_of(number());
    *exists = own && own->running();
    return *exists ? clamp_percent(with_malus(*this, (type == kAll ? own->rating(company()) : own->rating_for(company(), type)))) : 0;
}
int Restaurant::staff_rating(int type) {
    int rating = 0;
    if (type == kAll) {
        for (int t = 0; t < kGuestGroups; ++t) rating += staff_ratings()[t];
        rating >>= 3;
    } else rating = staff_ratings()[type];
    return clamp_percent(with_malus(*this, rating));
}

// The menu is this restaurant's own pizza and those of the company.
void Restaurant::rate_menu() {
    City& c = *game().city(city());
    Company& owner = company_of(*this);
    ByType accepted, taste = {};
    for (int t = 0; t < kGuestGroups; ++t) accepted[t] = truncate(accepted_price(c, t));
    menu_rated() = 1;
    int pizzas = 0;
    float price = 0;                        // sum, then mean
    for (int i = 0; i <= owner.recipes_on_menu(); ++i) {
        Recipe* const recipe = i == 0 ? own_pizza().get() : owner.recipe_on_menu(i - 1);
        if (!recipe) continue;
        const double pizza_price = recipe->menu_price(*this, Recipe::kOwnMargin);
        price = float(pizza_price + price);
        ++pizzas;
        for (int t = 0; t < kGuestGroups; ++t) taste[t] += recipe->rating_in_city(*this, t, float(pizza_price));
    }
    price = pizzas ? float(double(price) / pizzas) : 200.0f;
    for (int t = 0; t < kGuestGroups; ++t) {
        const int cheap = price > accepted[t] ? 100 - truncate((double(price) - accepted[t]) * 10) : 100;
        int choice = 100;
        if (pizzas < kWantedPizzas[t]) {
            const int missing = kWantedPizzas[t] - pizzas;
            choice = clamp_percent(100 - missing * missing * missing * missing);
        }
        price_ratings()[t] = cheap;
        menu_ratings()[t] = clamp_percent(std::min(cheap, ((pizzas ? clamp_percent(taste[t] / pizzas) : 0) + choice) >> 1));
    }
}

void Restaurant::rate_staff() {
    int open_slots = 0, workers = 0;        // workers: summed over the open slots
    for (int slot = 0; slot < kSlots; ++slot) {
        if (!open_hours()[slot * 3]) continue;
        for (int i = 0; i < staff().count; ++i) workers += is_on_shift(staff().at<Shift>(i)->employee.get(), uint32_t(slot));
        ++open_slots;
    }
    const int usual_staff = open_slots ? truncate((workers + 0.5) / open_slots) : 0;

    const int count = staff().count;
    int mean[kQualities] = {}, age = 0;
    Employee* boss = nullptr;
    for (int i = 0; i < count; ++i) {
        Employee& e = *staff().at<Shift>(i)->employee;
        if (e.profession() == Profession::Manager) boss = &e;
        mean[Skill] += e.base_skill();
        mean[Speed] += e.speed();
        mean[Motivation] += e.motivation();
        mean[Health] += e.health();
        age += e.age();
    }
    manager() = boss;
    int32_t* const ratings = staff_ratings();
    std::fill_n(ratings, kGuestGroups, 0);
    if (count <= 0) return;
    for (int& m : mean) m /= count;
    age /= count;
    for (int t = 0; t < kGuestGroups; ++t) {
        int& rating = ratings[t];
        for (int q = 0; q < kQualities; ++q) rating += quality_points(mean[q], kWantedQuality[q][t]);
        rating -= std::abs(age - kBestAge[t]);
        if (const int spare = usual_staff - kWantedStaff[t]; spare < 0) rating += 3 * spare;
        if (const int guards = building()->count_visitors(Role::Guard) * company_of(*this).guard_level() - kToleratedGuards[t]; guards > 0)
            rating -= 3 * guards;
        rating += courtesy_bonus();
    }
}
void rate_employee(Employee& e, int32_t (&ratings)[kGuestGroups]) {
    const int qualities[kQualities] = {e.base_skill(), e.speed(), e.motivation(), e.health()};
    for (int t = 0; t < kGuestGroups; ++t) {
        int rating = 0;
        for (int q = 0; q < kQualities; ++q) rating += quality_points(qualities[q], kWantedQuality[q][t]);
        ratings[t] = clamp_percent(rating - std::abs(e.age() - kBestAge[t]));
    }
}

int Restaurant::room_rating(int type) {
    if (!room_rated()) rate_room();
    const int grade = mean_grade(), state = condition();
    int rating = 0;
    for (int t = 0; t < kGuestGroups; ++t) {
        if (!matches(type, t)) continue;
        rate_comfort(t, false);
        int points = (grade - kWantedGrade[t]) >> 3;
        if (const int d = state - kWantedCondition[t]; d < 0) points += d >> 1;
        const int room = std::min(points + layout_ratings()[t], style_ratings()[t]);
        rating += ((comfort_ratings()[t] + 3 * room) >> 2) - 10 * victims();
    }
    if (type == kAll) rating >>= 3;
    // Missions and tasks are always those of the first player.
    Player& first = *game().player(0);
    if (is_users(*this)) {
        if (first.missions()->worse_layout()) rating = rating * 95 / 100;
        if (first.missions()->better_layout()) rating = rating * 110 / 100;
    }
    rating = with_malus(*this, rating);
    if (is_users(*this)) {
        for (int i = 0; i < Player::Tasks::kActive; ++i)
            if (first.tasks()->kind(i) == Player::Tasks::kFurnishedRoom && (style_of_room() == 0 || style_of_room() == 2 || style_of_room() == kBare)) return 0;
    }
    return clamp_percent(rating);
}
void Restaurant::rate_room() {
    FloorPlan plan{};
    room_rated() = 1;
    describe_room(*map(), reinterpret_cast<RoomCells&>(plan));
    measure_styles();
    measure_uniformity();
    measure_style_purity();
    const int cells = measure_fullness(plan);
    measure_chairs(plan);
    measure_evenness(cells, plan);
    measure_free_sides(plan);
    measure_decoration();
    measure_extras();
    measure_ovens();
    measure_faults(plan);
    rate_style();
    rate_layout();
    for (int t = 0; t < kGuestGroups; ++t) layout_ratings()[t] = clamp_percent(layout_ratings()[t] - layout_faults());
}
void Restaurant::rate_style() {
    City& c = *game().city(city());
    const int32_t* const share = style_shares();
    for (int t = 0; t < kGuestGroups; ++t) {
        // The middle two styles are mixed up between city and furniture. Floor and walls count with their number.
        const int liked = (c.furniture_taste(0)[t] * share[0] + c.furniture_taste(1)[t] * share[2] + c.furniture_taste(2)[t] * share[1]
            + c.furniture_taste(3)[t] * share[3]) / 100;
        style_ratings()[t] = (9 * liked + style_of_room() + flooring()) / 5;
    }
}
void Restaurant::rate_layout() {
    const auto at_least = [](int value, int wanted) { return value < wanted ? clamp_percent((value - wanted) * 3 + 100) : 100; };
    for (int t = 0; t < kGuestGroups; ++t) {
        const int look = at_least(uniformity(), kWantedUniformity[t]) + at_least(style_purity(), kWantedPurity[t]) + at_least(evenness(), kWantedEvenness[t]) +
                         at_least(decoration(), kWantedDecoration[t]);
        const int space = clamp_percent(100 - 6 * std::abs(kBestFullness[t] - fullness()));
        const int sides = free_sides() < kWantedFreeSides[t] ? 0 : 100;
        const int chairs = chairs_per_table() > kMostChairs[t] ? (kMostChairs[t] - chairs_per_table() + 2) * 50 : 100;
        layout_ratings()[t] = clamp_percent((look / 4 + (space + sides + chairs) / 3) / 2);
    }
}
// Music, and extras: the simple guest types 0 to 3 and 7 want two or more, the others at most one.
void Restaurant::rate_comfort(int type, bool only_music) {
    const int music_points = music() == -1 ? 0 : clamp_percent(game().city(city())->music_taste(music())[type]);
    const bool simple = type <= 3 || type == 7;
    const int n = extras();
    const int extra_points = simple ? (n >= 2 ? 100 : n == 1 ? 70 : 30) : (n >= 4 ? 0 : n == 3 ? 30 : n == 2 ? 70 : 100);
    comfort_ratings()[type] = only_music ? music_points : (music_points + extra_points) / 2;
}

int Restaurant::people_bonus(int type) {
    Building* const house = building().get();
    if (!house) return 0;
    const auto level = [&](Role role) { const int n = house->count_visitors(role); return n > 0 ? std::min(n / 5 + 1, 4) : 0; };
    int bonus = 0;
    for (int t = 0; t < kGuestGroups; ++t) {
        if (!matches(type, t)) continue;
        for (const PresenceEffect& e : kPeople) bonus += house->count_visitors(e.role) * e.points[t];
        if (house->influence()) bonus += (house->influence()->medals() / 60 + stars()) * kStars[t];
        for (const PresenceEffect& e : kVermin) bonus += level(e.role) * e.points[t];
    }
    return type == kAll ? bonus / kGuestGroups : bonus;
}

// How well a pizza is made here: ingredients, oven, cooks. Not limited to 0..100.
int Restaurant::baking_rating(int /*never used*/, int type) {
    int piles = 0, freshness = 0;
    for (int i = 0; i < stocks().count; ++i) {
        const Stock* const s = stocks().at<Stock>(i);
        if (s && s->delivered) { ++piles; freshness += s->freshness; }
    }
    if (piles) freshness /= piles;
    int rating = 100;
    if (const int d = freshness - kWantedFreshness[type]; d < 0) rating += (freshness < 0 ? 4 : 2) * d;

    constexpr uint8_t kOven = uint8_t(FurnitureKind::Oven);
    oven_grade() = mean_grade_of(kOven);
    if (const int d = oven_grade() - kWantedOvenGrade[type]; d < 0) rating += 10 * d;
    const int state = mean_condition(kOven);
    const int power = rounded(float(state * double(0.01f) * mean_oven_size(kOven)));
    rating -= power < 0 ? 100 : kSmallOvenMalus[type][std::min(power, 5)];

    int cooks = 0, skill = 0;
    for (int i = 0; i < staff().count; ++i) {
        Employee* const e = staff().at<Shift>(i)->employee.get();
        if (e && e->profession() == Profession::Cook) { ++cooks; skill += e->skill(); }
    }
    return rating - kPoorCookMalus[type][cooks ? std::clamp(skill / cooks / 12, 0, 8) : 0];
}

int Restaurant::cleanliness() { return std::max(100 - 3 * litter().count, 0); }

int Restaurant::condition() {
    constexpr int kKinds = 20;
    float sum[kKinds] = {};
    int count[kKinds] = {}, all = 0;
    for (int i = 0; i < furniture().count; ++i) {
        Furniture* const f = furniture().at<Furniture>(i);
        if (!f) continue;
        const int kind = f->type_of()->kind();
        sum[kind] = float(double(f->condition()) + sum[kind]);
        ++count[kind];
        ++all;
    }
    if (!all) return 0;
    const auto of = [&](FurnitureKind k) { const int i = int(k); return double(count[i] ? float(double(sum[i]) / count[i]) : 0.0f); };
    using enum FurnitureKind;
    // Kinds that are missing count as worn out.
    const float mean = float((of(Extra) + of(Oven) + of(Fourth) + of(Table) + of(Chair)) * 0.2f);
    return rounded(std::clamp(mean, 0.0f, 100.0f));
}

int Restaurant::stock_level() {
    constexpr int kFull = 200'000;
    const int piles = stocks().count;
    if (!piles) return 0;
    int grams = 0;
    for (int i = 0; i < piles; ++i) if (const Stock& s = *stocks().at<Stock>(i); s.delivered) grams += s.grams;
    return (grams * 100 + kFull - 1) / (piles * kFull);
}
int Restaurant::mean_motivation() {
    const int count = staff().count;
    int sum = 0;
    for (int i = 0; i < count; ++i) sum += staff().at<Shift>(i)->employee->motivation();
    return count ? sum / count : 0;
}
int Restaurant::job_load(int job) {
    const SlotReport& last = reports()[(game().three_hours() - 1) & 7];
    if (!last.present[job] || !last.steps) return 0;
    return truncate((1.0 - double(last.idle[job]) / last.present[job]) * 100);
}
} // namespace pc2::sim
