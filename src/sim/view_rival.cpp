// The screen with the restaurants of competitors, and its pages.
#include <cstdio>
#include <iterator>
#include "sim/ad_campaign.h"
#include "sim/annoyance_prices.h"
#include "sim/branch_views.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/fights.h"
#include "sim/game.h"
#include "sim/game_queries.h"
#include "sim/gui_menu.h"
#include "sim/list.h"
#include "sim/map_picture.h"
#include "sim/map_view.h"
#include "sim/menu_windows.h"
#include "sim/messages.h"
#include "sim/new_list.h"
#include "sim/number_display.h"
#include "sim/object_windows.h"
#include "sim/page_subjects.h"
#include "sim/player.h"
#include "sim/recipe.h"
#include "sim/restaurant.h"
#include "sim/sound.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/visits.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
constexpr int32_t kHelp = 8000;
constexpr int32_t kAnnoyances = 337, kAttacks = 338;        // phrases
}

// ---- annoyances --------------------------------------------------------------------------------------------------------------
namespace {
void send_official_to(Restaurant& r, Office office) {
    Company& own = own_company();
    const int32_t number = int32_t(office), price = official_price(talent_of(own, int32_t(Talent::Politician)));
    if (r.official_expected()[number]) return show_message(game(), kHelpWasRead, texts()[kAnnoyances], texts()[text_id::kOfficialsAreOnTheirWay], nullptr);
    Person* const official = find_official(game(), number);
    if (!official) return warn(text_id::kNoOfficialIsFree);
    if (!pay_for_crime(own, kOfficialPrice.of(price))) return;
    if (int32_t(random().in_range(0, 99)) > game().city(r.city())->official_consent()[own.number()][number])
        return show_message(game(), kHelpWasRead, texts()[kAnnoyances], texts()[text_id::kThanksForTheMoney], nullptr);
    send_official(*official, r, number, own.number(), true);
    ++own.annoyances();
    warn(text_id::kOfficialsThankForTip);
}
void send_punk(Restaurant& r, Job job, int32_t price) {
    if (!is_attackable(r.building().get())) return;
    Company& own = own_company();
    const int32_t percent = kPunkPercent - talent_of(own, int32_t(Talent::Gangster));
    Person* const punk = find_unemployed(game(), Role::Punk);
    if (!punk) return show_message(game(), kHelpWasRead, texts()[kAnnoyances], texts()[text_id::kAllPunksAreBusy], nullptr);
    if (!pay_for_crime(own, kPunkPrice.of(percent * price / 100))) return;
    user_missions().note(Mission::SendPunk, punk->id());
    kPunkPrice.use_up();
    punk->go_to(*r.building(), Errand::Visit);
    punk->set_job(job);
    punk->hired_by() = own.number();
    ++own.annoyances();
}
// Of couriers there may be some, but none who has time.
Person* free_courier(Company& own) {
    constexpr int32_t kNoneIsFree = 39, kNone = 40;
    if (!own.available(int32_t(Role::Courier))) return warn(kNone), nullptr;
    Henchman* const courier = own.find_idle(Role::Courier);
    if (!courier) return warn(kNoneIsFree), nullptr;
    return game().person(courier->person);
}
// The talent of the victim makes it more expensive.
void send_courier_with(Restaurant& r, Job load, const SpecialPrice& special, int32_t price, Mission mission) {
    if (!is_attackable(r.building().get())) return;
    Company& own = own_company();
    Person* const courier = free_courier(own);
    if (!courier) return;
    price += price * kVerminPercentForTalent / 100 * talent_of(*game().company_or_none(r.company()), int32_t(Talent::Guard));
    if (!pay_for_crime(own, special.of(price))) return;
    special.use_up();
    if (mission != Mission::None) user_missions().note(mission, courier->id());
    send_courier(*courier, r, load);
    ++own.annoyances();
}
} // namespace
void on_rival_annoyances_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    enum { kLabourOfficial = 8001, kHygieneOfficial, kTradeOfficial = 8024, kPolice, kPunk = 8038, kPaintingPunk, kStinkBomb = 8060, kRats, kWoodworms = 8090,
        kCockroaches };
    if (note == gui::Note::Answer) {
        if ((id == kOtherRival || id == kHourHasPassed || id == kPeopleHaveMoved) && shown_rival()) fill_rival_annoyances(w);
        return;
    }
    if (note != gui::Note::Button) return;
    Restaurant& r = *shown_rival();
    switch (id) {
    case kHelp: help("ff_aergereien.txt", kAnnoyances); break;
    case kLabourOfficial: send_official_to(r, Office::Labour); break;
    case kHygieneOfficial: send_official_to(r, Office::Hygiene); break;
    case kTradeOfficial: send_official_to(r, Office::Trade); break;
    case kPolice:
        if (call_police(kOfficialPrice.of(official_price(talent_of(own_company(), int32_t(Talent::Politician)))))) ++own_company().annoyances();
        break;
    case kPunk: send_punk(r, Job::Harass, kHarassing); break;
    case kPaintingPunk: send_punk(r, Job::PlantBomb, kPainting); break;
    case kStinkBomb: send_courier_with(r, Job::PlantStinkBomb, kStinkBombPrice, kSmallVermin, Mission::None); break;
    case kRats: send_courier_with(r, Job::ReleaseRats, kRatPrice, kSmallVermin, Mission::None); break;
    case kWoodworms: send_courier_with(r, Job::ReleaseWoodworms, kWoodwormPrice, kLargeVermin, Mission::SendWoodworm); break;
    case kCockroaches: send_courier_with(r, Job::ReleaseCockroaches, kCockroachPrice, kLargeVermin, Mission::SendCockroach); break;
    default: break;
    }
}

