// What computer players do against each other: annoyances, attacks, bombs and abductions.
#include <algorithm>
#include <iterator>
#include "sim/annoyance_prices.h"
#include "sim/building.h"
#include "sim/settings.h"
#include "sim/city_work_ports.h"
#include "sim/company.h"
#include "sim/fights.h"
#include "sim/game.h"
#include "sim/game_queries.h"
#include "sim/host.h"
#include "sim/person.h"
#include "sim/rival_news.h"
#include "sim/rivals.h"
#include "sim/rounding.h"
#include "sim/sound.h"
#include "sim/visits.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
constexpr int32_t kAngerPerCrime = 3, kReliefAfterDestruction = 20;
constexpr int32_t kRats = 0x1a, kCockroaches = 0x1b, kWoodworms = 0x1c, kStinkBomb = 0x2d;     // what a courier brings
constexpr int32_t kPunkPrice = 10'000, kPunksPrice = 50'000, kInspectionPrice = 1'000, kKidnappingPrice = 10'000, kDestructionPrice = 100'000;
constexpr int32_t kLeastProtection = 1'000, kShareForProtection = 20;

int32_t talent(Company& c, Talent t) { return game().player(c.player())->talent(t); }
int32_t with_percent(int32_t price, int32_t percent) { return price * percent / 100; }
bool pay_crime(Company& c, float price) { return c.pay(Expense::Crime, price, true, kAll); }
} // namespace

void Rivals::change_anger(int32_t player, int32_t change) {
    const int32_t rule = game().played_city().special();
    if (!city_work_ports().settings().free_game && (rule == 4 || rule == 6 || rule == 9)) return;   // missions without crime
    int16_t& anger = rival(player).anger();
    anger = std::clamp<int16_t>(int16_t(anger + change), 0, 100);
}
void Rivals::change_anger_of(int32_t company, int32_t change) {
    Company* const c = game().company_or_none(company);
    if (c && rival_of(*c).is_computer()) change_anger(c->player(), change);
}
void Rivals::anger_by_loss(int32_t company) {
    constexpr int32_t kAnger = 5;
    for (int32_t i = 0; i < kPlayers; ++i) if (rival(i).company_number() == company) { change_anger(i, kAnger); return; }
}

Outcome Rivals::manage_gangsters(int32_t player) {
    Rival& r = rival(player);
    Company& c = *r.company();
    const Role role = random().next() & 1 ? Role::Gangster : Role::Thug;
    if (c.available(int32_t(role)) < c.most_staff(role)) hire_crook(c, role);
    // Training when there is much more money than it costs. An angry one is less careful.
    const auto is_rich = [&](int32_t price, int32_t times) { return c.money() > (100 - r.anger()) * price * times; };
    if (const int32_t price = c.thug_training_price(); price != -1 && is_rich(price, 6) && pay_crime(c, float(price))) c.train_thugs();
    if (const int32_t price = c.gangster_training_price(); price != -1 && is_rich(price, 9) && pay_crime(c, float(price))) c.train_gangsters();
    return Outcome::Done;
}
bool Rivals::hire_crook(Company& c, Role role) {
    if (role != Role::Gangster && role != Role::Thug && role != Role::Courier) return false;
    if (c.available(int32_t(role)) + 1 >= most_crooks(c, role)) return false;
    Person* const p = find_person(game(), role, true);
    if (!p) return false;
    if (pay_crime(c, crook_price(c, role))) c.hire(p->id(), role);
    return true;
}
// The last one is never hired.
int32_t Rivals::most_crooks(Company& c, Role role) {
    const int32_t base = role == Role::Courier ? 2 : 4;
    return std::min(c.most_staff(role), (rival_of(c).anger() >> 5) + base);
}
float Rivals::crook_price(Company& c, Role role) {
    constexpr int32_t kGangster = 20'000, kThug = 10'000, kOther = 5'000;
    const int32_t price = role == Role::Gangster ? kGangster : role == Role::Thug ? kThug : kOther;
    const int32_t percent = (10 - talent(c, Talent::Gangster)) * 10;
    return float(double(percent) * float(price) * 0.01f);
}
// Is there enough for this and some more? Angry and bold ones need less.
bool Rivals::can_afford(Company& c, int32_t price) { return cash_wanted(c, price) < truncate(c.money()); }
int32_t Rivals::cash_wanted(Company& c, int32_t price) {
    Rival& r = rival_of(c);
    const int32_t some = truncate(((100 - r.anger()) * 2 * 0.01 + 1) * price);
    return truncate(((100 - r.boldness()) * 8 * 0.01 + 1) * some);
}

