// Pages about criminals, guards and the police, and about the headquarters of a competitor.
#include <cstdio>
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/game.h"
#include "sim/game_people.h"
#include "sim/game_queries.h"
#include "sim/object_windows.h"
#include "sim/player.h"
#include "sim/restaurant.h"
#include "sim/rounding.h"
#include "sim/sound.h"
#include "sim/texts.h"
#include "sim/visits.h"
#include "sim/warehouse.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
constexpr int32_t kHelp = 8000;
constexpr int32_t kNoJob = 72, kGuardTitle = 408;           // phrases
int32_t name_of(Role criminal) { return criminal == Role::Punk ? 94 : criminal == Role::Courier ? 95 : criminal == Role::Gangster ? 96 : 97; }

// What a criminal who has a job is going to do.
void show_task(gui::Window& w, int32_t id, Person& p) {
    enum { kPaint = 86, kHarass = 85, kAttackRestaurant = 93, kProtectionMoney = 1003, kAttackHeadquarters = 1680, kSmash = 87, kBeatSomebody = 1676,
           kBombHeadquarters = 89, kBombRestaurant = 90, kBombWarehouse = 1681, kBringCrate = 92 };
    Building& where = *p.building();
    Restaurant* const r = restaurant_of(game(), where.company(), where.premises());
    int32_t phrase = 0;
    const char* name = r ? r->name() : nullptr;             // of the place, where the phrase has room for one
    switch (p.role()) {
    case Role::Punk: phrase = p.job() == Job::PlantBomb ? kPaint : kHarass; break;
    case Role::Gangster:
        phrase = where.type() != BuildingType::Restaurant ? kAttackHeadquarters : p.job() == Job::FrightenGuests ? kAttackRestaurant : kProtectionMoney;
        break;
    case Role::Thug: phrase = p.job() == Job::SmashFurniture ? kSmash : kBeatSomebody; break;
    default:
        if (p.job() == Job::BlowUpHeadquarters) phrase = kBombHeadquarters;
        else if (p.job() == Job::PlantFireBomb) phrase = kBombRestaurant;
        else if (p.job() == Job::BlowUpWarehouse) {
            Company* const c = game().company_or_none(where.company());
            Warehouse* const house = c ? c->warehouses().at<Warehouse>(where.premises()) : nullptr;
            phrase = kBombWarehouse;
            name = house ? house->name() : nullptr;
        } else phrase = kBringCrate;
        break;
    }
    const bool needs_name = phrase == kBombRestaurant || phrase == kBombWarehouse;
    if (needs_name && !name) w.set_text(id, "");            // the building has gone
    else print(w, id, texts()[phrase], name);
}
void show_no_strength(gui::Window& w, const StrengthTexts& ids) { // of a punk or courier
    show_number(w, ids.level, 1);
    for (const int32_t id : {ids.success, ids.strength, ids.health}) show_number(w, id, 0);
}
Building* headquarters_of_user() { return own_company().headquarters().get(); }
} // namespace