// ---- attacks -------------------------------------------------------------------------------------------------------------------
namespace {
constexpr int32_t kLeastDemand = 1000, kMostDemand = 5000;
enum { kDemandSlider = 8110, kDemandText = 8108 };
// How many are there, or on their way.
void show_attackers(gui::Window& w, Restaurant& r, Role role, Job job, int32_t id_there, Job job_there, int32_t id_coming) {
    show_number(w, id_there, own_company().staff_inside(&r, role, job_there));
    show_number(w, id_coming, count_on_the_way(game(), job, role, r.building().get(), game().own_player_company()));
}
void show_attack_state(gui::Window& w) {
    enum { kBombPriceText = 8116, kCouriers = 8150, kCollectors = 8113, kGangsterPriceText = 8124, kGangsters = 8132, kThugPriceText = 8046, kThugs = 8134 };
    enum { kDemandButton = 8139, kSince, kHours, kPaidText = 8147, kPaid };
    enum { kBombersComing = 8118, kBombersInside = 8120, kCollectorsComing = 8143, kCollectorsInside = 8145, kGangstersComing = 8126, kGangstersInside = 8128,
           kThugsComing = 8054, kThugsInside = 8056 };
    Restaurant& r = *shown_rival();
    Company& own = own_company();
    const int32_t rival = game().company_or_none(r.company())->number();
    show_money(w, kBombPriceText, kBombPrice.of(kBomb));
    show_helpers(w, kCouriers, own, Role::Courier);
    show_attackers(w, r, Role::Courier, Job::PlantFireBomb, kBombersInside, Job::PlantFireBomb, kBombersComing);
    show_attackers(w, r, Role::Gangster, Job::CollectProtectionMoney, kCollectorsInside, Job::CollectProtectionMoney, kCollectorsComing);
    show_helpers(w, kCollectors, own, Role::Gangster);
    print(w, kGangsterPriceText, "%d$", kGangsterPrice.of(kAttack));
    show_helpers(w, kGangsters, own, Role::Gangster);
    show_attackers(w, r, Role::Gangster, Job::FrightenGuests, kGangstersInside, Job::None, kGangstersComing);
    print(w, kThugPriceText, "%d$", kThugPrice.of(kAttack));
    show_helpers(w, kThugs, own, Role::Thug);
    show_attackers(w, r, Role::Thug, Job::SmashFurniture, kThugsInside, Job::None, kThugsComing);
    if (const int32_t demanded = own.protection_price()[rival]; demanded < 1) {
        set_text_of_button(w, kDemandButton, text_id::kDemand);
        show_visible(w, {kPaidText, kPaid}, false);
    } else {
        show_money(w, kDemandText, demanded);
        set_text_of_button(w, kDemandButton, text_id::kStopDemanding);
        show_visible(w, {kPaidText, kPaid}, true);
    }
    if (!own.protects()[rival]) {
        w.set_text(kPaidText, texts()[text_id::kNothingPaidYet]);
        show_visible(w, {kPaid, kSince, kHours}, false);
        return;
    }
    show_visible(w, {kSince, kHours}, true);
    w.set_text(kPaidText, texts()[text_id::kPaidSoFar]);
    show_money(w, kPaid, own.protection_income()[rival]);
    print(w, kHours, "%d h", own.protection_hours()[rival]);
    w.set_text(kSince, texts()[text_id::kSince]);
}
// Somebody of the user's who has time, or a message.
Person* free_criminal(Role role, int32_t none_is_free, Henchman** found = nullptr) {
    Henchman* const h = own_company().find_idle(role);
    if (!h) return warn(none_is_free), nullptr;
    if (found) *found = h;
    return game().person(h->person);
}
constexpr int32_t kNoFreeCourier = 39, kNoFreeGangster = 41, kNoFreeThug = 42;
} // namespace
void show_rival_attacks(gui::Window& w) {
    enum { kLeastText = 8109, kMostText = 8111 };
    ObjectWindows& state = object_windows();
    const int32_t rival = game().company_or_none(shown_rival()->company())->number();
    w.set_range(kDemandSlider, kLeastDemand, kMostDemand, false);
    state.demanded = own_company().protection_price()[rival];
    state.can_demand = state.demanded < 1;
    if (state.can_demand) state.demanded = kLeastDemand;
    w.set_value(kDemandSlider, state.demanded);
    w.set_feels_mouse(kDemandSlider, state.can_demand);
    show_money(w, kMostText, kMostDemand);
    show_money(w, kLeastText, kLeastDemand);
    attach_text(w, kDemandSlider, kDemandText, "%d $");
    w.follow_slider(kDemandSlider, true);
    show_attack_state(w);
}
void on_rival_attacks_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    enum { kPlantBomb = 8025, kSendThug = 8039, kSendGangster = 8122, kDemandButton = 8139 };
    ObjectWindows& state = object_windows();
    if (note == gui::Note::Slider) {
        if (id == kDemandSlider) state.demanded = int32_t(value);
        return;
    }
    if (note == gui::Note::Answer) {
        if (id == kOtherRival) show_rival_attacks(w);
        else if (id == kPeopleHaveMoved && shown_rival()) show_attack_state(w);
        return;
    }
    if (note != gui::Note::Button) return;
    Restaurant& restaurant = *shown_rival();
    Company& own = own_company();
    switch (id) {
    case kHelp: help("ff_attacken.txt", kAttacks); break;
    case kPlantBomb: {
        constexpr int32_t kLevel = 6, kNeedsLevel = 48;
        if (!is_attackable(restaurant.building().get())) return;
        if (own.level() < kLevel) return warn(kNeedsLevel);
        Person* const courier = free_criminal(Role::Courier, kNoFreeCourier);
        if (!courier || !pay_for_crime(own, kBombPrice.of(kBomb))) return;
        kBombPrice.use_up();
        send_courier(*courier, restaurant, Job::PlantFireBomb);
        user_missions().note(Mission::BombRestaurant, courier->id());
        break;
    }
    case kSendThug: {
        if (!is_attackable(restaurant.building().get())) return;
        Person* const thug = free_criminal(Role::Thug, kNoFreeThug);
        if (!thug || !pay_for_crime(own, kThugPrice.of(kAttack))) return;
        kThugPrice.use_up();
        send_to_restaurant(*thug, restaurant, Job::SmashFurniture);
        ++own.attacks();
        break;
    }
    case kSendGangster: {
        if (!is_attackable(restaurant.building().get())) return;
        Person* const gangster = free_criminal(Role::Gangster, kNoFreeGangster);
        if (!gangster || !pay_for_crime(own, kGangsterPrice.of(kAttack))) return;
        kGangsterPrice.use_up();
        send_armed(*gangster, restaurant, Job::FrightenGuests);
        ++own.attacks();
        user_missions().note(Mission::WinShooting, gangster->id());
        break;
    }
    case kDemandButton:
        if (!state.can_demand) {
            state.can_demand = 1;
            w.set_feels_mouse(kDemandSlider, 1);
            w.set_value(kDemandSlider, kLeastDemand);
            state.demanded = kLeastDemand;
            own.end_protection(restaurant.company(), game().own_player_company(), true);
        } else {
            Henchman* const gangster = own.find_idle(Role::Gangster);
            if (!gangster) return warn(kNoFreeGangster);
            state.can_demand = 0;
            w.set_feels_mouse(kDemandSlider, 0);
            own.demand_protection(&restaurant, state.demanded, gangster);
        }
        break;
    default: break;
    }
}

