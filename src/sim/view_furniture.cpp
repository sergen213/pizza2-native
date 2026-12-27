// Pages about the furniture and the ovens of a restaurant, and about the vermin in it.
#include <algorithm>
#include <cstdio>
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/furniture.h"
#include "sim/game.h"
#include "sim/game_queries.h"
#include "sim/gui_menu.h"
#include "sim/list.h"
#include "sim/map.h"
#include "sim/new_list.h"
#include "sim/object_windows.h"
#include "sim/restaurant.h"
#include "sim/rounding.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
constexpr int32_t kHelp = 8000;
constexpr int32_t kFurnitureTitle = 421, kFurnitureRating = 1666, kPieces = 435; // phrases
enum { kPriceNew = 1423, kValue = 1425, kFaces = 1369 };

Player& owner_of(Restaurant& r) { return *game().company_or_none(r.company())->leader(); }
FurnitureType& type_of(Furniture& f) { return *game().furniture_types().at<FurnitureType>(f.type()); }
void show_room_ratings(gui::Window& w, Restaurant& r) {
    show_ratings(w, kFaces, texts()[kFurnitureRating], [&](int32_t group) { return r.room_rating(group); });
}
} // namespace

// ---- furniture -------------------------------------------------------------------------------------------------------------------------------------
namespace {
enum { kRanges = 8035 };
constexpr int32_t kRangeCount = 3, kThisPiece = 2;          // only with the last button the page shows the chosen piece
void show_furniture_now(gui::Window& w) {
    enum { kName = 1417, kStyleLabel, kStyle, kPriceLabel = 1422, kValueLabel = 1424, kPicture = 8006, kCondition = 1465, kRepairs = 1468, kCount = 1474,
        kPriceOfAll, kValueOfAll, kCleanliness = 8009 };
    constexpr int32_t kStyles = 451;
    Restaurant& restaurant = *game().shown_restaurant();
    Player& owner = owner_of(restaurant);
    Furniture* const f = game().shown_furniture().get();
    const bool is_there = object_window_ports().furniture_range() == kThisPiece && restaurant.owns(f);
    for (const int32_t id : {int32_t(kPicture), int32_t(kName), int32_t(kStyleLabel), int32_t(kStyle), int32_t(kPriceLabel), int32_t(kPriceNew),
        int32_t(kValueLabel), int32_t(kValue)})
        w.show(id, is_there);
    if (is_there) {
        FurnitureType& type = type_of(*f);
        char file[0x100];
        if (type.kind() == FurnitureType::kChair || type.kind() == FurnitureType::kTable) {
            // Every variant has a picture of its own, unless it looks like the first one.
            const bool differs = type.tiles(f->variant())[0] != type.tiles(0)[0];
            std::snprintf(file, sizeof file, "Moebel\\%s_%c.spr", type.picture(), 'A' + (differs ? f->variant() : 0));
        } else std::snprintf(file, sizeof file, "Moebel\\%s.spr", type.picture());
        w.set_picture(kPicture, file);
        w.set_text(kName, type.name());
        w.set_text(kStyle, texts()[kStyles + type.style()]);
        const Furniture::Worth worth = f->worth(owner);
        show_money(w, kPriceNew, worth.value + worth.repair);
        show_money(w, kValue, worth.value);
    }
    const int32_t count = restaurant.furniture().count;
    print(w, kCount, "%d %s", count, texts()[kPieces]);
    int32_t value = 0, repairs = 0, condition = 0;
    for (int32_t i = 0; i < count; ++i) {
        Furniture& piece = *restaurant.furniture().at<Furniture>(i);
        const Furniture::Worth worth = piece.worth(owner);
        value += worth.value;
        repairs += worth.repair;
        condition += piece.condition();
    }
    show_money(w, kPriceOfAll, value + repairs);
    show_money(w, kValueOfAll, value);
    show_money(w, kRepairs, repairs);
    w.set_value(kCleanliness, restaurant.cleanliness());
    w.set_value(kCondition, count ? condition / count : 0);
    show_room_ratings(w, restaurant);
}
void repair_everything(Restaurant& r) {
    const List& all = r.furniture();
    Player& owner = owner_of(r);
    int32_t price = 0;
    for (int32_t i = 0, n = all.count; i < n; ++i) price += all.at<Furniture>(i)->worth(owner).repair;
    r.spend(int(Expense::Repairs), float(price), false, -1);
    for (int32_t i = 0, n = all.count; i < n; ++i) {
        Furniture& f = *all.at<Furniture>(i);
        if (f.condition() < 1) f.repair(*r.map());
        else f.set_condition(100);
    }
}
} // namespace
void end_furniture() {
    Game& g = game();
    window_ports().menu().tells_moves = 0;
    g.placed_type() = -1;
    if (g.shown_restaurant()) g.shown_restaurant()->map()->is_placing() = 0;
}
void show_furniture(gui::Window& w) {
    window_ports().menu().tells_moves = 1;
    w.remove_groups();
    w.add_group(gui::Group::Kind::OneDown, {{kRanges, kRanges + 1, kRanges + 2}});
    object_window_ports().furniture_range() = kThisPiece;
    w.press(kRanges + kThisPiece, true);
    w.end_function = object_window_ports().function(ObjectWindowPorts::End::Furniture);
    w.end_argument = 0;
    show_furniture_now(w);
    show_room_ratings(w, *game().shown_restaurant());       // once more, as in the original: the places of its texts in memory depend on it
}
void on_furniture_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    enum { kRepairAll = 1469, kSellAll };
    Game& g = game();
    if (note == gui::Note::Answer) {
        if (id == kSellEverything) g.shown_restaurant()->request_change(Restaurant::Clear);
        else if (id == kHourHasPassed || id == kConditionHasChanged) show_furniture_now(w);
        return;
    }
    if (note != gui::Note::Button || !g.shown_furniture()) return;
    if (id == kHelp) help("In_M\xf6" "bel.txt", kFurnitureTitle);
    else if (id == kRepairAll) repair_everything(*g.shown_restaurant());
    else if (id == kSellAll) ask(g, kSellEverything, texts()[kFurnitureTitle], texts()[text_id::kReallySellFurniture], kNoAnswer, nullptr, -1, false);
    else if (id >= kRanges && id < kRanges + kRangeCount) {
        object_window_ports().furniture_range() = id - kRanges;
        show_furniture_now(w);
    }
}