// ---- criminals ----------------------------------------------------------------------------------------------------------------------------
void show_criminal(gui::Window& w) {
    enum { kProfession = 1167, kHealth = 8001, kTask = 8004, kCompany = 8027, kPolice = 8040, kPolicePrice = 8042, kPoliceShare, kPoliceEnd = 8046, kLogo = 8046 };
    constexpr StrengthTexts kStrength{8033, 8007, 8006, 8008};
    constexpr int32_t kPolicePrice1 = 1000;
    Person& p = *game().shown_person();
    const Role role = p.role();
    Company* const c = role == Role::Punk ? nullptr : game().company_or_none(p.hired_by());
    window_ports().sound().say(int32_t(role), 0, true);
    w.show(8047, role == Role::Punk);
    w.show(8038, role == Role::Thug);
    w.show(8039, role == Role::Courier);
    w.show(8037, role == Role::Gangster);
    w.set_value(kHealth, p.health());
    if (p.job() != Job::None && p.inside()) {
        show_money(w, kPolicePrice, kPolicePrice1);
        show_percent(w, kPoliceShare, played_city().police_share(game().own_player_company()));
    }
    if (p.job() == Job::None) w.set_text(kTask, texts()[kNoJob]);
    if (p.job() == Job::None || !p.inside()) for (int32_t id = kPolice; id < kPoliceEnd; ++id) w.hide_now(id);
    if (p.job() != Job::None) show_task(w, kTask, p);
    w.set_text(kProfession, texts()[name_of(role)]);
    if (c) {
        w.set_text(kCompany, c->name());
        show_logo(w, kLogo, c);
    } else {
        w.set_text(kCompany, texts()[16]);
        show_visible(w, {kLogo, 8028, 8026}, false);
    }
    // The strength is that of his company. Who works for nobody has none; the original crashes.
    if (c && (role == Role::Gangster || role == Role::Thug)) show_strength(w, *c, role, kStrength);
    else show_no_strength(w, kStrength);
}
void on_criminal_event(gui::Window&, int32_t id, gui::Note note, uint32_t) {
    constexpr int32_t kCallPolice = 8040, kPrice = 1000, kNotForGangsters = 1714;
    if (note != gui::Note::Button) return;
    if (id == kHelp) help("In_fremder gangster.txt", 405);
    else if (id == kCallPolice) {
        if (game().shown_person()->role() == Role::Gangster) warn(kNotForGangsters);
        else if (call_police(kPrice)) ++own_company().police_calls();
    }
}
void on_assign_criminals_event(gui::Window&, int32_t id, gui::Note note, uint32_t) {
    if (note == gui::Note::Button && id == kHelp) help("In_gangster Auswahl.txt", 413);
}

static void show_own_criminal_now(gui::Window& w) {
    enum { kGoHome = 1155, kAllGoHome, kOrders = 1143, kProfession = 1167, kHealth = 8001, kTask = 8004 };
    constexpr StrengthTexts kStrength{8013, 8007, 8006, 8008};
    struct { Role role; int32_t coming, there; } constexpr kCompanions[] = {{Role::Courier, 8023, 8016}, {Role::Thug, 8024, 8018}, {Role::Gangster, 8025, 8020}};
    Game& g = game();
    Person& p = *g.shown_person();
    const Role role = p.role();
    w.show(8030, role == Role::Punk);
    w.show(1136, role == Role::Thug);
    w.show(8026, role == Role::Courier);
    w.show(1133, role == Role::Gangster);
    w.set_value(kHealth, p.health());
    if (p.job() == Job::None) {
        w.set_text(kTask, texts()[kNoJob]);
        show_visible(w, {kGoHome, kAllGoHome, kOrders}, false);
        for (const auto& c : kCompanions) {
            show_number(w, c.coming, 0);
            show_number(w, c.there, 0);
        }
    } else {
        show_visible(w, {kGoHome, kAllGoHome, kOrders}, true);
        Building* const where = p.building().get();
        const int32_t own = g.own_player_company();
        for (const auto& c : kCompanions) {
            show_number(w, c.coming, count_on_the_way(g, Job::None, c.role, where, own));
            show_number(w, c.there, count_at_work(g, Job::None, c.role, where, own));
        }
        if (role != Role::Punk) show_task(w, kTask, p);
    }
    if (role == Role::Gangster || role == Role::Thug) show_strength(w, own_company(), role, kStrength);
    else if (role == Role::Courier) show_no_strength(w, kStrength);
    else return;
    w.set_text(kProfession, texts()[name_of(role)]);
}
void show_own_criminal(gui::Window& w) {
    window_ports().sound().say(int32_t(game().shown_person()->role()), 0, true);
    show_own_criminal_now(w);
}
void on_own_criminal_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    enum { kGoHome = 1155, kAllGoHome };
    if (note == gui::Note::Button) {
        if (id == kHelp) return help("In_gangster.txt", 412);
        if (id != kGoHome && id != kAllGoHome) return;
        Person& p = *game().shown_person();
        if (id == kAllGoHome) give_up_jobs_at(game(), p.building().get(), false, &p);
        p.give_up_job();
        if (p.inside()) p.sent_away() = 1;
        show_own_criminal_now(w);
    } else if (note == gui::Note::Answer && id == kPeopleHaveMoved && game().shown_person()) show_own_criminal_now(w);
}