// ---- furnishing, information, manager -----------------------------------------------------------------------------------------------
void show_rival_furnishing(gui::Window& w) {
    enum { kName = 1307, kRats = 1316, kCockroaches, kWoodworms, kMusic = 1320, kCold, kWarm, kCleanliness, kCondition, kFaces = 1470, kLogo = 8002 };
    constexpr int32_t kFreezing = 10, kComfortable = 20, kPercentPerDegree = 10, kFirstMusic = 466, kNoMusic = 314;
    Restaurant& r = *shown_rival();
    Company* const c = game().company_or_none(r.company());
    w.set_text(kName, c->name());
    w.set_range(kCold, 0, 100, true);
    show_logo(w, kLogo, c);
    show_number(w, kRats, r.building()->count_visitors(Role::Rat));
    show_number(w, kCockroaches, r.building()->count_visitors(Role::Cockroach));
    show_number(w, kWoodworms, r.building()->count_visitors(Role::Woodworm));
    w.set_text(kMusic, texts()[r.music() < 0 ? kNoMusic : kFirstMusic + r.music()]);
    const int32_t degrees = r.temperature();
    w.set_value(kCold, degrees < kComfortable ? (degrees - kFreezing) * kPercentPerDegree : 0);
    w.set_value(kWarm, degrees < kComfortable ? 0 : (degrees - kComfortable) * kPercentPerDegree);
    w.set_value(kCleanliness, r.cleanliness());
    w.set_value(kCondition, r.condition());
    show_ratings(w, kFaces, texts()[text_id::kFurnitureRating], [&](int32_t group) { return r.room_rating(group); });
}
void on_rival_furnishing_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    if (note == gui::Note::Button && id == kHelp) help("ff_einrichtung.txt", text_id::kRivalFurnishings);
    else if (note == gui::Note::Answer && id == kOtherRival) show_rival_furnishing(w);
}
void show_rival_information(gui::Window& w, bool of_building) {
    enum { kFaces = 1135, kRestaurant = 1155, kName = 1160, kSlogan = 1173, kPraises, kLostGuests = 1184, kMorePraises = 1194, kLogo = 8017,
        kLogoOfBuilding = 8019 };
    constexpr int32_t kFirstSlogan = 179, kNoAdvertising = 336, kNoStrengths = 194;
    Game& g = game();
    ObjectWindows& state = object_windows();
    const char* const nothing = texts()[text_id::kSpace];
    Restaurant* restaurant;
    if (of_building) {
        Building& b = *g.shown_building();
        state.rival = g.company_or_none(b.company());
        restaurant = state.rival->restaurants().at<Restaurant>(b.premises());
        w.set_text(kRestaurant, restaurant->name());
    } else {
        restaurant = shown_rival();
        state.rival = g.company_or_none(restaurant->company());
    }
    AdCampaign* const campaign = state.rival->advertising_of(restaurant->number());
    if (!campaign || campaign->daily_cost() < 1) {
        w.set_text(kSlogan, texts()[kNoAdvertising]);
        w.set_text(kPraises, texts()[kNoAdvertising]);
        w.set_text(kMorePraises, nothing);
    } else {
        print(w, kSlogan, "%s", texts()[kFirstSlogan + campaign->slogan()]);
        struct { int32_t bit, phrase; } constexpr kMeans[] = {{8, 201}, {4, 202}, {2, 203}, {1, 204}};
        const char* used[std::size(kMeans)] = {nothing, nothing, nothing, nothing};
        int count = 0;
        for (const auto& m : kMeans) if (campaign->praises() & m.bit) used[count++] = texts()[m.phrase];
        char lines[2][0x100];                               // two in each
        for (int i = 0; i < 2; ++i) {
            const char* const first = used[2 * i];
            if (count >= 2 * i + 2) std::snprintf(lines[i], sizeof lines[i], "%s,%s", first, used[2 * i + 1]);
            else std::snprintf(lines[i], sizeof lines[i], "%s", first);
        }
        w.set_text(kPraises, campaign->praises() ? lines[0] : texts()[kNoStrengths]);
        w.set_text(kMorePraises, lines[1]);
    }
    w.set_text(kName, state.rival->name());
    show_logo(w, of_building ? kLogoOfBuilding : kLogo, state.rival.get());
    show_guests(w, kLostGuests, state.rival->number(), restaurant);
    show_ratings(w, kFaces, texts()[text_id::kRestaurantRating], [&](int32_t group) { return restaurant->rating(group, true); });
}
void on_rival_information_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    constexpr int32_t kLostGuests = 1184;
    if (note == gui::Note::Button) {
        if (id == kHelp) help("ff_info.txt", text_id::kRivalRestaurant);
    } else if (note == gui::Note::Answer) {
        if (id == kOtherRival) show_rival_information(w, false);
        else if (id == kPeopleHaveMoved && shown_rival()) show_guests(w, kLostGuests, object_windows().rival->number(), shown_rival());
    }
}
void show_rival_manager(gui::Window& w) {
    enum { kLeastCondition = 1089, kLeastFreshness, kCourtesy, kPressure, kName = 1281, kFaces = 1422, kHaggling = 3000, kLogo = 8001 };
    constexpr int32_t kMostEffort = 50;                     // of the manager, in both directions
    Restaurant& r = *shown_rival();
    Company* const c = game().company_or_none(r.company());
    const bool has_manager = bool(r.manager());
    w.set_range(kLeastCondition, 0, 100, false);
    w.set_value(kLeastCondition, has_manager ? r.least_condition() : -1);
    w.set_range(kLeastFreshness, 0, 100, false);
    w.set_value(kLeastFreshness, has_manager ? r.least_freshness() : -1);
    w.set_range(kCourtesy, -kMostEffort, kMostEffort, false);
    w.set_value(kCourtesy, has_manager ? r.courtesy() : 0);
    w.set_range(kPressure, 0, kMostEffort, false);
    w.set_value(kPressure, r.staff_pressure());
    w.set_range(kHaggling, -kMostEffort, kMostEffort, false);
    w.set_value(kHaggling, has_manager ? r.haggling() : 0);
    w.set_text(kName, c->name());
    show_logo(w, kLogo, c);
    show_ratings(w, kFaces, texts()[text_id::kStaffRating], [&](int32_t group) { return r.staff_rating(group); });
}
void on_rival_manager_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    if (note == gui::Note::Button && id == kHelp) help("ff_manager.txt", text_id::kRivalManager);
    else if (note == gui::Note::Answer && (id == kOtherRival || id == kDayHasPassed || id == kHourHasPassed)) show_rival_manager(w);
}