// Competitors who sell us protection: we refuse when we earn much more than they do or when it costs too much of our profit.
Outcome Rivals::check_protection(int32_t player) {
    Game& g = game();
    Company& own = *rival(player).company();
    const int32_t payer = rival(player).company_number();
    for (int32_t i = 0, count = g.company_count(); i < count; ++i) {
        Company& other = *g.company_or_none(i);
        if (!other.protection_price()[payer]) continue;
        const int32_t profit = truncate(own.profit_of_last_year()), his = truncate(other.profit_of_last_year());
        const bool is_stronger = profit * 100 > (20 - city_work_ports().settings().difficulty) * his * 10;
        const bool is_dear = other.protection_price()[payer] > profit >> 3;
        if (other.protects()[payer]) {
            if (!is_stronger && !is_dear) continue;
            other.end_protection(payer, own.number(), true);
            if (g.is_own(&other)) tell_of_protection(Protection::Ends, own);
        } else if (!is_stronger && !is_dear) {
            other.start_protection(payer);
            if (g.is_own(&other)) tell_of_protection(Protection::Starts, own);
        }
    }
    return Outcome::Done;
}

int32_t Rivals::hours_between_annoyances(int32_t player) { return ((100 - rival(player).anger()) >> 1) + 1; }
Outcome Rivals::annoy(int32_t player) {
    constexpr int32_t kMostAttempts = 10;
    Rival& self = rival(player);
    const int32_t now = int32_t(game().clock().total_hours);
    if (now < self.next_annoyance()) return Outcome::Done;
    self.next_annoyance() = now + hours_between_annoyances(player);
    Company& company = *game().company_or_none(self.company_number());
    const int32_t level = company.level();
    if (!level) return Outcome::Done;
    if (self.annoyance() == Annoyance::None) {
        self.annoyance() = Annoyance(random().in_range(1, uint32_t(level)));   // the headquarters decide what is possible
        int32_t& variant = self.annoyance_variant();
        switch (self.annoyance()) {
        case Annoyance::Official: variant = random().next() & 3; break;
        case Annoyance::Punks: case Annoyance::Vermin: case Annoyance::Kidnapping: variant = random().next() & 1; break;
        case Annoyance::Gang: variant = random().next() & 1 ? 3 : random().next() % 3; break;
        case Annoyance::Destruction: variant = 0; break;
        default: break;
        }
        self.annoyance_attempts() = 0;
    }
    int32_t result = kNothing;
    if (Restaurant* const victim = choose_victim(player)) {
        const int32_t variant = self.annoyance_variant();
        switch (self.annoyance()) {
        case Annoyance::Official: result = order_inspection(company, *victim); break;
        case Annoyance::Punks:
            if (variant == 0) result = send_punk(company, *victim);
            else if (variant == 1) result = send_punks(company, *victim);
            break;
        case Annoyance::Vermin:
            if (variant == 0) result = send_courier(company, *victim, kCockroaches);
            else if (variant == 1) result = send_courier(company, *victim, kWoodworms);
            break;
        case Annoyance::Gang:
            if (variant == 0) result = send_courier(company, *victim, kRats);
            else if (variant == 1) result = send_courier(company, *victim, kStinkBomb);
            else if (variant == 2) result = send_thugs(company, *victim);
            else if (variant == 3) result = extort(company, *victim);
            break;
        // The original does not look at the results of these two, so the anger stays and the next idea follows at once.
        case Annoyance::Kidnapping: if (variant == 0) kidnap(company, *victim); break;
        case Annoyance::Destruction: if (variant == 0) destroy(company, *victim); break;
        default: break;
        }
    }
    const auto forget_it = [&] { self.annoyance() = Annoyance::None; self.annoyance_variant() = -1; };
    switch (result) {
    case kSucceeded:
        change_anger(player, -kAngerPerCrime);
        forget_it();
        return Outcome::Done;
    case kNoMoney: return Outcome::Done;        // the same thing later
    case kNotNow:
        ++self.annoyance_attempts();
        if (int32_t(random().in_range(0, kMostAttempts)) < self.annoyance_attempts()) forget_it();
        else self.next_annoyance() = now + 1;
        return Outcome::Done;
    case kLater:
        self.next_annoyance() = now + 1;
        return Outcome::Done;
    default:
        forget_it();
        self.next_annoyance() = now;
        return Outcome::TryAgain;
    }
}