// ---- the jail, where they can be hired ----------------------------------------------------------------------------------------------------
namespace {
struct Hiring {
    Role role;
    int32_t level;                                          // of the headquarters
    int32_t price;                                          // for the untalented
    SpecialPrice special;
    int32_t text, count, button, others[3];                 // ids of elements
    int32_t at_home, away, most, elsewhere;
};
constexpr SpecialPrice hiring(Reward r) { return {r, false, Reward::None, Punishment::None}; }
constexpr Hiring kCouriers{Role::Courier, 0, 50'000, hiring(Reward::Courier), 8069, 8088, 8070, {}, 8025, 8024, 8085, 8023};
constexpr Hiring kThugs{Role::Thug, 4, 100'000, hiring(Reward::Thug), 8098, 8101, 8099, {8096, 8097, 8100}, 8020, 8018, 8084, 8016};
constexpr Hiring kGangsters{Role::Gangster, 5, 200'000, hiring(Reward::Gangster), 8092, 8095, 8093, {8090, 8091, 8094}, 8078, 8077, 8086, 8076};

int32_t price_of(const Hiring& h, Company& c, int32_t price) { return h.special.of((10 - talent_of(c, int32_t(Talent::Gangster))) * price / 100); }
void show_offer(gui::Window& w, const Hiring& h) {
    Company& own = *object_windows().hiring_company;
    show_money(w, h.text, price_of(h, own, h.price));
    const int32_t count = game().count_people_present(int32_t(h.role), true);
    const auto show_count = [&] {
        w.set_text_colour(h.count, kBlack);
        show_number(w, h.count, count);
    };
    if (h.role == Role::Courier) show_count();
    w.show(h.button, count > 0);
    if (h.role != Role::Courier) show_count();
}
void hire(gui::Window& w, const Hiring& h) {
    constexpr int32_t kNobody = 36, kEnough = 37;
    Game& g = game();
    Company& own = *object_windows().hiring_company;
    // A thug costs half of what the page says: a mistake of the original.
    const int32_t price = h.role == Role::Thug ? h.price / 2 : h.price;
    if (g.count_people_present(int32_t(h.role), true) < 1) warn(kNobody);
    else if (own.available(int32_t(h.role)) >= own.most_staff(h.role)) warn(kEnough);
    else if (pay_for_crime(own, price_of(h, own, price))) {
        if (Person* const p = find_person(g, h.role, true)) {
            own.hire(p->id(), h.role);
            h.special.use_up();
        }
    }
    show_hiring(w);
}
} // namespace
void show_hired_criminals(gui::Window& w) {
    Company& own = own_company();
    print(w, 8083, "%s %d", texts()[152], played_city().headquarters_level()[own.number()]);
    for (const Hiring* const h : {&kCouriers, &kThugs, &kGangsters}) {
        const int32_t at_home = own.headquarters()->count_visitors(h->role);
        show_number(w, h->at_home, at_home);
        const int32_t away = own.available_away(int32_t(h->role));
        show_number(w, h->away, away);
        const int32_t all = own.available(int32_t(h->role)), most = own.most_staff(h->role);
        w.set_text_colour(h->most, all < most ? kBlack : kRed);
        show_number(w, h->most, most);
        show_number(w, h->elsewhere, all - away - at_home);
    }
}
void show_hiring(gui::Window& w) {
    Ptr<Company>& own = object_windows().hiring_company;
    own = &own_company();
    const int32_t level = played_city().headquarters_level()[own->number()];
    show_offer(w, kCouriers);
    for (const Hiring* const h : {&kThugs, &kGangsters}) {
        if (level >= h->level) show_offer(w, *h);
        else show_visible(w, {h->others[0], h->button, h->others[1], h->text, h->count, h->others[2]}, false);
    }
    struct { Role role; int32_t ids[3]; } constexpr kTraits[] = {{Role::Thug, {8055, 8054, 8056}}, {Role::Gangster, {8061, 8060, 8062}}};
    for (const auto& t : kTraits) for (int32_t i = 0; i < 3; ++i) show_number(w, t.ids[i], own->trait(t.role, Trait(i)));
    show_hired_criminals(w);
}
void on_hiring_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    if (note == gui::Note::Answer) {
        if (id == kCriminalsHaveChanged || id == kJailHasChanged) show_hiring(w);
    } else if (note == gui::Note::Button) {
        if (id == kHelp) help("In_gef\xe4ngnis.txt", 414);
        else for (const Hiring* const h : {&kCouriers, &kThugs, &kGangsters}) if (id == h->button) return hire(w, *h);
    }
}

// ---- guards ----------------------------------------------------------------------------------------------------------------------------------
namespace { constexpr int32_t kGuardHealth = 8015; }
void show_rival_guard(gui::Window& w, bool speaks) {
    enum { kTask = 8018, kCompany = 8056, kLogo = 8067 };
    if (speaks) window_ports().sound().say(int32_t(Role::Guard), 0, true);
    Person& p = *game().shown_person();
    Company& c = *game().company_or_none(p.hired_by());
    w.set_value(kGuardHealth, p.health());
    Restaurant* const r = p.job() == Job::None ? nullptr : c.restaurants().at<Restaurant>(p.partner());
    if (r) print(w, kTask, texts()[79], r->name());
    else w.set_text(kTask, texts()[kNoJob]);
    w.set_text(kCompany, c.name());
    show_logo(w, kLogo, &c);
    show_strength(w, c, Role::Guard, {8062, 8040, 8039, 8020});
}
void on_rival_guard_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    if (note == gui::Note::Button && id == kHelp) help("In_fremde Wache.txt", 411);
    else if (note == gui::Note::Answer && id == kPeopleHaveMoved && game().shown_person()) show_rival_guard(w, false);
}
void show_own_guard(gui::Window& w) {
    enum { kPlace = 7000, kCosts, kPlaceEnd = 7012, kName = 7011, kWage = 7013, kOtherName = 8018 };
    Person& p = *game().shown_person();
    window_ports().sound().say(int32_t(Role::Guard), 0, true);
    w.set_value(kGuardHealth, p.health());
    const bool protects = p.job() == Job::Protect;
    Company& c = *game().company_or_none(p.hired_by());
    const int32_t wage = guard_wage(c);
    for (int32_t id = kPlace; id < kPlaceEnd; ++id) w.show(id, protects);
    w.show(8010, protects);
    w.show(kOtherName, protects);
    if (protects) {
        Restaurant& r = *c.restaurants().at<Restaurant>(p.partner());
        w.set_text(kOtherName, r.name());
        w.set_text(kName, r.name());
        show_number(w, 7005, r.visits_by_punks());
        show_number(w, 7006, r.visits_by_thugs());
        show_number(w, 7009, r.visits_by_couriers());
        show_number(w, 7010, r.visits_by_gangsters());
        show_money(w, kCosts, c.guards_of(&r, Role::Guard) * wage);
    }
    show_money(w, kWage, wage);
    show_strength(w, c, Role::Guard, {8054, 8040, 8039, 8020});
}
void on_own_guard_event(gui::Window&, int32_t id, gui::Note note, uint32_t) {
    enum { kSendHome = 8012, kDismiss, kHeadquarters = 8061 };
    if (note != gui::Note::Button) return;
    Game& g = game();
    const auto leave = [&] {
        g.shown_person() = nullptr;
        g.person_was_chosen() = 1;
        leave_page();
    };
    Person* const guard = g.shown_person().get();           // he may be dead, or was dismissed with the headquarters; the original crashes
    if (id != kHelp && (!guard || guard->is(State::Gone) || !own_company().henchman(guard))) return leave();
    switch (id) {
    case kHelp: help("In_Wache.txt", 411); break;
    case kSendHome:
        g.shown_person()->give_up_job();
        g.shown_person()->sent_away() = 1;
        leave();
        break;
    case kDismiss: {
        Person& p = *g.shown_person();
        g.company_or_none(p.hired_by())->dismiss_person(&p);
        leave();
        break;
    }
    case kHeadquarters:
        if (Building* const b = g.company_or_none(g.shown_person()->hired_by())->headquarters().get()) g.main_window()->notify(kVisitHeadquarters, gui::Note::Answer, address_of(b));
        break;
    default: break;
    }
}

static void show_unemployed_guard_now(gui::Window& w) {
    enum { kAtHome = 8025, kUnemployed = 8060, kEmployed = 8058, kCosts = 8056 };
    Company& own = own_company();
    const int32_t wage = guard_wage(own);
    Building* const home = own.headquarters().get();
    show_number(w, kAtHome, home ? home->count_visitors(Role::Guard) : 0);
    show_number(w, kUnemployed, count_unemployed(game(), Role::Guard));
    const int32_t count = own.available(int32_t(Role::Guard));
    show_number(w, kEmployed, count);
    show_money(w, kCosts, wage * count);
    w.set_value(kGuardHealth, object_windows().guard->health());
}
void show_unemployed_guard(gui::Window& w) {
    window_ports().sound().say(int32_t(Role::Guard), 0, true);
    object_windows().guard = game().shown_person();
    show_strength(w, own_company(), Role::Guard, {8054, 8040, 8039, 8020});
    show_money(w, 8052, guard_wage(own_company()));
    show_unemployed_guard_now(w);
}
void on_unemployed_guard_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    enum { kHire = 8013, kAfter = 8061, kBefore };
    Game& g = game();
    Ptr<Person>& guard = object_windows().guard;
    if (note == gui::Note::Answer && id == kGuardWasHired) return leave_page();
    if (note != gui::Note::Button) return;
    const auto choose = [&](Person* p) {
        if (!p) return;
        guard = p;
        g.shown_person() = p;
        g.person_was_chosen() = 1;
    };
    const auto say = [&](int32_t reply, const char* text) { show_message(g, reply, texts()[kGuardTitle], text, nullptr); };
    switch (id) {
    case kHelp: help("In_freie Wache.txt", 408); break;
    case kHire: {
        constexpr int32_t kNeededLevel = 2, kNeedsLevel = 81, kTooLate = 50, kWillBeFree = 351, kNoMoreGuards = 75;
        Company& own = own_company();
        if (own.level() < kNeededLevel) return say(kHelpWasRead, texts()[kNeedsLevel]);
        if (guard->inside()) {
            char text[0x100];
            std::snprintf(text, sizeof text, texts()[kWillBeFree], guard->name());
            return say(kHelpWasRead, text);
        }
        if (guard->hired_by() != -1) return say(kHelpWasRead, texts()[kTooLate]);
        const int32_t person = guard->id();
        if (count_unemployed(g, Role::Guard) < 2) {
            own.hire(person, Role::Guard);
            return say(kGuardWasHired, texts()[kNoMoreGuards]);
        }
        choose(applicant_after(g, *guard));
        own.hire(person, Role::Guard);
        show_unemployed_guard_now(w);
        break;
    }
    case kAfter:
    case kBefore:
        if (count_unemployed(g, Role::Guard) < 2) return;
        choose(id == kAfter ? applicant_after(g, *guard) : applicant_before(g, *guard));
        show_unemployed_guard_now(w);
        break;
    default: break;
    }
}

