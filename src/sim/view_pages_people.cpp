// Pages about people whom the user clicks: officials, the mayor, guests and the staff of competitors.
#include <cstdio>
#include <iterator>
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/fights.h"
#include "sim/game.h"
#include "sim/game_queries.h"
#include "sim/object_windows.h"
#include "sim/player.h"
#include "sim/restaurant.h"
#include "sim/rivals.h"
#include "sim/sound.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/visits.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
constexpr int32_t kHelp = 8000;
constexpr int32_t kNothing = 61, kNoJob = 72;               // phrases
// The page is about somebody who is still there.
bool must_refresh(int32_t id, gui::Note note) { return note == gui::Note::Answer && id == kPeopleHaveMoved && game().shown_person(); }
} // namespace

// ---- officials and the mayor -----------------------------------------------------------------------------------------------------------
void show_official(gui::Window& w, bool speaks) {
    enum { kFavour = 8104, kShare = 8108, kFewer = 8112, kPlace = 8124, kReason = 8173, kOffice = 8175 };
    constexpr int32_t kOfficeNames = 69;
    constexpr int32_t kViolations[City::kViolations] = {8153, 8156, 8159, 8162, 8165, 8168}; // of the user; the next id: of all
    if (speaks) window_ports().sound().say(int32_t(Role::Official), 0, true);
    City& city = played_city();
    Person& p = *game().shown_person();
    const int32_t own = own_company().number(), favour = city.official_favour()[own], fewer = (100 - favour) / 3;
    w.set_value(kFavour, favour);
    if (fewer) print(w, kFewer, "-%d %%", fewer);
    else w.set_text(kFewer, "0%");
    show_percent(w, kShare, city.inspection_share(own));
    Building& where = *p.building();
    Company* const c = game().company_or_none(where.company());
    Restaurant* const r = c ? c->restaurants().at<Restaurant>(where.premises()) : nullptr;
    if (r && p.job() == Job::Inspect) {
        w.set_text(kOffice, texts()[kOfficeNames + p.partner()]);
        w.set_text(kPlace, r->name());
        w.set_text(kReason, texts()[p.condition() == Condition::Bribed ? text_id::kComplaint : text_id::kInspection]);
    } else {
        w.set_text(kReason, texts()[kNothing]);
        w.set_text(kPlace, texts()[kNothing]);
        w.set_text(kOffice, texts()[kNoJob]);
    }
    for (int32_t i = 0; i < City::kViolations; ++i) {
        show_number(w, kViolations[i], city.violations()[i].own);
        show_number(w, kViolations[i] + 1, city.violations()[i].all);
    }
}
void on_official_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    if (note == gui::Note::Button && id == kHelp) help("in_beamter.txt", text_id::kCityOfficial);
    else if (must_refresh(id, note)) show_official(w, false);
}