// ---- staff ---------------------------------------------------------------------------------------------------------------------------
namespace {
constexpr int32_t kNobodyWorks = -1;
Shift* shown_shift() { return object_windows().staff_restaurant->staff().at<Shift>(object_windows().staff_position); }
void show_shown_employee(gui::Window& w) {
    enum { kFace = 9010, kPrice = 9013, kThugsComing = 9015, kThugsInside = 9017, kThugs = 9019 };
    Restaurant& r = *object_windows().staff_restaurant;
    Employee& e = *shown_shift()->employee;
    show_employee(w, e);
    show_portrait(w, kFace, e);
    show_bribes(w, e, false);
    Company& own = own_company();
    show_money(w, kPrice, kBeating);
    show_helpers(w, kThugs, own, Role::Thug);
    show_number(w, kThugsComing, count_on_the_way(game(), Job::BeatUp, Role::Thug, r.building().get(), game().own_player_company()));
    show_number(w, kThugsInside, own.staff_inside(&r, Role::Thug, Job::None));
}
void step_through_staff(gui::Window& w, int32_t step) {
    ObjectWindows& state = object_windows();
    const int32_t count = state.staff_restaurant->count_staff(kAll);
    state.staff_position += step;
    if (state.staff_position == -1) state.staff_position = count - 1;
    else if (state.staff_position == count) state.staff_position = 0;
    question_follows_user();
    show_shown_employee(w);
}
} // namespace
void show_rival_staff(gui::Window& w) {
    enum { kName = 1307, kNameOfEmployee = 1301, kAbilities = 1282, kFaces = 1447, kSkill = 9001, kSpeed = 9003, kMotivation = 9005, kHealth = 9007,
        kLogo = 9011 };
    enum { kBefore = 1290, kAfter, kEntice, kPerformanceLabel = 1297, kSalaryLabel, kSalary, kPerformance, kAgeLabel = 1302, kProfession, kAge, kFace = 9010 };
    Game& g = game();
    ObjectWindows& state = object_windows();
    state.staff_restaurant = shown_rival();
    Restaurant& r = *state.staff_restaurant;
    state.staff_company = g.company_or_none(r.company());
    const int32_t count = r.count_staff(kAll);
    w.set_text(kName, state.staff_company->name());
    show_logo(w, kLogo, state.staff_company.get());
    for (const int32_t id : {kBefore, kAfter, kAgeLabel, kAge, kProfession, kPerformanceLabel, kPerformance, kSalaryLabel, kSalary, kEntice, kFace})
        w.show(id, count != 0);
    if (!count) {
        w.set_text(kNameOfEmployee, texts()[text_id::kNoStaff]);
        w.set_text(kAbilities, texts()[text_id::kQualifications]);
        state.staff_position = kNobodyWorks;
        for (const int32_t id : {kSkill, kSpeed, kMotivation, kHealth}) w.set_range(id, 0, 100, false);
        for (const int32_t id : {kSkill, kSpeed, kMotivation, kHealth}) w.set_value(id, 0);
        show_ratings(w, kFaces, nullptr, [](int32_t) { return 0; });
        return;
    }
    if (state.staff_position == kNobodyWorks || !shown_shift()) state.staff_position = 0;
    show_shown_employee(w);
    show_ratings(w, kFaces, texts()[text_id::kStaffRating], [&](int32_t group) { return r.staff_rating(group); });
}
void on_rival_staff_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    enum { kBefore = 1290, kAfter, kRecruit, kSpoilSkill, kSpoilSpeed, kSpoilMotivation, kBeat, kLogo = 9011 };
    Game& g = game();
    const ObjectWindows& state = object_windows();
    if (note == gui::Note::Static) {
        if (id != kLogo) return;
        if (Shift* const s = shown_shift()) show_person(g, *s->employee->person());
    } else if (note == gui::Note::Answer) {
        switch (id) {
        case kStaffHasChanged: if (shown_rival()) show_rival_staff(w); break;
        case kOtherRival: show_rival_staff(w); break;
        case kEntice: {
            Employee& e = *shown_shift()->employee;
            const int32_t price = e.price_to_entice();
            Person& p = *e.person();
            own_company().pay(Expense::Crime, float(price), false, -1);
            e.leave_restaurant();
            tell_about(p, text_id::kPersonWillBeAvailable);
            break;
        }
        case kBribeSkill:
        case kBribeSpeed:
        case kBribeMotivation: {
            Employee& e = *shown_shift()->employee;
            if (!bribe(e, id)) return;
            e.person()->set_bubble(Bubble::Bribed);
            show_shown_employee(w);
            break;
        }
        case kBeatUp: {
            Company& own = own_company();
            Person* const thug = g.person(own.find_idle(Role::Thug)->person);
            if (!thug || !pay_for_crime(own, kBeating)) return;
            Shift* const s = shown_shift();
            if (!s) return;
            send_to_beat_up(*thug, *shown_rival(), *s->employee->person());
            show_shown_employee(w);
            break;
        }
        case kHourHasPassed:
        case kPeopleHaveMoved: if (state.staff_position != kNobodyWorks) show_shown_employee(w); break;
        default: break;
        }
    } else if (note == gui::Note::Button && state.staff_position != kNobodyWorks) {
        const auto is_possible = [&] { return is_attackable(state.staff_restaurant->building().get()); };
        switch (id) {
        case kHelp: help("ff_personal.txt", text_id::kEmployee); break;
        case kBefore: step_through_staff(w, -1); break;
        case kAfter: step_through_staff(w, 1); break;
        case kRecruit:
            if (!is_possible()) return;
            if (Employee* const e = shown_shift()->employee.get(); e && !ask_to_entice(*e)) tell_about(*e->person(), text_id::kPersonHasNoContract);
            break;
        case kSpoilSkill: if (is_possible()) ask_to_bribe(*shown_shift()->employee, kBribeSkill); break;
        case kSpoilSpeed: if (is_possible()) ask_to_bribe(*shown_shift()->employee, kBribeSpeed); break;
        case kSpoilMotivation: if (is_possible()) ask_to_bribe(*shown_shift()->employee, kBribeMotivation); break;
        case kBeat: if (is_possible()) ask_to_beat_up(); break;
        default: break;
        }
    }
}

