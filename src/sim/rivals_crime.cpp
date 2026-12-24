#include <algorithm>
#include <iterator>
#include "sim/building.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/rival_ports.h"
#include "sim/rivals.h"
#include "sim/rounding.h"

namespace pc2::sim {
namespace {
// Results of annoying somebody, as the original counts them.
enum Result : int32_t { kNothing = 0, kSucceeded = 1, kNoMoney = 2, kNotNow = 3, kLater = 4 };
constexpr int32_t kNobody = -1;
constexpr int32_t kAngerPerCrime = 3, kReliefAfterDestruction = 20;

int32_t talent(Company& c, Talent t) { return game().players()[c.player_number()]->talent(t); }
int32_t with_percent(int32_t price, int32_t percent) { return price * percent / 100; }
bool pay_crime(Company& c, float price) { return rival_ports().pay(c, CompanyExpense::Crime, price, true); }
} // namespace

void Rivals::change_anger(int32_t player, int32_t change) {
    const int32_t rule = game().city().special();
    if (!rival_ports().settings().free_game && (rule == 4 || rule == 6 || rule == 9)) return;   // missions without crime
    int16_t& anger = rival(player).anger();
    anger = std::clamp<int16_t>(int16_t(anger + change), 0, 100);
}
void Rivals::change_anger_of(int32_t company, int32_t change) {
    Company* const c = game().company(company);
    if (c && rival_of(*c).is_computer()) change_anger(c->player_number(), change);
}
void Rivals::anger_by_loss(int32_t company) {
    constexpr int32_t kAnger = 5;
    for (int32_t i = 0; i < kPlayers; ++i) if (rival(i).company_number() == company) { change_anger(i, kAnger); return; }
}

Outcome Rivals::manage_gangsters(int32_t player) {
    Rival& r = rival(player);
    Company& c = *r.company();
    RivalPorts& ports = rival_ports();
    const Role role = random().next() & 1 ? Role::Gangster : Role::Thug;
    if (ports.available(c, role) < ports.most_staff(c, role)) hire_crook(c, role);
    // Training when there is much more money than it costs. An angry one is less careful.
    const auto is_rich = [&](int32_t price, int32_t times) { return c.cash() > (100 - r.anger()) * price * times; };
    if (const int32_t price = ports.thug_training_price(c); price != -1 && is_rich(price, 6) && pay_crime(c, float(price))) ports.train_thugs(c);
    if (const int32_t price = ports.gangster_training_price(c); price != -1 && is_rich(price, 9) && pay_crime(c, float(price))) ports.train_gangsters(c);
    return Outcome::Done;
}
bool Rivals::hire_crook(Company& c, Role role) {
    RivalPorts& ports = rival_ports();
    int32_t base, price;
    switch (role) {
    case Role::Gangster: base = 4; price = 20'000; break;
    case Role::Thug: base = 4; price = 10'000; break;
    case Role::Courier: base = 2; price = 5'000; break;
    default: return false;
    }
    const int32_t most = std::min(ports.most_staff(c, role), (rival_of(c).anger() >> 5) + base);
    if (ports.available(c, role) + 1 >= most) return false;
    const int32_t percent = (10 - talent(c, Talent::Gangster)) * 10;
    Person* const p = ports.find_free(role);
    if (!p) return false;
    if (pay_crime(c, float(double(percent) * float(price) * 0.01f))) ports.hire(c, *p, role);
    return true;
}
// Is there enough for this and some more? Angry and bold ones need less.
bool Rivals::can_afford(Company& c, int32_t price) {
    Rival& r = rival_of(c);
    const int32_t some = truncate(((100 - r.anger()) * 2 * 0.01 + 1) * price);
    const int32_t needed = truncate(((100 - r.boldness()) * 8 * 0.01 + 1) * some);
    return needed < truncate(c.cash());
}

// Competitors who sell us protection: we refuse when we earn much more than they do or when it costs too much of our profit.
Outcome Rivals::check_protection(int32_t player) {
    Game& g = game();
    RivalPorts& ports = rival_ports();
    Company& own = *rival(player).company();
    const int32_t payer = rival(player).company_number();
    for (int32_t i = 0, count = g.company_count(); i < count; ++i) {
        Company& other = *g.company(i);
        if (!other.protection_price()[payer]) continue;
        const int32_t profit = truncate(ports.profit_of_last_year(own)), his = truncate(ports.profit_of_last_year(other));
        const bool is_stronger = profit * 100 > (20 - ports.settings().difficulty) * his * 10;
        const bool is_dear = other.protection_price()[payer] > profit >> 3;
        if (other.protects()[payer]) {
            if (!is_stronger && !is_dear) continue;
            ports.end_protection(other, payer, own.number());
            if (g.is_own(&other)) ports.protection_news(RivalPorts::News::ProtectionEnds, own);
        } else if (!is_stronger && !is_dear) {
            ports.start_protection(other, payer);
            if (g.is_own(&other)) ports.protection_news(RivalPorts::News::ProtectionStarts, own);
        }
    }
    return Outcome::Done;
}

Outcome Rivals::annoy(int32_t player) {
    constexpr int32_t kMostAttempts = 10;
    Rival& r = rival(player);
    const int32_t now = int32_t(game().clock().total_hours);
    if (now < r.next_annoyance()) return Outcome::Done;
    r.next_annoyance() = ((100 - r.anger()) >> 1) + 1 + now;
    Company& c = *game().company(r.company_number());
    const int32_t level = rival_ports().level(c);
    if (!level) return Outcome::Done;
    if (r.annoyance() == Annoyance::None) {
        r.annoyance() = Annoyance(random().in_range(1, uint32_t(level)));   // the headquarters decide what is possible
        int32_t& variant = r.annoyance_variant();
        switch (r.annoyance()) {
        case Annoyance::Official: variant = random().next() & 3; break;
        case Annoyance::Punks: case Annoyance::Vermin: case Annoyance::Kidnapping: variant = random().next() & 1; break;
        case Annoyance::Gang: variant = random().next() & 1 ? 3 : random().next() % 3; break;
        case Annoyance::Destruction: variant = 0; break;
        default: break;
        }
        r.annoyance_attempts() = 0;
    }
    int32_t result = kNothing;
    if (Restaurant* const victim = choose_victim(player)) {
        const int32_t variant = r.annoyance_variant();
        constexpr int32_t kRats = 0x1a, kCockroaches = 0x1b, kWoodworms = 0x1c, kStinkBomb = 0x2d;     // what a courier brings
        switch (r.annoyance()) {
        case Annoyance::Official: result = order_inspection(c, *victim); break;
        case Annoyance::Punks:
            if (variant == 0) result = send_punk(c, *victim);
            else if (variant == 1) result = send_punks(c, *victim);
            break;
        case Annoyance::Vermin:
            if (variant == 0) result = send_courier(c, *victim, kCockroaches);
            else if (variant == 1) result = send_courier(c, *victim, kWoodworms);
            break;
        case Annoyance::Gang:
            if (variant == 0) result = send_courier(c, *victim, kRats);
            else if (variant == 1) result = send_courier(c, *victim, kStinkBomb);
            else if (variant == 2) result = send_thugs(c, *victim);
            else if (variant == 3) result = extort(c, *victim);
            break;
        // The original does not look at the results of these two, so the anger stays and the next idea follows at once.
        case Annoyance::Kidnapping: if (variant == 0) kidnap(c, *victim); break;
        case Annoyance::Destruction: if (variant == 0) destroy(c, *victim); break;
        default: break;
        }
    }
    const auto forget_it = [&] { r.annoyance() = Annoyance::None; r.annoyance_variant() = -1; };
    switch (result) {
    case kSucceeded:
        change_anger(player, -kAngerPerCrime);
        forget_it();
        return Outcome::Done;
    case kNoMoney: return Outcome::Done;        // the same thing later
    case kNotNow:
        ++r.annoyance_attempts();
        if (int32_t(random().in_range(0, kMostAttempts)) < r.annoyance_attempts()) forget_it();
        else r.next_annoyance() = now + 1;
        return Outcome::Done;
    case kLater:
        r.next_annoyance() = now + 1;
        return Outcome::Done;
    default:
        forget_it();
        r.next_annoyance() = now;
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
        Company& c = *g.company(i);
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
    RivalPorts& ports = rival_ports();
    if (ports.count_vermin(r) || ports.cleanliness(r) <= kDirty) return order_inspection(c, r, kHygiene);
    for (int32_t i = 0, count = r.staff().count; i < count; ++i) {
        Shift* const s = r.staff().at<Shift>(i);
        if (s && (s->employee->motivation() <= kPoor || ports.health(*s->employee) <= kPoor)) return order_inspection(c, r, kLabour);
    }
    return kNotNow;
}
int32_t Rivals::order_inspection(Company& c, Restaurant& r, int32_t office) {
    constexpr int32_t kPrice = 1'000;
    RivalPorts& ports = rival_ports();
    if (r.official_expected()[office]) return kNotNow;
    Person* const official = ports.find_official(office);
    if (!official) return kNotNow;
    if (!pay_crime(c, float(with_percent(kPrice, 100 - 3 * talent(c, Talent::Politician))))) return kNoMoney;
    City& city = game().city(r.city());
    if (int32_t(random().in_range(0, 99)) <= city.official_consent()[c.number()][office]) {
        ports.send_official(*official, r, office, c.number());
        ++c.annoyances();
    }
    return kSucceeded;
}

int32_t Rivals::send_punk(Company& c, Restaurant& r) {
    constexpr int32_t kPrice = 10'000;
    RivalPorts& ports = rival_ports();
    Person* const punk = ports.find_unemployed(Role::Punk);
    if (!punk) return kNotNow;
    if (ports.count_guards(r) > 0 && int32_t(random().in_range(0, 10)) < ports.settings().difficulty) return kNotNow;
    if (ports.count_visitors(*r.building(), Role::Punk) > 0) return kNotNow;
    pay_crime(c, float(with_percent(kPrice, 10 - talent(c, Talent::Gangster))));    // when there is no money he comes for nothing
    ports.go_to(*punk, Errand::Visit, *r.building());
    ports.set_job(*punk, Job::Harass);
    punk->company() = c.number();
    ++c.annoyances();
    return kSucceeded;
}
int32_t Rivals::send_punks(Company& c, Restaurant& r) {
    constexpr int32_t kPrice = 50'000;
    RivalPorts& ports = rival_ports();
    int32_t count = 1;
    const int32_t guards = ports.count_guards(r);
    if (guards > 1) {
        if (int32_t(random().in_range(0, 10)) < ports.settings().difficulty) return kNotNow;
        count = int32_t(random().in_range(3, 6));
    } else if (guards == 1) count = random().next() & 3;
    if (ports.count_visitors(*r.building(), Role::Punk) > 0) return kNotNow;
    const int32_t price = with_percent(kPrice, 10 - talent(c, Talent::Gangster));
    for (; count > 0; --count) {
        Person* const punk = ports.find_unemployed(Role::Punk);
        if (!punk) break;
        if (!pay_crime(c, float(price))) break;
        ports.go_to(*punk, Errand::Visit, *r.building());
        ports.set_job(*punk, Job::PlantBomb);
        punk->company() = c.number();
        ++c.annoyances();
    }
    return kSucceeded;
}

int32_t Rivals::send_courier(Company& c, Restaurant& r, int32_t load) {
    struct Load { int32_t kind; Job job; int32_t price; };
    static constexpr Load kLoads[] = {{0x1a, Job::ReleaseRats, 5'000}, {0x1b, Job::ReleaseCockroaches, 10'000}, {0x1c, Job::ReleaseWoodworms, 10'000}, {0x2d, Job::PlantStinkBomb, 5'000}};
    RivalPorts& ports = rival_ports();
    if (ports.available(c, Role::Courier) < 2) hire_crook(c, Role::Courier);
    const Hireling* const h = ports.find_idle(c, Role::Courier);
    if (!h) return kNotNow;
    Person* const courier = game().person(h->person);
    if (!courier) return kNotNow;
    const Load& l = *std::ranges::find(kLoads, load, &Load::kind);
    // Guards who know their business make it dearer.
    if (!pay_crime(c, float(with_percent(l.price, 100 + 30 * talent(*game().company(r.company()), Talent::Guard))))) return kNotNow;
    ports.send_courier(*courier, r, l.job);
    ++c.annoyances();
    return kSucceeded;
}

// Offers protection for a twentieth of the smaller profit.
int32_t Rivals::extort(Company& c, Restaurant& r) {
    constexpr int32_t kShare = 20, kShareInTrouble = 25, kLeast = 1'000;
    Game& g = game();
    RivalPorts& ports = rival_ports();
    const int32_t payer = r.company();
    Company& victim = *g.company(payer);
    const bool pays_already = c.protects()[payer];
    const int32_t his = truncate(ports.profit_of_last_year(victim));
    const int32_t difference = truncate(ports.profit_of_last_year(c) - his);
    int32_t price;
    if (difference < 0) {
        if ((random().next() & 3) != 3) return kSucceeded;
        price = his / kShareInTrouble;
    } else price = difference / kShare;
    price = std::min(price, his / kShare);
    if (price < kLeast) return kSucceeded;
    if (pays_already) {                         // a new price has to be half as high again
        if (price * 2 < c.protection_price()[payer] * 3) return kSucceeded;
        ports.end_protection(c, payer, c.number());
        if (g.is_own(&victim)) ports.protection_news(RivalPorts::News::ProtectionTaken, victim);
    }
    if (Hireling* const h = ports.find_idle(c, Role::Gangster)) {
        ports.demand_protection(c, r, price, *h);
        if (g.is_own(&victim)) ports.protection_demanded(c, price);
    }
    return kSucceeded;
}

int32_t Rivals::send_thugs(Company& c, Restaurant& r) {
    constexpr int32_t kPrice = 5'000, kLeastGroup = 3;
    RivalPorts& ports = rival_ports();
    const int32_t thugs = ports.idle(c, Role::Thug);
    if (!thugs || !remove_guards(c, r)) return kSucceeded;
    const int32_t count = int32_t(random().in_range(1, uint32_t(std::max(thugs, kLeastGroup))));
    if (!can_afford(c, count * kPrice)) return kNoMoney;
    bool sent = false;
    for (int32_t i = 0; i < count; ++i) sent |= send_thug(c, r);
    if (sent && r.company() == game().own_player_company()) ports.sound_alarm();
    return kSucceeded;
}
// The original has the test the wrong way round: when there is a thug it gives up. Without one it would read an address of 0, but
// send_thugs() has counted them.
bool Rivals::send_thug(Company&, Restaurant&) { return false; }

int32_t Rivals::kidnap(Company& c, Restaurant& r) {
    constexpr int32_t kPrice = 10'000, kHoursPerSlot = 3, kDay = 24, kSoon = 4;
    Game& g = game();
    RivalPorts& ports = rival_ports();
    if (!can_afford(c, kPrice)) return kNoMoney;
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
        const int32_t skill = ports.skill(*s.employee);
        if (best && best_skill >= skill) continue;
        best = s.employee.get();
        best_skill = skill;
    }
    if (!best) return kNotNow;
    Person& victim = ports.person_of(*best);
    if (ports.is_being_abducted(victim)) return kNotNow;
    const Hireling* const h = ports.weakest_idle(c, Role::Gangster);
    if (!h) return kNotNow;
    Person* const gangster = g.person(h->person);
    if (!gangster) return kNotNow;
    if (pay_crime(c, float(kPrice))) {
        ports.send_armed(*gangster, r, Job::Abduct);
        gangster->partner() = victim.id();
    }
    return kSucceeded;
}

int32_t Rivals::destroy(Company& c, Restaurant& r) {
    constexpr int32_t kPrice = 100'000;
    RivalPorts& ports = rival_ports();
    const bool headquarters = random().next() & 1;
    if (ports.available(c, Role::Courier) < 2) { hire_crook(c, Role::Courier); return kSucceeded; }
    if (!can_afford(c, kPrice)) return kNoMoney;
    if (!remove_guards(c, r)) return kSucceeded;
    const Hireling* const h = ports.find_idle(c, Role::Courier);
    if (!h) return kNotNow;
    Person* const bomber = game().person(h->person);
    if (!bomber) return kNotNow;
    if (!headquarters) {
        if (!send_gangster(c, r) || !send_gangster(c, r)) return kNotNow;
        if (pay_crime(c, float(kPrice))) ports.send_courier(*bomber, r, Job::PlantFireBomb);
    } else {
        Building* const target = game().company(r.company())->headquarters().get();
        if (!target) return kSucceeded;
        if (!send_gangster(c, *target) || !send_gangster(c, *target)) return kNotNow;
        ports.send_bomber(*bomber, *target);    // for nothing
    }
    change_anger(c.player_number(), -kReliefAfterDestruction);
    return kSucceeded;
}

// Gangsters against the guards of a restaurant. True: there are none, or somebody is on the way.
bool Rivals::remove_guards(Company& c, Restaurant& r) {
    constexpr int32_t kPrice = 5'000;
    RivalPorts& ports = rival_ports();
    const int32_t gangsters = ports.idle(c, Role::Gangster);
    int32_t needed = (rival_of(c).anger() + 50) * ports.count_guards(r) * game().company(r.company())->guard_level() / 100;
    if (!needed) return true;
    if (ports.on_the_way(Job::FrightenGuests, Role::Gangster, *r.building(), c.number())) return true;
    if (gangsters <= 0) return false;
    needed /= c.gangster_level();
    if (needed > gangsters || !can_afford(c, needed * kPrice) || needed <= 0) return false;
    bool sent = false;
    for (; needed > 0; --needed) {
        if (!send_gangster(c, r)) { if (!sent) return false; break; }
        sent = true;
        ++c.attacks();
    }
    if (r.company() == game().own_player_company()) ports.sound_alarm();
    return sent;
}
bool Rivals::send_gangster(Company& c, Restaurant& r) {
    constexpr float kPrice = 5'000;
    const Hireling* const h = rival_ports().find_idle(c, Role::Gangster);
    if (!h) return false;
    Person* const p = game().person(h->person);
    if (!p || !pay_crime(c, kPrice)) return false;
    rival_ports().send_armed(*p, r, Job::FrightenGuests);
    return true;
}
bool Rivals::send_gangster(Company& c, Building& headquarters) {
    constexpr float kPrice = 5'000;
    RivalPorts& ports = rival_ports();
    const Hireling* const h = ports.find_idle(c, Role::Gangster);
    if (!h) return false;
    Person* const p = game().person(h->person);
    if (!p || !pay_crime(c, kPrice)) return false;
    ports.set_job(*p, Job::Fight);
    ports.go_to(*p, Errand::AttackHeadquarters, headquarters);
    if (headquarters.company() == game().own_player_company()) ports.sound_alarm();
    return true;
}
} // namespace pc2::sim