// ---- ovens -------------------------------------------------------------------------------------------------------------------------------------------
namespace {
void show_oven_now(gui::Window& w) {
    enum { kCondition = 1414, kSpeed = 1419, kSkill = 1421, kRepair = 1429, kMeanCondition = 1478, kRepairAll = 1482, kLoad = 1486, kCleanliness,
        kCount = 1490 };
    ObjectWindows& state = object_windows();
    Game& g = game();
    Restaurant& restaurant = *g.shown_restaurant();
    Player& owner = owner_of(restaurant);
    w.set_value(kLoad, restaurant.job_load(int(Profession::Cook)));
    w.set_value(kCleanliness, restaurant.cleanliness());
    print(w, kCount, "%d %s", restaurant.count_furniture(uint32_t(FurnitureKind::Oven)), texts()[kPieces]);
    state.ovens = restaurant.furniture_of(uint32_t(FurnitureKind::Oven));    // the original forgets the list that was there
    int32_t speed = 0, repairs = 0, condition = 0;
    Furniture* last = nullptr;
    const int32_t count = state.ovens->count;
    for (int32_t i = 0; i < count; ++i) {
        last = state.ovens->at<Furniture>(i);
        constexpr int32_t kUsualSteps = 15;
        speed += std::max((kUsualSteps - restaurant.baking_steps(type_of(*last))) * 10 / 3 + 100, 0);
        repairs += last->worth(owner).repair;
        condition += last->condition();
    }
    show_number(w, kSpeed, speed);
    int32_t skill = 0;
    for (int32_t i = 0, n = restaurant.count_staff(kAll); i < n; ++i) {
        Employee* const e = restaurant.staff().at<Shift>(i)->employee.get();
        if (e->profession() == Profession::Cook && restaurant.is_on_shift(e, uint32_t(g.three_hours()))) skill += e->ability();
    }
    show_number(w, kSkill, skill);
    show_money(w, kPriceNew, truncate(type_of(*state.oven).price(own_company().leader())));
    const Furniture::Worth worth = state.oven->worth(owner);
    show_money(w, kValue, worth.value);
    show_money(w, kRepair, worth.repair);
    show_money(w, kRepairAll, repairs);
    w.set_value(kMeanCondition, count ? condition / count : 0);
    w.set_value(kCondition, last->condition());             // of the last oven, whichever is shown: a mistake of the original
    show_room_ratings(w, restaurant);
}
void show_picture_of_oven(gui::Window& w) {
    constexpr int32_t kPicture = 8001;
    char file[0x100];
    std::snprintf(file, sizeof file, "moebel\\%s.spr", type_of(*object_windows().oven).picture());
    w.set_picture(kPicture, file);
}
} // namespace
void end_oven() {
    Ptr<List>& ovens = object_windows().ovens;
    if (ovens) delete_list(ovens.get());
    ovens = nullptr;
}
void show_oven(gui::Window& w) {
    ObjectWindows& state = object_windows();
    state.oven_position = 0;
    state.oven = game().shown_furniture();
    state.ovens = game().shown_restaurant()->furniture_of(uint32_t(FurnitureKind::Oven));
    for (int32_t i = 0; i < state.ovens->count; ++i) if (state.ovens->at<Furniture>(i) == state.oven.get()) state.oven_position = i;
    w.end_function = object_window_ports().function(ObjectWindowPorts::End::Oven);
    w.end_argument = 0;
    if (!state.oven) return;
    show_oven_now(w);
    show_picture_of_oven(w);
}
void on_oven_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    enum { kBefore = 1028, kAfter, kSell = 1426, kRepair, kRepairAll = 1480 };
    ObjectWindows& state = object_windows();
    Restaurant& r = *game().shown_restaurant();
    if (note == gui::Note::Answer) {
        if ((id == kStockHasChanged || id == kPeopleHaveMoved) && !r.closed() && state.oven) show_oven_now(w);
        return;
    }
    if (note != gui::Note::Button) return;
    const auto show_at = [&](int32_t position) {
        state.oven_position = position;
        state.oven = state.ovens->at<Furniture>(position);
        show_picture_of_oven(w);
        show_oven_now(w);
    };
    switch (id) {
    case kHelp: help("In_Ofen.txt", text_id::kKitchen); break;
    case kRepair: r.repair(*state.oven); break;
    case kBefore: show_at(state.oven_position == 0 ? state.ovens->count - 1 : state.oven_position - 1); break;
    case kAfter: show_at(state.oven_position + 1 == state.ovens->count ? 0 : state.oven_position + 1); break;
    case kSell:
        r.sell_from_room(state.oven.get());
        end_oven();
        state.ovens = r.furniture_of(uint32_t(FurnitureKind::Oven));
        if (state.ovens->count > 0) return show_at(0);
        state.oven = nullptr;
        game().main_window()->notify(kSubjectIsGone, gui::Note::Answer);
        break;
    case kRepairAll:
        for (int32_t i = 0; i < state.ovens->count; ++i) r.repair(*state.ovens->at<Furniture>(i));
        show_oven_now(w);
        break;
    default: break;
    }
}