// ---- menu --------------------------------------------------------------------------------------------------------------------------------
namespace {
constexpr int32_t kMenuRows = 9, kPixels = 100;             // the scroll bar counts in hundredths of a line
enum { kRecipeButtons = 1286, kMenuScrollBar = 1295, kRecipeNames = 1297, kRecipePrices = 1306 };
// The pizza that only this restaurant has stands above the menu of the company.
Recipe* recipe_in_line(int32_t line) {
    return line == 0 ? shown_rival() ? shown_rival()->own_pizza().get() : nullptr : object_windows().menu_company->recipe_on_menu(line - 1);
}
void show_menu_from(gui::Window& w, int32_t first) {
    if (!shown_rival()) return;                             // closed, and the message is on its way; the original crashes, also when its own pizza is clicked
    int32_t row = 0;
    for (int32_t i = 0, n = object_windows().menu_company->recipes_on_menu() + 1; i < n && row < kMenuRows; ++i) {
        Recipe* const recipe = recipe_in_line(first + i);
        if (!recipe) continue;
        show_visible(w, {kRecipeNames + row, kRecipePrices + row, kRecipeButtons + row}, true);
        w.set_text(kRecipeNames + row, recipe->name());
        constexpr int32_t kUsualMargin = -999;
        print(w, kRecipePrices + row, "%0.2f", recipe->menu_price(*shown_rival(), kUsualMargin));
        ++row;
    }
    for (; row < kMenuRows; ++row) show_visible(w, {kRecipeNames + row, kRecipePrices + row, kRecipeButtons + row}, false);
}
} // namespace
void show_rival_menu(gui::Window& w) {
    enum { kName = 1282, kFaces = 1452, kLogo = 8001 };
    Restaurant& r = *shown_rival();
    ObjectWindows& state = object_windows();
    state.menu_company = game().company_or_none(r.company());
    state.first_recipe = 0;
    w.set_text(kName, state.menu_company->name());
    show_logo(w, kLogo, state.menu_company.get());
    const int32_t count = state.menu_company->recipes_on_menu() + (r.own_pizza() ? 1 : 0);
    if (count <= kMenuRows) w.hide_now(kMenuScrollBar);
    else {
        w.set_range(kMenuScrollBar, 0, (count - kMenuRows) * kPixels, false);
        w.set_value(kMenuScrollBar, state.first_recipe * kPixels);
        w.follow_slider(kMenuScrollBar, true);
    }
    show_menu_from(w, state.first_recipe);
    show_ratings(w, kFaces, texts()[text_id::kMenuRating], [&](int32_t group) { return r.menu_rating(group); });
}
void on_rival_menu_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    int32_t& first = object_windows().first_recipe;
    switch (note) {
    case gui::Note::Button:
        if (id >= kRecipeButtons && id < kRecipeButtons + kMenuRows) {
            Recipe* const clicked = recipe_in_line(first + id - kRecipeButtons);
            if (clicked || shown_rival()) game().main_window()->notify(kShowRivalRecipe, gui::Note::Answer, address_of(clicked));
        }
        else if (id == kHelp) help("ff_speisekarte.txt", text_id::kRivalMenu);
        break;
    case gui::Note::Slider: if (id == kMenuScrollBar) first = int32_t(value) / kPixels; break;
    case gui::Note::SliderChanged: if (id == kMenuScrollBar) show_menu_from(w, int32_t(value) / kPixels); break;
    case gui::Note::Answer: if (id == kOtherRival) show_rival_menu(w); break;
    default: break;
    }
}