void show_mayor(gui::Window& w, bool speaks) {
    enum { kFavour = 8104, kFewerInspections = 8108, kPrices = 8112, kSponsor = 8137, kDonated = 8147, kPlace = 8151, kStar = 8154, kRating = 8158,
           kLogo = 8179, kPlaceLabel = 8150, kStarLabel = 8153, kRatingLabel = 8157 };
    constexpr int32_t kPlainMood = 60, kAngryMood = 40, kRatingForStar = 75;    // percent; a better mood lowers what a star needs
    constexpr int32_t kSpoiltGuests = 5;
    struct { CityEvent event; int32_t own, all; } constexpr kEvents[] = {
        {CityEvent::MayorVisits, 8177, 8178}, {CityEvent::RestaurantMedals, 8163, 8164}, {CityEvent::RoomMedals, 8166, 8167},
            {CityEvent::BuildingsArranged, 8169, 8170}
        };
    City& city = played_city();
    Game& g = game();
    const int32_t own = own_company().number(), sponsor = city.best_sponsor(), favour = city.mayor_favour()[own];
    if (speaks)
        window_ports().sound().say(int32_t(Role::Mayor), sponsor == g.own_player_company() ? sentence::kThanks : favour < kAngryMood ? sentence::kIsAngry
            : sentence::kGreeting, true);
    Company* const best = g.company_or_none(sponsor);
    w.set_text(kSponsor, best ? best->name() : texts()[kNothing]);
    show_logo(w, kLogo, best);
    show_money(w, kDonated, int32_t(city.mayor_donations()[own]));
    const int32_t missing = kPlainMood - favour;
    print(w, kFewerInspections, missing / 2 < 0 ? "%d %%" : "+%d %%", missing / 2);
    show_number(w, kPrices, missing / 8 + kRatingForStar);
    w.set_value(kFavour, favour);
    Person& p = *g.shown_person();
    if (p.job() == Job::Inspect) {
        show_visible(w, {kPlaceLabel, kStarLabel, kStar, kRatingLabel, kRating}, true);
        Restaurant* const r = restaurant_in(*p.building());
        int32_t rating = 0;
        print(w, kPlace, "%s", r ? r->name() : "???");
        w.set_text(kStar, r ? texts()[text_id::kGourmetStar] : "");
        if (r) rating = (r->staff_rating(kSpoiltGuests) + r->room_rating(kSpoiltGuests) + r->menu_rating(kSpoiltGuests)) / 3;
        show_number(w, kRating, rating);
    } else {
        w.set_text(kPlace, texts()[kNoJob]);
        show_visible(w, {kPlaceLabel, kStarLabel, kStar, kRatingLabel, kRating}, false);
    }
    for (const auto& e : kEvents) {
        show_number(w, e.own, city.event_count(e.event, own));
        show_number(w, e.all, city.event_count(e.event, City::kNobody));
    }
}
void on_mayor_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    enum { kStop = 8142, kDonate };
    constexpr int32_t kStep = 5000;
    if (note == gui::Note::Answer) {
        if ((id == kPeopleHaveMoved || id == kMayorHasChanged) && game().shown_person()) show_mayor(w, false);
        return;
    }
    if (note != gui::Note::Button) return;
    City& city = played_city();
    const int32_t own = game().own_player_company();
    switch (id) {
    case kHelp: help("In_B\xfcrgermeister.txt", text_id::kMayor); break;
    case kStop:
        if (!city.mayor_donations()[own]) return;
        city.donate_to_mayor(own, 0);
        city.mayor_favour()[own] = 0;
        break;
    case kDonate: {
        const uint32_t donated = city.mayor_donations()[own];
        own_company().pay(Expense::MayorDonation, float(kStep), false, -1);
        city.donate_to_mayor(own, donated + kStep);
        break;
    }
    default: break;
    }
}