// ---- vermin -----------------------------------------------------------------------------------------------------------------------------------------
namespace {
enum { kCallExpensive = 8017, kCallCheap = 8054 };
constexpr int32_t kCheap = 1, kExpensive = 2;               // exterminators
}
void show_pests(gui::Window& w) {
    enum { kRats = 8021, kWoodworms = 8028, kCockroaches, kPriceOfExpensive = 8015, kPriceOfCheap = 8053 };
    constexpr int32_t kCall = 428;
    constexpr int32_t kCheapExterminator = 1'000, kExpensiveExterminator = 10'000;
    Building& b = *game().shown_restaurant()->building();
    set_text_of_button(w, kCallCheap, kCall);
    set_text_of_button(w, kCallExpensive, kCall);
    show_number(w, kRats, b.count_visitors(Role::Rat));
    show_number(w, kWoodworms, b.count_visitors(Role::Woodworm));
    show_number(w, kCockroaches, b.count_visitors(Role::Cockroach));
    show_money(w, kPriceOfCheap, kCheapExterminator);
    show_money(w, kPriceOfExpensive, kExpensiveExterminator);
}
void on_pests_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    constexpr int32_t kTitle = 427, kNoMoney = 32, kIsOnHisWay = 1703;
    Game& g = game();
    if (note == gui::Note::Answer) {
        if (id == kPeopleHaveMoved && g.shown_restaurant()) show_pests(w);
        return;
    }
    if (note != gui::Note::Button) return;
    if (id == kHelp) return help("In_Ungeziefer.txt", kTitle);
    if (id != kCallCheap && id != kCallExpensive) return;
    const int32_t kind = id == kCallCheap ? kCheap : kExpensive;
    Restaurant& r = *g.shown_restaurant();
    Building* const b = r.building().get();
    // An expensive one who is in the house already is not noticed.
    const bool is_here = count_at_work(g, Job(kCheap), Role::Exterminator, b, kAnyCompany) > 0
        || count_on_the_way(g, Job(kind), Role::Exterminator, b, kAnyCompany) > 0;
    if (is_here) {
        if (kind == kExpensive) warn(kIsOnHisWay);
    } else if (!played_city().send_exterminator(kind, r)) show_message(g, kHelpWasRead, texts()[kTitle], texts()[kNoMoney], nullptr);
}
} // namespace pc2::sim