// ---- headquarters of a competitor ---------------------------------------------------------------------------------------------------------
void show_rival_headquarters(gui::Window& w) {
    enum { kName = 1301, kCompany = 1307, kIncome = 9082, kFace = 9094, kLogo = 9095 };
    constexpr int32_t kTalents[] = {9032, 9033, 9034, 9035, 9036, 9037}, kMedals[] = {9067, 9069, 9068}; // by Talent and MedalKind
    constexpr int32_t kLevelForAttack = 5, kLevelForBomb = 6;
    Game& g = game();
    Building& place = *g.shown_building();
    Company* const c = g.company_or_none(place.company());
    if (!c) return;
    w.set_text(kCompany, c->name());
    show_logo(w, kLogo, c);
    Player& leader = *c->leader();
    show_portrait(w, kFace, *leader.record());
    w.set_text(kName, leader.name());
    int32_t medals[3] = {};
    for (int32_t i = 0, n = leader.medals().count; i < n; ++i) if (const auto kind = uint32_t(leader.medals().at<Medal>(i)->kind); kind < 3) ++medals[kind];
    show_number(w, kMedals[int(MedalKind::Contest)], medals[int(MedalKind::Contest)]);
    show_number(w, kMedals[int(MedalKind::BestRoom)], medals[int(MedalKind::BestRoom)]);
    show_number(w, kMedals[int(MedalKind::BestRestaurant)], medals[int(MedalKind::BestRestaurant)]);
    for (int32_t t = 0; t < 6; ++t) show_talent(w, kTalents[t], leader.talent(Talent(t)));
    show_number(w, 9081, c->restaurants().count);
    show_number(w, 9097, c->warehouses().count);
    show_money(w, kIncome, truncate(c->income(kAll, kAll, kAll)));
    show_number(w, 9076, played_city().headquarters_level()[c->number()]);

    int32_t guards = 0, thugs = 0, gangsters = 0;
    for (int32_t i = 0, n = place.visitors().count; i < n; ++i) {
        Person& p = *place.visitor(i);
        if (p.hired_by() == g.own_player_company()) continue;
        guards += p.role() == Role::Guard;
        thugs += p.role() == Role::Thug;
        gangsters += p.role() == Role::Gangster;
    }
    show_number(w, 9088, guards);
    show_number(w, 9090, thugs);
    show_number(w, 9091, gangsters);

    Company& own = own_company();
    const int32_t level = played_city().headquarters_level()[own.number()];
    show_helpers(w, 9071, own, Role::Gangster);
    print(w, 9050, "%d$", kGangsterPrice.of(kAttack));
    show_number(w, 9052, count_on_the_way(g, Job::Fight, Role::Gangster, &place, g.own_player_company()));
    show_number(w, 9056, count_at_work(g, Job::Fight, Role::Gangster, &place, g.own_player_company()));
    show_helpers(w, 9074, own, Role::Courier);
    show_money(w, 9054, kBombPrice.of(kBomb));
    show_number(w, 9058, count_on_the_way(g, Job::BlowUpHeadquarters, Role::Courier, &place, g.own_player_company()));
    show_number(w, 9060, count_at_work(g, Job::BlowUpHeadquarters, Role::Courier, &place, g.own_player_company()));
    show_visible(w, {9047, 9071, 9050, 9052, 9056, 9070, 9049, 9051, 9055}, level >= kLevelForAttack);
    show_visible(w, {9048, 9074, 9054, 9058, 9060, 9073, 9053, 9057, 9059}, level >= kLevelForBomb);
}
void on_rival_headquarters_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    enum { kAttackThem = 9047, kBombThem };
    constexpr int32_t kNoCriminals = 38, kNoCouriers = 39;
    Game& g = game();
    if (note == gui::Note::Answer) {
        if (id == kPeopleHaveMoved && g.shown_building()) show_rival_headquarters(w);
        else if (id == kObjectIsGone && g.main_window()) leave_page();
        return;
    }
    if (note != gui::Note::Button) return;
    if (id == kHelp) return help("In_fremdes Hq.txt", 409);
    if (id != kAttackThem && id != kBombThem) return;
    Building& place = *g.shown_building();
    if (!is_attackable(&place)) return;
    const Role role = id == kAttackThem ? Role::Gangster : Role::Courier;
    const SpecialPrice& special = id == kAttackThem ? kGangsterPrice : kBombPrice;
    Building* const home = headquarters_of_user();
    if (!home) return;
    if (home->count_visitors(role) < 1) return warn(id == kAttackThem ? kNoCriminals : kNoCouriers);
    Company& own = own_company();
    if (!pay_for_crime(own, special.of(id == kAttackThem ? kAttack : kBomb))) return;
    special.use_up();
    Person& p = *g.person(own.find_idle(role)->person);
    if (id == kAttackThem) {
        p.set_job(Job::Fight);
        p.go_to(place, Errand::AttackHeadquarters);
        show_rival_headquarters(w);
        user_missions().note(Mission::AttackHeadquarters);
    } else {
        send_bomber(p, place, Job::BlowUpHeadquarters);
        show_rival_headquarters(w);
    }
}