// ---- somebody who works for a competitor ---------------------------------------------------------------------------------------------
static Employee& file_of(Person& p) { return *game().staff().at<Employee>(p.employee()); }
static Restaurant* place_of(Employee& e) { return restaurant_of(game(), e.company(), e.restaurant()); }
void show_rival_employee(gui::Window& w, bool speaks) {
    enum { kCompany = 1307, kFaces = 1447, kPlace = 8001, kFace = 9011, kLogo };
    Person& p = *game().shown_person();
    Employee& e = file_of(p);
    if (speaks) window_ports().sound().say(int32_t(p.role()), int32_t(staff_problem(p)), p.is_man());
    show_employee(w, e);
    Restaurant& r = *place_of(e);
    w.set_text(kPlace, r.name());
    Company* const c = game().company_or_none(e.company());
    w.set_text(kCompany, c->name());
    show_logo(w, kLogo, c);
    show_portrait(w, kFace, e);
    show_bribes(w, e, true);
    show_ratings(w, kFaces, texts()[text_id::kStaffRating], [&](int32_t group) { return r.staff_rating(group); });
}
static void abduct(Person& p) {
    constexpr int32_t kNoGangsters = 41, kIsPlanned = 156;
    Employee& e = file_of(p);
    Company& own = own_company();
    if (is_being_abducted(p)) return warn(kIsPlanned);
    Henchman* const h = own.weakest_idle(Role::Gangster);
    if (!h) return warn(kNoGangsters);
    Person* const gangster = game().person(h->person);
    Restaurant* const r = place_of(e);
    if (!r || !gangster || !pay_for_crime(own, kGangsterPrice.of(kAbduction))) return;
    kGangsterPrice.use_up();
    send_armed(*gangster, *r, Job::Abduct);
    gangster->partner() = p.id();
    if (e.profession() == Profession::Cook) user_missions().note(Mission::AbductCook, e.person_id());
}
void on_rival_employee_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    enum { kRecruit = 1292, kSpoilSkill, kSpoilSpeed, kSpoilMotivation, kBeat, kAbduct = 9008 };
    Game& g = game();
    if (note == gui::Note::Answer) {
        switch (id) {
        case kEntice: {
            Person& p = *g.shown_person();
            Employee& e = file_of(p);
            own_company().pay(Expense::Crime, float(e.price_to_entice()), false, -1);
            Restaurant& r = p.inside() ? *g.shown_restaurant() : *place_of(e);
            p.condition() = Condition::Unavailable;
            g.rivals()->replace_victim(r, p);
            p.condition() = Condition::None;
            tell_about(p, text_id::kPersonWillBeAvailable);
            break;
        }
        case kBribeSkill:
        case kBribeSpeed:
        case kBribeMotivation: {
            Person& p = *g.shown_person();
            if (!bribe(file_of(p), id)) return;
            show_rival_employee(w, false);
            p.set_bubble(Bubble::Bribed);
            break;
        }
        case kBeatUp: {
            Company& own = own_company();
            Person* const thug = g.person(own.find_idle(Role::Thug)->person);
            if (!thug || !pay_for_crime(own, kBeating)) return;
            Person& p = *g.shown_person();
            send_to_beat_up(*thug, p.inside() ? *g.shown_restaurant() : *place_of(file_of(p)), p);
            show_rival_employee(w, false);
            break;
        }
        default: if (must_refresh(id, note)) show_rival_employee(w, false); break;
        }
        return;
    }
    if (note != gui::Note::Button) return;
    if (id == kHelp) return help("In_fremdes Personal.txt", text_id::kStaffOfCompetitor);
    if ((id < kRecruit || id > kBeat) && id != kAbduct) return;
    Person* const p = g.shown_person().get();
    if (!is_attackable(nullptr, p)) return;
    switch (id) {
    case kRecruit: if (!ask_to_entice(file_of(*p))) tell_about(*p, text_id::kPersonHasNoContract); break;
    case kSpoilSkill: ask_to_bribe(file_of(*p), kBribeSkill); break;
    case kSpoilSpeed: ask_to_bribe(file_of(*p), kBribeSpeed); break;
    case kSpoilMotivation: ask_to_bribe(file_of(*p), kBribeMotivation); break;
    case kBeat: ask_to_beat_up(); break;
    default: abduct(*p); break;
    }
}
void on_selected_employee_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) { on_branch_staff_event(w, id, note, value); }

