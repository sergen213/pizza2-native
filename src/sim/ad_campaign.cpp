// Advertising of a company, a restaurant or on posters: its cost, and how much each group of guests likes it.
#include "sim/ad_campaign.h"
#include <algorithm>
#include "sim/company.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/player.h"
#include "sim/restaurant.h"
#include "sim/animation.h"

namespace pc2::sim {
namespace {
constexpr int32_t kUsualFrom = 45, kUsualTo = 55;   // what guests expect of any restaurant
constexpr int32_t kUsual = 40;                      // rating of advertising that says nothing
// How much more or less than usual a slogan pleases a group of guests, in steps of 5.
constexpr int8_t kSlogans[][kGuestGroups] = {{6, 1, -2, -4, 2, -2, -6, -2}, {5, 0, 3, 5, -5, -6, 6, -4}, {4, 2, 0, 1, -2, -5, 0, 2},
    {-6, -2, 6, -6, 6, 2, 2, -3},
                                            {2, 4, -6, -3, 5, 1, -5, 0},   {3, 5, -4, -2, 0, -3, -4, 5}, {0, -4, 5, 2, -3, 4, 4, -6},
                                            {-3, -5, -5, 4, -6, 6, 5, 3},
                                            {1, 3, 2, 0, 4, 0, -2, -5},    {-2, -3, 1, 3, 1, 3, 3, 1},  {-5, -6, 4, -5, 3, 5, 1, 6},
                                            {-4, 6, -3, 6, -4, -4, -3, 4}
                                            };
// Celebrities have no column: they get the first number of the next slogan, and with the last slogan the one that follows the table in the original.
// It is so large that the calculation overflows; this is kept, too.
int32_t liking(int32_t slogan, int32_t group) {
    constexpr int32_t kBehindTheTable = 5'648'580;
    if (group < kGuestGroups) return kSlogans[slogan - 1][group];
    return size_t(slogan) < std::size(kSlogans) ? kSlogans[slogan][0] : kBehindTheTable;
}
int32_t product(int32_t a, int32_t b) { return int32_t(uint32_t(a) * uint32_t(b)); }
int32_t aspect(Restaurant& r, int32_t group, int32_t praise) {
    switch (praise) {
    case AdCampaign::Prices: return r.price_rating(group);
    case AdCampaign::Menu: return r.menu_rating(group);
    case AdCampaign::Room: return r.room_rating(group);
    case AdCampaign::Staff: return r.staff_rating(group);
    default: return 0;
    }
}
int32_t mean_aspect(Company& c, int32_t group, int32_t praise) {
    int32_t sum = 0;
    const int32_t count = c.restaurants().count;
    for (int32_t i = 0; i < count; ++i) sum += aspect(*c.restaurants().at<Restaurant>(i), group, praise);
    return sum / count;
}
// The fields in the order of the file.
template <class C, class Visit> void visit_saved(C& c, Visit visit) {
    for (int32_t* const f : {&c.running(), reinterpret_cast<int32_t*>(&c.kind()), &c.slogan(), &c.praises(), &c.ingredient(), &c.against(), &c.daily_cost(),
        &c.place(),
                             &c.restaurant(), &c.unused_24(), &c.effect()}) visit(*f);
}
} // namespace

void AdCampaign::create() {
    vtable() = host().vtable(Class::AdCampaign);
    running() = slogan() = praises() = ingredient() = daily_cost() = unused_24() = effect() = 0;
    kind() = Kind::Restaurant;
    against() = place() = restaurant() = kNone;
}
void AdCampaign::load(Reader& in) {
    vtable() = host().vtable(Class::AdCampaign);
    visit_saved(*this, [&in](int32_t& f) { in.get(f); });
}
void AdCampaign::save(Writer& out) { visit_saved(*this, [&out](int32_t& f) { out.put(f); }); }
void* AdCampaign::destroy_and_release(int32_t release) {
    vtable() = host().vtable(Class::AdCampaign);
    if (release & 1) host().release(this);
    return this;
}
static constexpr int32_t kUsualCostOfCompany = 10'000, kUsualCostOfRestaurant = 5'000, kUsualCostOfPoster = 3'500;    // a day
void AdCampaign::set_kind(Kind k) {
    kind() = k;
    if (k == Kind::Company) daily_cost() = kUsualCostOfCompany;
    else if (k == Kind::Restaurant) daily_cost() = kUsualCostOfRestaurant;
    else if (k == Kind::Poster) daily_cost() = kUsualCostOfPoster;
}
void AdCampaign::start(int32_t on, int32_t company) {
    if (on) effect() = expected_effect(company);
    running() = on;
}
int32_t AdCampaign::strength(int32_t cost) {
    if (cost == kNone) cost = daily_cost();
    if (kind() == Kind::Company) return cost * 100 / kUsualCostOfCompany;
    if (kind() == Kind::Restaurant) return cost * 100 / kUsualCostOfRestaurant;
    return 100;
}
int32_t AdCampaign::rating(int32_t company) {
    int32_t sum = 0;
    for (int32_t group = 0; group < kGuestGroups; ++group) sum += rating_for(company, group);
    return sum >> 3;
}
// What is praised should be better than at the rival, or than usual.
int32_t AdCampaign::rating_for(int32_t company, int32_t group) {
    Company& own = *game().company(company);
    if (!own.restaurants().count) return 0;
    int32_t value = slogan() ? (liking(slogan(), group) + 8) * 5 : kUsual;
    Company* const other = against() > 0 ? game().company(against()).get() : nullptr;
    for (const int32_t praise : {Prices, Menu, Room, Staff}) {
        if (!(praises() & praise)) continue;
        int32_t low = kUsualFrom, high = kUsualTo;
        if (other && other->restaurants().count > 0) {
            const int32_t theirs = mean_aspect(*other, group, praise);
            low = theirs - 5;
            high = theirs + 5;
        }
        const bool for_one = kind() == Kind::Restaurant || kind() == Kind::Poster;
        Restaurant* const advertised = for_one ? own.restaurants().at<Restaurant>(restaurant()) : nullptr;
        if (for_one && !advertised) continue;               // it is given up; the original crashes
        const int32_t ours = for_one ? aspect(*advertised, group, praise) : mean_aspect(own, group, praise);
        if (ours < low) value -= (low - ours) >> 2;
        if (ours > high) value += (ours - high) >> 1;
    }
    const int32_t shown = product(strength(kNone), value - kUsual) / 100 + kUsual;
    const int32_t percent = 100 - 3 * game().player_of(own).talent(Talent::Salesperson);   // a good salesperson makes it worse, as in the original
    return std::clamp(product(percent, shown) / 100, 0, 100);
}
int32_t AdCampaign::expected_effect(int32_t company) {
    const int32_t r = rating(company);
    return r < kUsual ? kUsual - r : whole((r - kUsual) * 1.8);
}
// The left half of the bar has 36 pixels, the right one 64.
int32_t bar_length(int32_t rating) { return rating < 50 ? rating * 18 / 25 : (rating - 50) * 32 / 25 + 36; }
} // namespace pc2::sim
