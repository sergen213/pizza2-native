// What the pages about competitors, people, buildings and furniture have in common.
#include "sim/object_windows.h"
#include <cstring>
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/furniture.h"
#include "sim/game.h"
#include "sim/game_queries.h"
#include "sim/gui_canvas.h"
#include "sim/gui_menu.h"
#include "sim/gui_ports.h"
#include "sim/map.h"
#include "sim/new_list.h"
#include "sim/player.h"
#include "sim/portraits.h"
#include "sim/restaurant.h"
#include "sim/rounding.h"
#include "sim/sprite_library.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/visits.h"
#include "sim/window_ports.h"
#include "sim/placing.h"

namespace pc2::sim {
namespace { ObjectWindowPorts* g_ports; }
void set_object_window_ports(ObjectWindowPorts& p) { g_ports = &p; }
ObjectWindowPorts& object_window_ports() { return *g_ports; }

Company& own_company() {
    Game& g = game();
    return *g.company(g.own_company());
}
Restaurant* shown_rival() { return game().shown_restaurant().get(); }
Missions& user_missions() { return *game().player(0)->missions(); }

// ---- what the windows say
void show_visible(gui::Window& w, std::initializer_list<int32_t> ids, bool visible) {
    for (const int32_t id : ids) {
        if (visible) w.show(id, true);
        else w.hide_now(id);
    }
}
void show_satisfaction(gui::Window& w, int32_t id, bool has_goods, int32_t quality) {
    show_ratings(w, id, texts()[text_id::kQualityRating], [&](int32_t group) { return has_goods ? satisfaction(game(), group, quality) : 0; });
}
void show_helpers(gui::Window& w, int32_t id, Company& c, Role role) {
    Building* const home = c.headquarters().get();
    const int32_t count = home ? home->count_visitors(role) : 0;
    w.set_text_colour(id, count ? kBlack : kRed);
    show_number(w, id, count);
}
void show_portrait(gui::Window& w, int32_t id, Employee& e) { object_window_ports().portraits().show(address_of(&w), id, e); }
void show_strength(gui::Window& w, Company& c, Role role, const StrengthTexts& ids) {
    print(w, ids.level, "%s %d", texts()[text_id::kLevel], role == Role::Guard ? c.guard_level() : role == Role::Thug ? c.thug_level() : c.gangster_level());
    show_number(w, ids.success, c.trait(role, Trait::Success));
    show_number(w, ids.strength, c.trait(role, Trait::Strength));
    show_number(w, ids.health, c.trait(role, Trait::Health));
}
void help(const char* file, int32_t title) { show_help(game(), kHelpWasRead, file, texts()[title], nullptr); }
void warn(const char* text) { show_message(game(), kHelpWasRead, texts()[text_id::kAttention], text, nullptr); }
void warn(int32_t phrase) { warn(texts()[phrase]); }
bool is_attackable(Building* building, Person* guard) {
    constexpr int32_t kProtectionIsPaid = 1713;
    const bool may = may_be_attacked(game(), building, guard);
    if (!may) warn(kProtectionIsPaid);
    return may;
}
void leave_page() { game().main_window()->notify(kObjectIsGone, gui::Note::Answer); }

void attach_text(gui::Window& w, int32_t slider, int32_t text, const char* format) {
    w.tell(slider, gui::Kind::Slider, gui::Message::AttachText, text, gui::ports().share_text(format));
}
void set_text_of_button(gui::Window& w, int32_t id, int32_t phrase) { w.set_button_text(id, texts()[phrase]); }
void add_line(List& lines, const char* text, uint32_t value, uint32_t colour) {
    auto* const line = static_cast<ListEntry*>(host().allocate(sizeof(ListEntry)));
    line->create(text, value, colour);
    lines.add(line);
}
Restaurant* restaurant_in(Building& b) { return game().company_or_none(b.company())->restaurants().at<Restaurant>(b.premises()); }
City& played_city() { return game().played_city(); }
bool call_police(int32_t price) {
    constexpr int32_t kNoMoney = 32, kNoPolice = 43, kPoliceIsBusy = 44, kNoReason = 45;
    Game& g = game();
    City& city = played_city();
    if (city.police_stations() <= 0) return warn(kNoPolice), false;
    if (own_company().money() - price < 0) return warn(kNoMoney), false;
    if (int32_t(random().in_range(1, 100)) > city.police_share(g.own_player_company())) {
        warn(kNoReason);                                    // but they keep the money
        own_company().pay(Expense::Crime, float(price), false, -1);
        return false;
    }
    if (!g.shown_restaurant() || !city.raid(*g.shown_restaurant())) return warn(kPoliceIsBusy), false;
    own_company().pay(Expense::Crime, float(price), false, -1);
    return true;
}

void show_building_picture(gui::Window& w, int32_t sprite, BuildingPicture size, int32_t id, int32_t colour, Building& b) {
    char name[0x200];
    // Without what stands before the dot and tells the direction; a building at the edge of the city has another letter for this.
    const auto from_map = [&](size_t letters) {
        std::strcpy(name, object_window_ports().pictures().sprites()[sprite].name);
        std::strchr(name, '.')[-ptrdiff_t(letters)] = 0;
    };
    switch (b.type()) {
    case BuildingType::Playground: std::strcpy(name, "Kletterhaus"); break;
    case BuildingType::Stadium: std::strcpy(name, "H_STADION"); break;
    case BuildingType::TrainStation: std::strcpy(name, "H_BAHNHOF"); break;
    case BuildingType::SpecialBuilding: from_map(b.facing() == -1 ? 2 : 1); break;
    default: from_map(1); break;
    }
    char file[0x100];
    if (size == BuildingPicture::Large) {
        if (colour >= 0) std::snprintf(file, sizeof file, "buildings\\MG_%s%d.spr", name, colour);
        else std::snprintf(file, sizeof file, "buildings\\MG_%s.spr", name);
    } else {
        if (colour >= 0) std::snprintf(file, sizeof file, "buildings\\M_%s%d.0.spr", name, colour);
        else std::snprintf(file, sizeof file, "buildings\\M_%s.0.spr", name);
    }
    gui::Element* const element = w.find(id);
    if (!element) return;
    if (element->kind == gui::Kind::Picture) w.set_picture(id, file);
    else if (element->kind == gui::Kind::Canvas) {
        auto& canvas = static_cast<gui::Canvas&>(*element);
        canvas.clear();
        gui::MenuSystem& menu = window_ports().menu();
        gui::PictureRef picture;
        if (!menu.load_picture(file, false, picture)) return;
        const Size room = canvas.size(), used = picture.sprite->picture();
        picture.sprite->draw(*canvas.context, (room.width - used.width) >> 1, (room.height - used.height) >> 1);
        menu.release_picture(picture.name);
    }
}

// ---- furniture that the user moves or sells
static bool cannot_be_moved(Restaurant& r, Furniture& f, FurnitureType& t) {
    const int32_t kind = t.kind();
    return (kind == FurnitureType::kChair || kind == FurnitureType::kTable) && is_in_use(r, f);
}
void take_up_furniture(Furniture& f) {
    Game& g = game();
    Restaurant& r = *g.shown_restaurant();
    Map& m = *r.map();
    FurnitureType& type = *g.furniture_types().at<FurnitureType>(f.type());
    if (cannot_be_moved(r, f, type)) return;
    g.placed_type() = f.type();
    g.placed_variant() = f.variant();
    r.remove_furniture(&f);
    f.redraw(m);
    Cell& cell = m.cells()[f.tile()];
    clear_marks(cell);
    m.is_placing() = 1;
    m.ghost_sprite() = cell.state->object.sprite;
    g.placed_direction() = type.direction_of(cell.state->object.sprite, f.variant());
    m.put_sprite(cell, kNoSprite, 1);
    g.placed_column() = f.column();
    g.placed_row() = f.row();
    g.ignores_click() = 1;
    if (List* const cells = m.cells_under(f)) {
        m.unblock(*cells);
        delete_list(cells);
    }
    m.mark_furniture(r);
    m.changed() = 1;
}
void sell_shown_furniture(Furniture& f) {
    Game& g = game();
    Restaurant& r = *g.shown_restaurant();
    Map& m = *r.map();
    if (cannot_be_moved(r, f, *g.furniture_types().at<FurnitureType>(f.type()))) return;
    g.placed_type() = -1;
    m.is_placing() = 0;
    r.sell_from_room(&f);
    m.changed() = 1;
}

// ---- prices
int32_t SpecialPrice::of(int32_t price) const {
    const int32_t* const rewards = user_missions().rewards();
    const int32_t* const punishments = user_missions().punishments();
    const auto has = [&](Reward r) { return r != Reward::None && rewards[int(r)]; };
    if ((is_annoyance && has(Reward::FreeAttacks)) || has(own)) return 0;
    if (has(half)) return price / 2;
    const bool costs_more = (own != Reward::None && punishments[int(own)]) || (dear != Punishment::None && punishments[int(dear)]);
    return costs_more ? half_as_much_again(price) : price;
}
void SpecialPrice::use_up() const {
    int32_t* const rewards = user_missions().rewards();
    if (own != Reward::None && rewards[int(own)]) --rewards[int(own)];
    else if (half != Reward::None && rewards[int(half)]) {
        if (is_annoyance) --rewards[int(half)];             // the one for attacks lasts for ever
    } else if (int32_t* const punishments = user_missions().punishments(); own != Reward::None && punishments[int(own)]) --punishments[int(own)];
}
bool pay_for_crime(Company& c, int32_t price) {
    if (c.pay(Expense::Crime, float(price), true, -1)) return true;
    constexpr int32_t kNoMoney = 32;
    warn(kNoMoney);
    return false;
}
int32_t talent_of(Company& c, int32_t talent) { return c.leader()->talent(Talent(talent)); }
int32_t guard_wage(Company& c) { return guard_wage(talent_of(c, int32_t(Talent::Guard))); }

// ---- somebody else's staff
void show_employee(gui::Window& w, Employee& e) {
    enum { kAbilities = 1282, kWage = 1299, kAbility = 1300, kName = 1301, kProfession = 1303, kAge = 1304 };
    enum { kSkillLater = 9000, kSkill, kSpeedLater, kSpeed, kMotivationLater, kMotivation, kHealthLater, kHealth };
    constexpr int32_t kProfessions = 584, kAbilitiesOf = 588;
    w.set_text(kName, e.person()->name());
    show_number(w, kAge, e.age());
    w.set_text(kProfession, texts()[kProfessions + int32_t(e.profession())]);
    show_number(w, kAbility, e.ability());
    show_money(w, kWage, e.wage());
    w.set_text(kAbilities, texts()[kAbilitiesOf + int32_t(e.profession())]);
    for (const int32_t id : {kSkill, kSpeed, kMotivation, kHealth, kSkillLater, kSpeedLater, kMotivationLater, kHealthLater}) w.set_range(id, 0, 100, false);
    w.set_value(kSkill, e.skill());
    w.set_value(kSpeed, e.speed());
    w.set_value(kMotivation, e.motivation());
    w.set_value(kHealth, e.health());
    w.set_value(kSkillLater, e.skill() + e.pending(Employee::Skill));
    w.set_value(kSpeedLater, e.speed() + e.pending(Employee::Speed));
    w.set_value(kMotivationLater, e.motivation() + e.pending(Employee::Motivation));
    w.set_value(kHealthLater, e.health() + e.pending(Employee::Health));
}
void show_bribes(gui::Window& w, Employee& e, bool also_beating) {
    enum { kSkill = 1293, kSpeed, kMotivation, kBeating };
    const bool possible = e.is_stable();                    // nobody else is changing him
    show_visible(w, {kSkill, kSpeed, kMotivation}, possible);
    if (also_beating) show_visible(w, {kBeating}, possible);
}
static int32_t bribe_price(Employee& e) { constexpr int32_t kPerPercent = 20; return e.motivation() * kPerPercent; }
void ask_to_bribe(Employee& e, int32_t answer) {
    char question[0x80];
    std::snprintf(question, sizeof question, texts()[text_id::kReallyBribe], bribe_price(e));
    ask(game(), answer, texts()[text_id::kEmployee], question, kNoAnswer, nullptr, -1, false);
}
void ask_to_beat_up() {
    Henchman* const thug = own_company().find_idle(Role::Thug);
    if (!thug) return warn(text_id::kNoThugAvailable);
    char question[0x80];
    std::snprintf(question, sizeof question, texts()[text_id::kReallyBeatUp], kBeating);
    ask(game(), kBeatUp, texts()[text_id::kBeatUpEmployee], question, kNoAnswer, nullptr, -1, false);
}
bool ask_to_entice(Employee& e) {
    if (e.company() == Employee::kNobody) return false;
    const char* const title = texts()[text_id::kRecruitEmployee];
    const int32_t price = e.price_to_entice();
    if (own_company().money() < price) {
        show_message(game(), kHelpWasRead, title, texts()[text_id::kNotEnoughMoney], nullptr);
        return true;
    }
    char question[0x100];
    std::snprintf(question, sizeof question, texts()[text_id::kReallyRecruit], price);
    ask(game(), kEntice, title, question, kNoAnswer, nullptr, -1, false);
    return true;
}
void send_to_beat_up(Person& thug, Restaurant& r, Person& victim) {
    send_to_restaurant(thug, r, Job::BeatUp);
    thug.victim() = victim.id();
}
void tell_about(Person& p, int32_t phrase) {
    char text[0x100];
    std::snprintf(text, sizeof text, texts()[phrase], p.name());
    show_message(game(), kHelpWasRead, texts()[text_id::kRecruitEmployee], text, nullptr);
}
// He gets worse: half of what he can now, the rest comes back with time.
bool bribe(Employee& e, int32_t answer) {
    if (!pay_for_crime(own_company(), bribe_price(e))) return false;
    if (answer == kBribeMotivation) {
        const int32_t half = e.motivation() / 2;
        e.set_motivation(half);
        e.pending(Employee::Motivation) = half;
        return true;
    }
    const Employee::Value value = answer == kBribeSkill ? Employee::Skill : Employee::Speed;
    const int32_t all = e.pending(value) + (value == Employee::Skill ? e.base_skill() : e.base_speed()), half = all / 2;
    if (value == Employee::Skill) e.set_base_skill(half);
    else e.set_base_speed(half);
    e.pending(value) = all - half;
    return true;
}
} // namespace pc2::sim