// Large companies are chosen more often; those who pay for protection and those who have lost never.
Restaurant* Rivals::choose_victim(int32_t player) {
    constexpr int kMostLots = 50, kAttempts = 10;
    Game& g = game();
    Rival& r = rival(player);
    int32_t lots[kMostLots], count = 0;
    for (int32_t i = 0, companies = g.company_count(); i < companies && count < kMostLots; ++i) {
        if (i == r.company_number() || r.company()->protects()[i]) continue;
        Company& c = *g.company_or_none(i);
        if (rival_of(c).state() == Plan::CloseDown) continue;
        for (int32_t n = c.restaurants().count + 2; n > 0 && count < kMostLots; --n) lots[count++] = i;
    }
    if (!count) return nullptr;
    for (int attempt = 0; attempt < kAttempts; ++attempt) {
        const int32_t victim = lots[random().in_range(0, uint32_t(count - 1))];    // used as the number of a player, which is the same
        Restaurant* const place = restaurant(victim, int32_t(random().below(uint32_t(rival(victim).company()->restaurants().count))), true);
        if (place && !place->building()->hours_of_work() && place->pending_change() == Restaurant::NoChange) return place;
    }
    return nullptr;
}

// Only where something can be found: vermin and dirt, or somebody who is ill or has had enough.
int32_t Rivals::order_inspection(Company& c, Restaurant& r) {
    constexpr int32_t kHygiene = 0, kLabour = 1, kDirty = 40, kPoor = 20;
    if (r.count_vermin() || r.cleanliness() <= kDirty) return order_inspection(c, r, kHygiene);
    for (int32_t i = 0, count = r.staff().count; i < count; ++i) {
        Shift* const s = r.staff().at<Shift>(i);
        if (s && (s->employee->motivation() <= kPoor || s->employee->health() <= kPoor)) return order_inspection(c, r, kLabour);
    }
    return kNotNow;
}
int32_t Rivals::order_inspection(Company& c, Restaurant& r, int32_t office) {
    if (r.official_expected()[office]) return kNotNow;
    Person* const official = find_official(game(), office);
    if (!official) return kNotNow;
    if (!pay_crime(c, float(price_of(c, r, Move::Sabotage::Inspection)))) return kNoMoney;
    City& city = *game().city(r.city());
    if (int32_t(random().in_range(0, 99)) <= city.official_consent()[c.number()][office]) {
        send_official(*official, r, office, c.number(), true);
        ++c.annoyances();
    }
    return kSucceeded;
}

int32_t Rivals::send_punk(Company& c, Restaurant& r) {
    Person* const punk = find_unemployed(game(), Role::Punk);
    if (!punk) return kNotNow;
    if (r.count_guards() > 0 && int32_t(random().in_range(0, 10)) < city_work_ports().settings().difficulty) return kNotNow;
    if (r.building()->count_visitors(Role::Punk) > 0) return kNotNow;
    pay_crime(c, float(price_of(c, r, Move::Sabotage::Punk)));    // when there is no money he comes for nothing
    punk->go_to(*r.building(), Errand::Visit);
    punk->set_job(Job::Harass);
    punk->hired_by() = c.number();
    ++c.annoyances();
    return kSucceeded;
}
int32_t Rivals::send_punks(Company& c, Restaurant& r) {
    int32_t count = 1;
    const int32_t guards = r.count_guards();
    if (guards > 1) {
        if (int32_t(random().in_range(0, 10)) < city_work_ports().settings().difficulty) return kNotNow;
        count = int32_t(random().in_range(3, 6));
    } else if (guards == 1) count = random().next() & 3;
    if (r.building()->count_visitors(Role::Punk) > 0) return kNotNow;
    const int32_t price = price_of(c, r, Move::Sabotage::Graffiti);
    for (; count > 0; --count) {
        Person* const punk = find_unemployed(game(), Role::Punk);
        if (!punk) break;
        if (!pay_crime(c, float(price))) break;
        punk->go_to(*r.building(), Errand::Visit);
        punk->set_job(Job::PlantBomb);
        punk->hired_by() = c.number();
        ++c.annoyances();
    }
    return kSucceeded;
}

int32_t Rivals::send_courier(Company& c, Restaurant& r, int32_t load) {
    struct Load { int32_t kind; Job job; Move::Sabotage sabotage; };
    static constexpr Load kLoads[] = {{kRats, Job::ReleaseRats, Move::Sabotage::Rats}, {kCockroaches, Job::ReleaseCockroaches, Move::Sabotage::Cockroaches},
                                      {kWoodworms, Job::ReleaseWoodworms, Move::Sabotage::Woodworms},
                                      {kStinkBomb, Job::PlantStinkBomb, Move::Sabotage::StinkBomb}
                                      };
    if (c.available(int32_t(Role::Courier)) < 2) hire_crook(c, Role::Courier);
    const Henchman* const h = c.find_idle(Role::Courier);
    if (!h) return kNotNow;
    Person* const courier = game().person(h->person);
    if (!courier) return kNotNow;
    const Load& l = *std::ranges::find(kLoads, load, &Load::kind);
    if (!pay_crime(c, float(price_of(c, r, l.sabotage)))) return kNotNow;
    sim::send_courier(*courier, r, l.job);
    ++c.annoyances();
    return kSucceeded;
}

