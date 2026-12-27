// The mayor, the officials, medals and contests of a town.
#include <algorithm>
#include <cstdio>
#include <vector>
#include "sim/city.h"
#include "sim/rivals.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/items.h"
#include "sim/messages.h"
#include "sim/person.h"
#include "sim/player.h"
#include "sim/recipe.h"
#include "sim/restaurant.h"
#include "sim/sound.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/visits.h"
#include "sim/window_events.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
Medal* new_medal() {
    auto* const m = static_cast<Medal*>(host().allocate(sizeof(Medal)));
    m->create();
    return m;
}
constexpr int32_t kOrdered = 2;             // an inspection that a competitor ordered
constexpr int32_t kUnscheduled = -1;
constexpr int32_t kMayor = 12;              // in the place of an office

void announce_medal(MedalKind kind, Restaurant& r) {
    const int32_t statement = kind == MedalKind::BestRestaurant ? statement::kBestRestaurant : statement::kBestRoom;
    game().messages().tell(statement, MessageKind::General, 4, 1, r.building().get(), false, texts()[text_id::kMedalAwarded],
        texts()[text_id::kBestRestaurantOfYear]);
}

void add_percent(int32_t& value, int32_t change) { value = std::clamp(value + change, 0, 100); }
int32_t politician(Company& c) { return game().player_of(c).talent(Talent::Politician); }
int32_t restaurants_in(City& city) {
    int32_t n = 0;
    for (int i = 0; i < kCompanies; ++i)
        if (Company* const c = game().company_or_none(i))
            for (Restaurant* r : items<Restaurant>(c->restaurants())) n += r->city() == city.number();
    return n;
}
Restaurant* any_restaurant(Company& c) {
    if (c.restaurants().count <= 0) return nullptr;
    return c.restaurants().at<Restaurant>(int32_t(random().in_range(0, uint32_t(c.restaurants().count - 1))));
}
} // namespace

// --- The mayor
int32_t City::best_sponsor() {
    if (game().player(0)->missions()->mayor_gifts()) return game().own_player_company();
    int32_t best = kNobody;
    for (int32_t i = 0; i < kCompanies; ++i) if (mayor_donations()[i] > (best == kNobody ? 0 : mayor_donations()[best])) best = i;
    return best;
}
int32_t City::smallest_sponsor() {
    int32_t smallest = kNobody;
    constexpr int32_t kMoreThanAny = 999'999'999;
    uint32_t least = kMoreThanAny;
    for (int32_t i = 0; i < kCompanies; ++i) {
        if (!game().company_or_none(i) || mayor_donations()[i] >= least) continue;
        least = mayor_donations()[i];
        smallest = i;
    }
    return smallest;
}
void City::donate_to_mayor(int32_t company, uint32_t amount) {
    mayor_donations()[company] = amount;
    if (int32_t& gifts = game().player(0)->missions()->mayor_gifts())
        for (int i = 0; i < kCompanies; ++i) if (game().company_or_none(i) && mayor_donations()[i] < amount) { --gifts; break; }
    update_mayor_favour();
    tell_window(game().page(), kMayorPaid);
}
void City::pay_mayor_donations() {
    for (int i = 0; i < kCompanies; ++i) {
        Company* const c = game().company_or_none(i);
        uint32_t& donation = mayor_donations()[i];
        if (!c || !donation || c->pay(Expense::MayorDonation, float(donation), true, kAll)) continue;
        donation = 0;
        mayor_favour()[i] = 0;
        add_percent(mayor_favour()[i], politician(*c) * 3);
    }
}
void City::update_mayor_favour() {
    const int32_t best = best_sponsor();
    for (int32_t i = 0; i < kCompanies; ++i) {
        Company* const c = game().company_or_none(i);
        if (!c) continue;
        const uint32_t donation = mayor_donations()[i];
        int32_t change = 0;
        constexpr int32_t kForTheBest = 8, kForNothing = -12;
        if (i == best) change = kForTheBest;
        else if (!donation) change = kForNothing;
        else {
            const uint32_t highest = mayor_donations()[best];
            change = donation < highest / 4 ? -8 : donation < highest / 2 ? -5 : donation < highest * 2 / 3 ? -3 : donation > highest * 3 / 4 ? 2 : 0;
        }
        add_percent(mayor_favour()[i], change + politician(*c));
    }
}
void City::send_mayor() {
    if (!restaurants_in(*this)) return;
    const int32_t sponsor = best_sponsor();
    constexpr int32_t kPercentToSponsor = 36;
    const bool to_sponsor = int32_t(random().in_range(0, 100)) <= kPercentToSponsor && sponsor != kNobody;
    Company& c = *game().company_or_none(to_sponsor ? sponsor : int32_t(random().in_range(0, uint32_t(game().company_count() - 1))));
    Restaurant* const r = any_restaurant(c);
    if (!r) return;
    for (Person* p : items<Person>(game().people())) {
        if (p->role() != Role::Mayor) continue;
        if (p->job() == Job::None && p->hidden() && p->inside() != 1) {
            sim::send_official(*p, *r, kMayor, -1, false);
            ++events()[int(CityEvent::MayorVisits)][c.number()];
        }
        return;
    }
}