// ---- baking contest -------------------------------------------------------------------------------------------------------------------
namespace {
constexpr int32_t kContestPrice = 2000;
enum { kContestButtons = 1005, kContestLogos = 1011, kStart = 1017 };
}
void show_rival_contest(gui::Window& w) {
    constexpr int32_t kNames[kCompanies] = {1018, 1026, 1029, 1032, 1035, 1038};
    constexpr int32_t kFirstWins = 1025;                    // every third one; the text before it says what it is
    Game& g = game();
    int32_t* const takes_part = object_windows().in_contest;
    const int32_t rival = g.company_or_none(shown_rival()->company())->number();
    for (int32_t i = 0; i < kCompanies; ++i) {
        const int32_t wins = kFirstWins + 3 * i;
        Company* const c = g.company_or_none(i);
        if (!c || i == g.own_player_company()) {
            takes_part[i] = 0;
            for (const int32_t id : {kNames[i], wins, wins - 1}) w.set_text(id, texts()[text_id::kSpace]);
            show_visible(w, {kContestButtons + i, kContestLogos + i}, false);
            continue;
        }
        takes_part[i] = i == rival;
        w.set_text(kNames[i], c->name());
        w.set_text_colour(kNames[i], c->colour());
        print(w, wins, "%dx", c->contests_won());
        w.set_text_colour(wins, c->colour());
        w.set_text_colour(wins - 1, c->colour());
        show_visible(w, {kContestButtons + i, kContestLogos + i}, true);
        char file[0x20];
        std::snprintf(file, sizeof file, "LOGOS__0%d.spr", c->logo() + 1);
        w.set_picture(kContestLogos + i, file);
        w.press(kContestButtons + i, takes_part[i] == 1);
    }
    takes_part[g.own_player_company()] = 1;
    show_visible(w, {kStart}, !has_rival_in_contest(game()));
}
void on_rival_contest_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    constexpr int32_t kAnyBodyElse = 1678, kQuestion = 1682;
    Game& g = game();
    int32_t* const takes_part = object_windows().in_contest;
    if (note == gui::Note::Button) {
        if (id == kStart) {
            int32_t count = 0;
            for (int32_t i = 0; i < kCompanies; ++i) count += takes_part[i] == 1;
            if (count < 2) return warn(kAnyBodyElse);
            char question[0x100];
            std::snprintf(question, sizeof question, texts()[kQuestion], kContestPrice);
            ask(g, kStartContest, texts()[text_id::kAttention], question, kNoAnswer, nullptr, -1, false);
        } else if (id >= kContestButtons && id < kContestButtons + kCompanies) takes_part[id - kContestButtons] = int32_t(value);
        else if (id == kHelp) help("ff_wettbewerb.txt", text_id::kContest);
    } else if (note == gui::Note::Answer && id == kStartContest) {
        for (int32_t i = 0; i < kCompanies; ++i) if (takes_part[i] == 1) {
            Company& c = *g.company_or_none(i);
            c.contest_entry() = 0;
            ++c.contests_started();
            c.prepare_contest_recipe();
        }
        w.hide_now(kStart);
        own_company().contest_entry() = 0;
        constexpr Expense kContest{24};
        own_company().pay(kContest, float(kContestPrice), false, -1);
        played_city().start_contest();
        g.main_window()->notify(kContestBegins, gui::Note::Answer);
    }
}