// Offers protection for a twentieth of the smaller profit.
int32_t Rivals::extort(Company& c, Restaurant& r) {
    constexpr int32_t kShareInTrouble = 25;
    Game& g = game();
    const int32_t payer = r.company();
    Company& victim = *g.company_or_none(payer);
    const bool pays_already = c.protects()[payer];
    const int32_t his = truncate(victim.profit_of_last_year());
    const int32_t difference = truncate(c.profit_of_last_year() - his);
    int32_t price;
    if (difference < 0) {
        if ((random().next() & 3) != 3) return kSucceeded;
        price = his / kShareInTrouble;
    } else price = difference / kShareForProtection;
    price = std::min(price, his / kShareForProtection);
    if (price < kLeastProtection) return kSucceeded;
    if (pays_already) {                         // a new price has to be half as high again
        if (price * 2 < c.protection_price()[payer] * 3) return kSucceeded;
        c.end_protection(payer, c.number(), true);
        if (g.is_own(&victim)) tell_of_protection(Protection::Taken, victim);
    }
    if (Henchman* const h = c.find_idle(Role::Gangster)) {
        c.demand_protection(&r, price, h);
        if (g.is_own(&victim)) tell_of_demand(c, price);
    }
    return kSucceeded;
}

int32_t Rivals::send_thugs(Company& c, Restaurant& r) {
    constexpr int32_t kPrice = 5'000, kLeastGroup = 3;
    const int32_t thugs = c.idle(Role::Thug);
    if (!thugs || !remove_guards(c, r)) return kSucceeded;
    const int32_t count = int32_t(random().in_range(1, uint32_t(std::max(thugs, kLeastGroup))));
    if (!can_afford(c, count * kPrice)) return kNoMoney;
    bool sent = false;
    for (int32_t i = 0; i < count; ++i) sent |= send_thug(c, r);
    if (sent && r.company() == game().own_player_company()) window_ports().sound().play_alarm_music();
    return kSucceeded;
}
// The original has the test the wrong way round: when there is a thug it gives up. Without one it would read an address of 0, but
// send_thugs() has counted them.
bool Rivals::send_thug(Company&, Restaurant&) { return false; }

int32_t Rivals::kidnap(Company& c, Restaurant& r) {
    constexpr int32_t kHoursPerSlot = 3, kDay = 24, kSoon = 4;
    Game& g = game();
    if (!can_afford(c, kKidnappingPrice)) return kNoMoney;
    // The best cook or waiter whose work ends soon.
    const int32_t then = g.clock().hour + kSoon;
    Employee* best = nullptr;
    int32_t best_skill = 0;
    for (int32_t i = 0, count = r.staff().count; i < count; ++i) {
        Shift& s = *r.staff().at<Shift>(i);
        if (s.employee->profession() != Profession::Cook && s.employee->profession() != Profession::Waiter) continue;
        int32_t hours = (s.slot + 3) * kHoursPerSlot - then;
        if (hours >= kDay) hours -= kDay;
        if (hours <= -kDay) hours += kDay;
        if (std::abs(hours) >= 3) continue;
        const int32_t skill = s.employee->skill();
        if (best && best_skill >= skill) continue;
        best = s.employee.get();
        best_skill = skill;
    }
    if (!best) return kNotNow;
    Person& victim = *best->person();
    if (is_being_abducted(victim)) return kNotNow;
    const Henchman* const h = c.weakest_idle(Role::Gangster);
    if (!h) return kNotNow;
    Person* const gangster = g.person(h->person);
    if (!gangster) return kNotNow;
    if (pay_crime(c, float(kKidnappingPrice))) {
        send_armed(*gangster, r, Job::Abduct);
        gangster->partner() = victim.id();
    }
    return kSucceeded;
}