// --- Officials
int32_t City::inspection_share(int32_t company) {
    constexpr int32_t kFullShare = 101;                         // so that nobody is without a share
    int32_t all = 0;
    for (int i = 0; i < kCompanies; ++i) if (game().company_or_none(i)) all += kFullShare - official_favour()[i];
    return (kFullShare - official_favour()[company]) * 100 / all;
}
void City::send_official() {
    Person* official = nullptr;
    int32_t office = 0;
    for (int tries = 0; !official; ++tries) {
        if (tries == 4) return;
        office = int32_t(random().in_range(0, kOffices - 1));
        for (Person* p : items<Person>(game().people()))
            if (p->role() == Role::Official && p->partner() == office && p->job() == Job::None && !p->inside()) { official = p; break; }
    }
    int32_t lots[kCompanies] = {}, all = 0;
    for (int i = 0; i < kCompanies; ++i) if (game().company_or_none(i)) all += lots[i] = inspection_share(i);
    // One number too many can come up; the original then reads what happens to lie on its stack. Here nobody is inspected.
    int32_t drawn = int32_t(random().in_range(0, uint32_t(all)));
    if (drawn == all) return;
    int32_t company = 0;
    while (drawn >= lots[company]) drawn -= lots[company++];
    if (Restaurant* const r = any_restaurant(*game().company_or_none(company))) sim::send_official(*official, *r, office, -1, false);
}
City::Inspections& City::inspections(Office o) {
    constexpr size_t kPlace[kOffices] = {1, 0, 2};
    return inspections_by_place()[kPlace[size_t(o)]];
}
void City::finish_inspection(Office office, Restaurant& r, int32_t order, int32_t client) {
    const int32_t skill = client == kNobody ? 0 : game().player_of(*game().company_or_none(client)).talent(Talent::Purchaser);
    if (order > kUnscheduled) game().rivals()->anger_by_loss(r.company());
    const int32_t violation = office == Office::Hygiene ? r.hygiene_problem() : office == Office::Labour ? r.staff_problem() : r.crime_problem();
    Inspections& statistics = inspections(office);
    ++statistics.all;
    if (order > kUnscheduled) ++statistics.ordered;
    // The client finds it harder to order the next inspection after a success, and easier after a false alarm.
    int32_t* const consent = order == kOrdered && client != kNobody ? &official_consent()[client][int(office)] : nullptr;
    if (violation) {
        ++statistics.with_violation;
        if (r.company() == game().own_player_company()) ++violations()[violation - 1].own;
        ++violations()[violation - 1].all;
        game().company_or_none(r.company())->lose_official_favour();
        if (consent) *consent = std::max(0, *consent * 5 / 10 + skill * 3);
    } else if (consent) *consent = std::min(100, *consent * 18 / 10);
    if (&r == game().shown_restaurant().get())
        window_ports().sound().say(int32_t(Role::Official), violation ? sentence::kViolationFound : sentence::kNothingFound, true);
}