// ---- the screen ------------------------------------------------------------------------------------------------------------------------
namespace {
constexpr int32_t kFirstPage = 1, kManagerPage = 8;

void end_displays() {
    window_ports().sound().leave_restaurant();
    ObjectWindows& state = object_windows();
    if (state.rival_room) {
        window_ports().remove(state.rival_room.get());
        state.rival_room = nullptr;
    }
    game().money_display()->close();
}
// Goes on with the next company behind the last restaurant of one, or before the first one.
void step_through_rivals(int32_t step) {
    Game& g = game();
    Ptr<Restaurant>& shown = object_windows().rival_restaurant;
    int32_t number = shown->company();
    const List& list = g.company_or_none(number)->restaurants();
    // The original goes on through the list of the first company. If that is the only one, a step back from its first restaurant
    // finds the last one again and leads to the one before it.
    for (int32_t i = 0, n = list.count; i < n; ++i) {
        if (list.at<Restaurant>(i) != shown.get()) continue;
        if (Restaurant* const next = list.at<Restaurant>(i + step)) {
            shown = next;
            return;
        }
        for (int32_t tries = 0; tries < kCompanies + 1; ++tries) {
            number = (number + step + kCompanies) % kCompanies;
            Company* const c = g.company_or_none(number);
            if (!c || c->number() == g.own_player_company() || c->restaurants().count <= 0) continue;
            shown = c->restaurants().at<Restaurant>(step > 0 ? 0 : c->restaurants().count - 1);
            break;
        }
    }
}
void go_to_first_page(Game& g) {
    g.last_page_number(Game::RestaurantView) = g.page_number(Game::RestaurantView);
    g.page_number(Game::RestaurantView) = kFirstPage;
}
void forget_subject(Game& g) {
    g.shown_furniture() = nullptr;
    g.shown_person() = nullptr;
    g.person_was_chosen() = 1;
}
void show_shown_rival(gui::Window& w) {
    constexpr int32_t kName = 1039;
    Game& g = game();
    Restaurant& r = *object_windows().rival_restaurant;
    Sound& sound = window_ports().sound();
    w.set_text(kName, r.name());
    g.shown_restaurant() = &r;
    sound.choose_music();
    show_inside(g, r);
    sound.change_restaurant(&r);
    if (g.shown_person()) {
        g.shown_person() = nullptr;
        g.person_was_chosen() = 1;
        g.subject() = 0;
        close_page(g);
        go_to_first_page(g);
        window_ports().menu().show(int32_t(open_rival_page(g)));
    }
    if (r.count_staff(uint32_t(Profession::Manager)) == 0 && g.page_number(g.view()) == kManagerPage) w.notify(kSubjectIsGone, gui::Note::Answer);
    else mark_rival_tabs(*g.tabs());
    show_stars(w);
    g.page()->notify(kOtherRival, gui::Note::Answer, uint32_t(r.number()));
}
void leave_for(Game& g, int32_t view) {
    g.person_was_chosen() = 0;
    g.shown_person() = nullptr;
    change_view(g, view, 0);
}
void choose_rival(Game& g, gui::Window& w) {
    List* const lines = new_list();
    List* const all = list_rival_restaurants(g);
    for (int32_t i = 0; i < all->count; ++i) {
        auto& r = *all->at<Restaurant>(i);
        add_line(*lines, r.name(), address_of(&r), g.company_or_none(r.company())->colour());
    }
    delete_list(all);
    choose_from_list(g, kOtherRival, texts()[text_id::kRestaurantOfCompetitor], texts()[text_id::kChooseRestaurantOfRival], lines, 0, &w);
}
void on_rival_screen_answer(gui::Window& w, int32_t id, uint32_t value) {
    Game& g = game();
    gui::MenuSystem& menu = window_ports().menu();
    // The page of the own restaurants, not of the competitors: that is what the original opens.
    const auto show_first_page = [&] {
        go_to_first_page(g);
        mark_rival_tabs(*g.tabs());
        close_page(g);
        menu.show(int32_t(open_restaurant_page(g)));
    };
    switch (id) {
    case kRestaurantWasChanged: object_windows().rival_restaurant = g.shown_restaurant(); break;
    case kSubjectIsGone:
        forget_subject(g);
        if (g.view() == Game::RestaurantView) show_first_page();
        break;
    case kStaffHasChanged:
        if (g.page_number(g.view()) != kManagerPage) {
            if (g.view() == Game::RestaurantView) mark_rival_tabs(*g.tabs());
        } else if (g.shown_restaurant() && !g.shown_restaurant()->count_staff(uint32_t(Profession::Manager))) {
            forget_subject(g);
            show_first_page();
        }
        break;
    case kLeaveProgram: change_view(g, result_view::kLost, 0); break;
    case kContestBegins:
        g.last_page_number(Game::PizzaView) = g.page_number(Game::PizzaView);
        g.page_number(Game::PizzaView) = 6;                     // the task of the contest
        change_view(g, Game::PizzaView, 0);
        break;
    case kShowRivalRecipe:
        g.last_page_number(Game::PizzaView) = g.page_number(Game::PizzaView);
        g.page_number(Game::PizzaView) = kSubjectPage;
        change_view(g, Game::PizzaView, 0);
        g.shown_recipe() = from_address<Recipe>(value);
        break;
    case kOtherRival: {
        auto* const chosen = from_address<Restaurant>(uint32_t(g.dialog_value()));
        if (!is_open(chosen) || !g.company_or_none(chosen->company())) return;   // closed while the user chose
        object_windows().rival_restaurant = chosen;
        show_shown_rival(w);
        break;
    }
    case kObjectIsGone:
        forget_subject(g);
        if (g.view() != Game::RestaurantView) return;
        go_to_first_page(g);
        mark_rival_tabs(*g.tabs());
        close_page(g);
        menu.show(int32_t(open_rival_page(g)));
        break;
    case kRivalIsGone:
        forget_subject(g);
        close_page(g);
        go_to_first_page(g);
        menu.show(int32_t(open_rival_page(g)));
        break;
    case kRivalTabsHaveChanged: mark_rival_tabs(*g.tabs()); break;
    case kStarsHaveChanged: show_stars(w); break;
    default: break;
    }
}
} // namespace
void end_rival_screen() { end_displays(); }
void open_rival_screen(gui::Window& w) {
    enum { kBefore = 1013, kAfter, kCity = 1018, kRestaurants, kRecipes, kStatistics, kOptions, kName = 1039, kDecorations = 1041, kMoney = 1072,
        kLogo = 8008 };
    constexpr int32_t kLeftKey = 305, kRightKey = 307;
    Game& g = game();
    ObjectWindows& state = object_windows();
    for (int32_t i = 0; i < 5; ++i) w.set_feels_mouse(kDecorations + i, 0);
    state.rival_restaurant = g.shown_restaurant();
    window_ports().sound().enter_restaurant(state.rival_restaurant.get());
    w.add_hotkey(kBefore, kLeftKey);
    w.add_hotkey(kAfter, kRightKey);
    w.end_function = object_window_ports().function(ObjectWindowPorts::End::RivalScreen);
    w.end_argument = 0;
    w.add_group(gui::Group::Kind::OneDown, {{kRestaurants, kCity, kRecipes, kStatistics, kOptions}});
    show_time(g, &w);
    if (state.rival_restaurant) w.set_text(kName, state.rival_restaurant->name());
    show_logo(w, kLogo, &own_company());
    NumberDisplay& money = *g.money_display();
    money.open(address_of(&w), kMoney);
    money.set(int64_t(own_company().money()), false);
    show_stars(w);
    if (!g.player(0)->tasks()->is_over()) show_tutorial(g, true);
}
void on_rival_screen_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    enum { kPicture = 45, kFirstLetter = 7000, kLetters = 11, kBefore = 1013, kAfter, kCity = 1018, kRecipes = 1020, kStatistics, kOptions, kChoose = 1036 };
    Game& g = game();
    if (id >= kFirstLetter && id < kFirstLetter + kLetters) return open_letter(g, int32_t(note), id);
    switch (note) {
    case gui::Note::Button:
        if (g.dialog()) close_dialog(g);
        switch (id) {
        case kBefore:
        case kAfter:
            if (!is_open(object_windows().rival_restaurant.get())) break;   // closed, and the message is on its way; the original crashes, also below
            step_through_rivals(id == kAfter ? 1 : -1);
            show_shown_rival(w);
            break;
        case kCity: leave_for(g, Game::CityView); break;
        case kRecipes: leave_for(g, Game::PizzaView); break;
        case kStatistics: leave_for(g, Game::StatisticsView); break;
        case kOptions: leave_for(g, Game::SystemView); break;
        case kChoose: choose_rival(g, w); break;
        default: break;
        }
        break;
    case gui::Note::GraphicLeftPress: {
        if (id == kPicture) break;
        if (g.placed_type() != -1 || !is_open(object_windows().rival_restaurant.get())) return;
        const Point& at = *from_address<Point>(value);
        const Hit& hit = *object_windows().rival_restaurant->pick(at.x, at.y);
        if (hit.kind != Hit::PersonHit || !hit.what) return;
        auto& person = static_cast<Person&>(*hit.what);
        if (!person.is_vermin()) show_subject(g, nullptr, &person, nullptr, false);
        break;
    }
    case gui::Note::GraphicLeftRelease:
    case gui::Note::GraphicMove:
    case gui::Note::GraphicRightPress:
    case gui::Note::GraphicRightRelease: drag_map(g, id, note, *gui::pointer<MouseMove>(value)); break;
    case gui::Note::WindowHide:
        g.messages().hide(false);
        close_tutorial(g);
        break;
    case gui::Note::WindowShow: g.messages().show(address_of(&w), kFirstLetter); break;
    case gui::Note::Answer: on_rival_screen_answer(w, id, value); break;
    default: break;
    }
}
} // namespace pc2::sim