int32_t Rivals::destroy(Company& c, Restaurant& r) { return blow_up(c, r, random().next() & 1); }
int32_t Rivals::blow_up(Company& c, Restaurant& r, bool headquarters) {
    if (c.available(int32_t(Role::Courier)) < 2) { hire_crook(c, Role::Courier); return kSucceeded; }
    if (!can_afford(c, kDestructionPrice)) return kNoMoney;
    if (!remove_guards(c, r)) return kSucceeded;
    const Henchman* const h = c.find_idle(Role::Courier);
    if (!h) return kNotNow;
    Person* const bomber = game().person(h->person);
    if (!bomber) return kNotNow;
    if (!headquarters) {
        if (!send_gangster(c, r) || !send_gangster(c, r)) return kNotNow;
        if (pay_crime(c, float(kDestructionPrice))) sim::send_courier(*bomber, r, Job::PlantFireBomb);
    } else {
        Building* const target = game().company_or_none(r.company())->headquarters().get();
        if (!target) return kSucceeded;
        if (!send_gangster(c, *target) || !send_gangster(c, *target)) return kNotNow;
        send_bomber(*bomber, *target, Job::BlowUpHeadquarters);    // for nothing
    }
    change_anger(c.player(), -kReliefAfterDestruction);
    return kSucceeded;
}

int32_t Rivals::price_of(Company& c, Restaurant& r, Move::Sabotage s) {
    // Guards who know their business make couriers dearer.
    const auto courier = [&](int32_t price) {
        return with_percent(price, 100 + kVerminPercentForTalent * talent(*game().company_or_none(r.company()), Talent::Guard));
    };
    switch (s) {
    using enum Move::Sabotage;
    case Inspection: return with_percent(kInspectionPrice, 100 - 3 * talent(c, Talent::Politician));
    case Punk: return with_percent(kPunkPrice, kPunkPercent - talent(c, Talent::Gangster));
    case Graffiti: return with_percent(kPunksPrice, kPunkPercent - talent(c, Talent::Gangster));      // for each one
    case Rats: case StinkBomb: return courier(kSmallVermin);
    case Cockroaches: case Woodworms: return courier(kLargeVermin);
    case Extortion: return 0;
    case Kidnapping: return kKidnappingPrice;
    case DestroyRestaurant: case DestroyHeadquarters: return kDestructionPrice;
    }
    return 0;
}
int32_t Rivals::commit(Company& c, Restaurant& r, Move::Sabotage s) {
    switch (s) {
    using enum Move::Sabotage;
    case Inspection: return order_inspection(c, r);
    case Punk: return send_punk(c, r);
    case Graffiti: return send_punks(c, r);
    case Rats: return send_courier(c, r, kRats);
    case Cockroaches: return send_courier(c, r, kCockroaches);
    case Woodworms: return send_courier(c, r, kWoodworms);
    case StinkBomb: return send_courier(c, r, kStinkBomb);
    case Extortion: return extort(c, r);
    case Kidnapping: return kidnap(c, r);
    case DestroyRestaurant: return blow_up(c, r, false);
    case DestroyHeadquarters: return blow_up(c, r, true);
    }
    return kNothing;
}

// Gangsters against the guards of a restaurant. True: there are none, or somebody is on the way.
bool Rivals::remove_guards(Company& c, Restaurant& r) {
    constexpr int32_t kPrice = 5'000;
    const int32_t gangsters = c.idle(Role::Gangster);
    int32_t needed = (rival_of(c).anger() + 50) * r.count_guards() * game().company_or_none(r.company())->guard_level() / 100;
    if (!needed) return true;
    if (count_on_the_way(game(), Job::FrightenGuests, Role::Gangster, r.building().get(), c.number())) return true;
    if (gangsters <= 0) return false;
    needed /= c.gangster_level();
    if (needed > gangsters || !can_afford(c, needed * kPrice) || needed <= 0) return false;
    bool sent = false;
    for (; needed > 0; --needed) {
        if (!send_gangster(c, r)) { if (!sent) return false; break; }
        sent = true;
        ++c.attacks();
    }
    if (r.company() == game().own_player_company()) window_ports().sound().play_alarm_music();
    return sent;
}
bool Rivals::send_gangster(Company& c, Restaurant& r) {
    constexpr float kPrice = 5'000;
    const Henchman* const h = c.find_idle(Role::Gangster);
    if (!h) return false;
    Person* const p = game().person(h->person);
    if (!p || !pay_crime(c, kPrice)) return false;
    send_armed(*p, r, Job::FrightenGuests);
    return true;
}
bool Rivals::send_gangster(Company& c, Building& headquarters) {
    constexpr float kPrice = 5'000;
    const Henchman* const h = c.find_idle(Role::Gangster);
    if (!h) return false;
    Person* const p = game().person(h->person);
    if (!p || !pay_crime(c, kPrice)) return false;
    p->set_job(Job::Fight);
    p->go_to(headquarters, Errand::AttackHeadquarters);
    if (headquarters.company() == game().own_player_company()) window_ports().sound().play_alarm_music();
    return true;
}
} // namespace pc2::sim