// ---- guests --------------------------------------------------------------------------------------------------------------------------------
namespace {
constexpr int32_t kVisits[kCompanies] = {1200, 1203, 1206, 1205, 1208, 1210}, kRatings[kCompanies] = {1201, 1202, 1207, 1204, 1209, 1211};
constexpr int32_t kOpinions = 1216;                         // two sliders for every company: bad, good
void show_guest_state(gui::Window& w) {
    enum { kPatience = 1229, kTastes = 1081 };
    constexpr int32_t kLikes[] = {1082, 1083, 1084, 1081, 1085, 1086}, kDislikes = 6, kIndifferent = 12; // by kind of ingredient; added to it
    Person* const p = object_windows().guest.get();
    if (!p) return;
    w.set_value(kPatience, p->searching() ? 0 : p->countdown());
    for (int32_t i = 0; i < kCompanies; ++i) {
        Company* const c = game().company_or_none(i);
        if (!c) continue;
        show_number(w, kVisits[i], p->visits(c->number()));
        show_number(w, kRatings[i], p->last_rating(c->number()));
        const int32_t opinion = p->opinion(c->number());
        w.set_value(kOpinions + 2 * i, opinion < 0 ? -opinion : 0);
        w.set_value(kOpinions + 2 * i + 1, opinion < 0 ? 0 : opinion);
    }
    for (int32_t i = 0; i < 3 * 6; ++i) w.hide_now(kTastes + i);
    for (int32_t kind = 0; kind < int32_t(std::size(kLikes)); ++kind) {
        const int32_t taste = played_city().taste(kind + 1, p->guest_group());
        w.show(kLikes[kind] + (taste == 0 ? kIndifferent : taste == 1 ? 0 : kDislikes), true);
    }
}
} // namespace
void show_guest(gui::Window& w) {
    enum { kKind = 1129, kName = 1215, kLogos = 8009, kLastPlace = 8015, kPlace, kPicture };
    constexpr int32_t kCelebrity = 1296, kFatMan = 1297, kGroups = 475;
    constexpr const char* kPictures[kGuestGroups] = {"kid", "teen", "studie", "proll", "buero", "bonze", "gruftie", "tourie"};
    Game& g = game();
    w.end_function = object_window_ports().function(ObjectWindowPorts::End::Guest);
    w.end_argument = 0;
    object_windows().guest = g.shown_person();
    Person& p = *object_windows().guest;
    const int32_t group = p.guest_group();
    window_ports().sound().say(int32_t(p.role()), 0, p.is_man());
    w.set_text(kName, p.name());
    for (int32_t i = 0; i < kCompanies; ++i) w.set_range(kOpinions + 2 * i, 100, 0, false);
    const bool is_celebrity = p.role() == Role::Celebrity || p.role() == Role::CelebrityGuest;
    w.set_text(kKind, texts()[p.role() == Role::FatMan ? kFatMan : is_celebrity ? kCelebrity : kGroups + group]);
    show_guest_state(w);
    const int32_t now = g.three_hours();
    if (Building* const b = p.plan(now ? now - 1 : Person::kTimeZones - 1).get())
        show_building_picture(w, b->sprite(), BuildingPicture::Small, kLastPlace, -1, *b);
    if (Building* const b = p.plan(now).get()) show_building_picture(w, b->sprite(), BuildingPicture::Small, kPlace, -1, *b);
    char file[0x100];
    if (p.role() == Role::CelebrityGuest) std::snprintf(file, sizeof file, "M_wissenschaftler.spr");
    else if (p.role() == Role::FatMan) std::snprintf(file, sizeof file, "M_fatman_M01.spr");
    else if (p.role() == Role::Celebrity) std::snprintf(file, sizeof file, "M_promi_M01.spr");
    else std::snprintf(file, sizeof file, "M_%s_%s01.spr", kPictures[group], p.is_man() ? "M" : "W");
    w.set_picture(kPicture, file);
    for (int32_t i = 0; i < kCompanies; ++i) {
        if (Company* const c = g.company_or_none(i)) {
            std::snprintf(file, sizeof file, "LOGOS__0%d.spr", c->logo() + 1);
            w.set_picture(kLogos + i, file);
        } else show_visible(w, {kLogos + i, kOpinions + 2 * i, kOpinions + 2 * i + 1, kVisits[i], kRatings[i]}, false);
    }
    struct { int32_t faces, title; int (Restaurant::*rating)(int); } constexpr kMoods[] = {
        {1146, 1668, &Restaurant::staff_rating}, {1163, 1666, &Restaurant::room_rating}, {1180, 1669, &Restaurant::menu_rating},
            {1197, 1670, &Restaurant::price_rating}
        };
    constexpr int32_t kNoGroup = -1;
    Restaurant* const r = p.inside() ? restaurant_in(*p.pizzeria()) : nullptr;
    for (const auto& m : kMoods) show_mood(w, m.faces, kNoGroup, r ? (r->*m.rating)(group) : 0, r ? texts()[m.title] : nullptr);
}
void end_guest() {
    if (!has_game()) return;
    game().shown_person() = nullptr;
    game().person_was_chosen() = 1;
}
void on_guest_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    if (note == gui::Note::Button) {
        constexpr int32_t kGroups = 475;
        if (id == kHelp) help("In_Zielgruppe.txt", kGroups + object_windows().guest->guest_group());
    } else if (must_refresh(id, note)) {
        if (game().shown_person() == object_windows().guest) show_guest_state(w);
        else show_guest(w);
    }
}
} // namespace pc2::sim