// --- Prizes
void City::award_medals() {
    // The mayor's favour lowers what a restaurant must reach.
    constexpr int32_t kUsualDemand = 50;
    const auto enough = [this](Restaurant& r) { return (kUsualMayorFavour - mayor_favour()[r.company()]) / 8 + kUsualDemand; };
    if (Restaurant* const r = best_restaurant(-1); r && r->rating(-1, true) > enough(*r)) {
        Company& c = *game().company_or_none(r->company());
        Player& player = game().player_of(c);
        Medal* const medal = new_medal();
        medal->kind = MedalKind::BestRestaurant;
        player.medals().add(medal);
        if (r->company() == game().own_player_company()) game().missions().check(Mission::WinContest);
        ++events()[int(CityEvent::RestaurantMedals)][c.number()];
        if (player.is_human()) announce_medal(medal->kind, *r);
    }
    if (Restaurant* const r = best_room(); r && r->room_rating(kAll) > enough(*r)) {
        Company& c = *game().company_or_none(r->company());
        Player& player = game().player_of(c);
        Medal* const medal = new_medal();
        if (r->company() == game().own_player_company()) game().missions().check(Mission::WinContest);
        medal->kind = MedalKind::BestRoom;
        player.medals().add(medal);
        ++events()[int(CityEvent::RoomMedals)][c.number()];
        if (player.is_human()) announce_medal(medal->kind, *r);
    }
}
int32_t City::event_count(CityEvent event, int32_t company) {
    const auto& counts = events()[int(event)];
    if (company != kNobody) return company >= 0 && company < kCompanies ? counts[company] : 0;
    int32_t sum = 0;
    for (const int32_t n : counts) sum += n;
    return sum;
}
void City::start_contest() {
    int32_t rivals = -1;
    for (int i = 0; i < kCompanies; ++i) if (Company* const c = game().company_or_none(i)) rivals += c->contest_entry() == 0;
    contest_group() = int32_t(random().in_range(0, kGuestGroups - 1));
    constexpr int32_t kPrizePerRival = 5000, kHoursAgainstOne = 12, kLeastHours = 3;
    contest_prize() = rivals * kPrizePerRival;
    contest_hours() = contest_duration() = kHoursAgainstOne / rivals + kLeastHours; // the page of the contest wants at least one rival
}
void City::finish_contest() {
    int32_t highest = 0, best = 0;
    for (int i = 0; i < kCompanies; ++i) {
        Company* const c = game().company_or_none(i);
        if (!c || (c->contest_entry() != 0 && !game().is_own(c))) continue;
        Recipe* const recipe = c->contest_recipe().get();
        if (recipe) recipe->rate(c->number());
        const int32_t rating = recipe ? recipe->rating_of(contest_group()) : 0;
        if (rating > highest) { highest = rating; best = c->number(); }
    }
    Company& winner = *game().company_or_none(best);
    ++winner.contests_won();
    winner.earn(Income::ContestPrize, float(contest_prize()), kAll, false);
    if (game().is_own(&winner)) {
        game().missions().note(Mission::WinContest);
        game().missions().check(Mission::WinContest);
    }
    Medal* const medal = new_medal();
    medal->kind = MedalKind::Contest;
    game().player_of(winner).medals().add(medal);
    {
        char text[256];
        std::snprintf(text, sizeof text, texts()[text_id::kContestWinner], winner.name());
        game().messages().tell(statement::kNone, MessageKind::Town, 1, 2, nullptr, false, texts()[text_id::kContestIsOver], text);
    }
    contest_group() = contest_hours() = contest_prize() = contest_duration() = 0;
    for (int i = 0; i < kCompanies; ++i) if (Company* const c = game().company_or_none(i)) c->contest_entry() = -1;
}
} // namespace pc2::sim