// ---- police -----------------------------------------------------------------------------------------------------------------------------------
namespace { constexpr int32_t kDonation = 1000; }           // a step, which also keeps one station
static void show_police_state(gui::Window& w) {
    enum { kAttention = 8165, kShare = 8169, kDonated = 8173, kDonatedByAll = 8177, kLight = 8143, kHeavy, kMedium };
    constexpr int32_t kStations[] = {8137, 8109, 8128, 8131, 8134}; // red ones, which nobody pays; before each the other one
    constexpr int32_t kOfficers[] = {8139, 8147, 8149, 8151, 8153, 8155, 8157, 8159, 8161, 8163};
    City& city = *object_windows().police_city;
    const int32_t own = object_windows().police_company->number();
    w.set_value(kAttention, city.police_attention_now(own));
    show_percent(w, kShare, city.police_share(own));
    show_number(w, 8120, city.people_killed());
    show_number(w, 8121, city.gangsters_jailed());
    show_number(w, 8180, city.employees_killed());
    show_number(w, 8181, city.fire_bombs());
    int32_t donations = 0;
    for (int32_t i = 0; i < kCompanies; ++i) if (Company* const c = game().company_or_none(i)) donations += city.police_donations()[c->number()];
    show_money(w, kDonated, city.police_donations()[own]);
    show_money(w, kDonatedByAll, donations);
    int32_t station = 0;
    for (const int32_t id : kStations) {
        show_visible(w, {id, id - 1}, false);
        if (station++ >= city.police_stations()) continue;
        donations -= kDonation;
        w.show(donations < 0 ? id : id - 1, true);
    }
    int32_t light = 0, medium = 0, heavy = 0;
    const int32_t officers = city.police_strength(light, medium, heavy);
    int32_t officer = 0;
    for (const int32_t id : kOfficers) show_visible(w, {id}, officer++ < officers);
    const auto percent = [&](int32_t n) { return truncate(n * 100.0 / float(officers)); };
    show_percent(w, kLight, percent(light));
    show_percent(w, kMedium, percent(medium));
    show_percent(w, kHeavy, percent(heavy));
}
void show_police_station(gui::Window& w) {
    object_windows().police_company = &own_company();
    object_windows().police_city = &played_city();
    print(w, 8174, "-%d $", kDonation);
    print(w, 8175, "+%d $", kDonation);
    window_ports().sound().say(int32_t(Role::Policeman), 0, true);
    show_police_state(w);
}
void on_police_station_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    enum { kLess = 8174, kMore };
    if (note == gui::Note::Answer) {
        if (id == kHourHasPassed) show_police_state(w);
        return;
    }
    if (note != gui::Note::Button) return;
    if (id == kHelp) return help("In_Polizei.txt", 425);
    if (id != kLess && id != kMore) return;
    City& city = *object_windows().police_city;
    Company& own = *object_windows().police_company;
    const int32_t donated = city.police_donations()[own.number()];
    if (id == kLess && donated < kDonation) return;
    if (id == kMore) own.pay(Expense::PoliceDonation, float(kDonation), false, -1); // the first day at once
    city.set_police_donation(own.number(), id == kLess ? donated - kDonation : donated + kDonation);
    show_police_state(w);
}
} // namespace pc2::sim
