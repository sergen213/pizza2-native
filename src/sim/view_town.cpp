// The screen of the town, and the pages about it.
#include <algorithm>
#include <cstdio>
#include <strings.h>
#include "sim/building.h"
#include "sim/city.h"
#include "sim/employee.h"
#include "sim/messages.h"
#include "sim/new_list.h"
#include "sim/person.h"
#include "sim/restaurant.h"
#include "sim/view_pages_town.h"
#include "sim/view_town_internal.h"

namespace pc2::sim {
namespace {
constexpr int32_t kHelp = 8000;
enum View : int32_t { kTownView = 1, kHeadquartersView, kAdministrationView, kRestaurantView, kResultView = 9, kNextCityView = 22 };
// Pages of these views, and what Game::selected_page() names.
enum Page : int32_t { kFirstPage = 1, kBuildPage = 3, kGuardsPage = 8, kSelectedPage = 10, kRentPage = 11, kAdministrationPage = 12 };
enum Selected : int32_t { kPoster = 8, kWarehouse = 10, kRestaurant = 15, kUnderConstruction = 20, kPosterMade = 25, kPublicBuilding = 29 };

void select(Game& g, Building& b) {
    g.shown_building() = &b;
    b.show();
}
} // namespace

// ---- the screen -----------------------------------------------------------------------------------------------------------------------
namespace screen {
enum { kTownList = 1036, kTownName = 1039, kMoney = 1072, kLogo = 8008, kFarther, kNearer = 8011, kZoomPicture = 8014, kZoomName, kSmallMap, kNoElement = 45 };
static void reopen_page(Game& g, bool marks_tab) { window_ports().menu().show(int32_t(open_town_page(g, marks_tab))); }
static void open_selected_page(Game& g, int32_t what) {
    close_page(g);
    g.selected_page() = what;
    reopen_page(g, false);
}
static void use_zoom(Game& g, gui::Window& w) {
    w.set_text(kZoomName, g.played_city().file().name);
    town_view_ports().set_zoom(g, town_view_state().zoom);
    if (Map* const m = g.played_city().map().get()) town_view_ports().limit_view(*m);
}
static void zoom_out(Game& g, gui::Window& w) {
    int32_t& zoom = town_view_state().zoom;
    ++zoom;
    if (zoom >= town_view_ports().zoom_steps(g)) {
        w.hide_now(kFarther);
        zoom = town_view_ports().zoom_steps(g);
    }
    w.show(kNearer, true);
    use_zoom(g, w);
}
static void zoom_in(Game& g, gui::Window& w) {
    int32_t& zoom = town_view_state().zoom;
    if (--zoom < 1) {
        w.hide_now(kNearer);
        zoom = 0;
    }
    w.show(kFarther, true);
    use_zoom(g, w);
}
static void ask_for_town(Game& g, gui::Window& w) {
    List* const towns = new_list();
    for (int32_t i = 0; i < g.cities().live; ++i) towns->add(new_entry(g.city(i)->file().name, 0));
    choose_town(g, kTownChosen, texts()[24], texts()[25], towns, g.current_city(), &w);
}
static void pick(Game& g, const gui::Mouse& mouse) {
    enum { kNothing, kPerson };
    const TownViewPorts::Picked& hit = town_view_ports().pick(g.played_city(), mouse.at.x, mouse.at.y);
    if (hit.kind == kNothing || !hit.what) return;
    if (hit.kind == kPerson) show_person(g, static_cast<Person&>(*hit.what));
    else show_building_page(static_cast<Building&>(*hit.what), false);
}
static void leave_city(Game& g) {
    constexpr int32_t kLastCity = 9;
    TownViewState& state = town_view_state();
    if (state.settings.free_game) {
        state.after_game = kMainMenu;
        change_view(g, kResultView, 0);
        return;
    }
    ++state.campaign_city;
    state.after_game = kNextCity;
    std::snprintf(state.city_name, sizeof state.city_name, "%s", state.campaign_cities.at<const char>(state.campaign_city));
    state.file_to_load[0] = 0;
    town_view_ports().remember_player(g);
    if (state.campaign_city == kLastCity) state.protection_money = truncate(town_view_ports().income(own_company(g), int32_t(Income::ProtectionMoney), kAll, kAll));
    change_view(g, kNextCityView, 0);
}
// As if the user had clicked somebody or something on the map.
static void visit(Game& g, Building& b, bool gives_orders) {
    g.shown_person() = nullptr;
    g.person_was_chosen() = 1;
    show_building_page(b, gives_orders);
}
static void look_at(Game& g, Building* b) {                 // also when its page is open already
    if (!b) return;
    g.shown_building() = nullptr;
    show_building_page(*b, false);
    select(g, *b);
}
static void on_answer(Game& g, gui::Window& w, int32_t id, uint32_t value) {
    WindowPorts& ports = window_ports();
    switch (id) {
    case kPosterPutUp: open_selected_page(g, kPosterMade); break;
    case kPosterChosen: open_selected_page(g, kPoster); break;
    case kPublicBuildingShown: open_selected_page(g, kPublicBuilding); break;
    case kWarehouseShown:
        close_page(g);
        g.selected_page() = kWarehouse;
        select(g, *from_address<Building>(value));
        ports.mark_tab(kTownView, g.tabs().get());
        reopen_page(g, false);
        break;
    case kBuildHere:
        close_page(g);
        open_page_number(g, kTownView, kBuildPage);
        reopen_page(g, false);
        break;
    case kPageLeft: case kPageClosed:
        close_page(g);
        open_page_number(g, kTownView, kFirstPage);
        reopen_page(g, true);
        break;
    case kWorkBegan: case kExtensionBegan: {
        const int32_t view = id == kWorkBegan ? int32_t(kTownView) : g.view();
        close_page(g);
        open_page_number(g, view, kSelectedPage);
        g.selected_page() = kUnderConstruction;
        ports.mark_tab(id == kWorkBegan ? kTownView : kHeadquartersView, g.tabs().get());
        reopen_page(g, false);
        break;
    }
    case kTownChosen: w.set_text(kTownName, g.city(g.dialog_position())->file().name); break;
    case kCityLeft: leave_city(g); break;
    case kEnterRestaurant:
        show_restaurant(g, *from_address<Restaurant>(value));
        change_view(g, kRestaurantView, 0);
        break;
    case kEnterWarehouse: {
        Building& b = *from_address<Building>(value);
        g.shown_building() = nullptr;
        visit(g, b, true);
        b.show();
        break;
    }
    case kDayPassed: g.money_display()->set(int64_t(own_company(g).money()), false); break;
    case kBuildingChosen: look_at(g, from_address<Building>(uint32_t(g.dialog_value()))); break;
    case kBuildingRented: look_at(g, from_address<Building>(value)); break;
    case kRecruitCriminals: visit(g, *g.played_city().random_building(BuildingType::Jail, nullptr, false), true); break;
    case kGuardPlace: visit(g, *from_address<Building>(value), true); break;
    case kBuildingCancelled: {
        Building& b = *g.shown_building();
        g.shown_building() = nullptr;
        show_building_page(b, false);
        break;
    }
    case kTabsChanged:
        if (g.view() == kHeadquartersView) {                // it is gone
            g.shown_building() = nullptr;
            g.selected_page() = 0;
            open_page_number(g, kHeadquartersView, kFirstPage);
        }
        if (g.view() >= kTownView && g.view() <= kAdministrationView) ports.mark_tab(g.view(), g.tabs().get());
        break;
    default: break;
    }
}
} // namespace screen
void open_town_screen(gui::Window& w) {
    using namespace screen;
    Game& g = game();
    TownViewPorts& ports = town_view_ports();
    int32_t& group = town_view_state().town_views;
    ignore_decorations(w);
    if (group != -1) w.remove_group(group);
    ports.at_end(w, TownViewPorts::Page::TownScreen);
    group = group_view_buttons(g, w, kCityButton);
    ports.show_time(g, &w);
    w.set_text(kTownName, g.played_city().file().name);
    const int32_t zoom = g.zoom();
    if (zoom == 0) hide_all(w, {kZoomPicture, kZoomName});
    else {
        w.set_text(kZoomName, g.played_city().file().name);
        show_all(w, {kZoomPicture, kZoomName});
    }
    if (zoom <= 0) w.hide_now(kNearer);
    if (ports.zoom_steps(g) <= zoom) w.hide_now(kFarther);
    show_money(g, w, kMoney);
    show_logo(w, kLogo, &own_company(g));
    show_tutorial_if_running(g);
}
void end_town_screen() {
    game().money_display()->close();
    town_view_state().town_views = -1;
}
void on_town_screen_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    using namespace screen;
    Game& g = game();
    const bool shared = on_screen_event(g, w, id, note, value, kCityButton);
    if (note == gui::Note::WindowShow && shared) w.press(kSmallMap, !g.small_map_is_plain());
    if (shared) return;
    switch (note) {
    case gui::Note::Button:
        if (id == kTownList) ask_for_town(g, w);
        else if (id == kFarther) zoom_out(g, w);
        else if (id == kNearer) zoom_in(g, w);
        else if (id == kSmallMap) {
            g.small_map_is_plain() = !g.small_map_is_plain();
            town_view_ports().refresh_small_map(g);
        }
        break;
    case gui::Note::GraphicLeftPress:
        if (id != kNoElement) {
            pick(g, *from_address<gui::Mouse>(value));
            break;
        }
        [[fallthrough]];
    case gui::Note::GraphicLeftRelease: case gui::Note::GraphicMove: case gui::Note::GraphicRightPress: case gui::Note::GraphicRightRelease:
        town_view_ports().click_right(g, w, id, int32_t(note), value);
        break;
    case gui::Note::Answer: on_answer(g, w, id, value); break;
    default: break;
    }
}

void show_building_page(Building& b, bool gives_orders) {
    Game& g = game();
    if (b.type() == BuildingType::Administration) {
        constexpr int32_t kVisitAdministration = 2;         // step of the tutorial
        if (g.selected_page() == kAdministrationPage) return;
        select(g, b);
        g.selected_page() = kAdministrationPage;
        open_page_number(g, kAdministrationView, kAdministrationPage);
        change_view(g, kAdministrationView, 0);
        if (Player::Tasks& t = tasks(g); !t.tutorial_is_off() && t.tutorial_step() == kVisitAdministration) {
            ++t.tutorial_step();
            show_tutorial(g, false);
        }
        return;
    }
    if (b.type() == BuildingType::Headquarters && b.company() == g.own_player_company()) {
        if (g.selected_page() == kSelectedPage) return;
        g.shown_building() = &b;
        g.shown_person() = nullptr;
        g.person_was_chosen() = 1;
        b.show();
        const int32_t page = gives_orders ? kGuardsPage : kSelectedPage;
        g.selected_page() = page;
        open_page_number(g, kHeadquartersView, page);
        change_view(g, kHeadquartersView, 0);
        return;
    }
    if (b.for_rent() && b.company() == City::kNobody) {
        g.shown_building() = &b;
        open_page_number(g, g.view(), kRentPage);
        g.tabs()->notify(kNoPageMarked, gui::Note::Answer);
        g.selected_page() = 0;
        close_page(g);
        screen::reopen_page(g, true);
        return;
    }
    constexpr int32_t kLevelForCriminals = 3, kLevelForPosters = 2;
    if (b.type() == BuildingType::Jail && g.played_city().headquarters_level()[g.own_player_company()] < kLevelForCriminals) return refuse(g, kAttention, 35);
    if (b.type() == BuildingType::Poster && b.company() == City::kNobody) {
        if (window_ports().headquarters_level(own_company(g)) < kLevelForPosters) return refuse(g, kAttention, 47);
        if (!own_company(g).restaurants().live) return refuse(g, kAttention, 396);
    }
    if (town_view_ports().select_building(g, b) != kRestaurant) return;
    const List& all = g.company_or_none(b.company())->restaurants();
    Restaurant* here = nullptr;
    for (int32_t i = 0; i < all.live; ++i) {
        here = all.at<Restaurant>(i);
        if (here->building().get() == &b) break;
    }
    show_restaurant(g, *here);
    change_view(g, kRestaurantView, 0);
}

// ---- the balance of the present quarter in this town -----------------------------------------------------------------------------------
namespace {
// Sums are floats in the original, so every step is rounded.
struct Sum {
    float value = 0;
    void add(double x) { value = float(x + value); }
};
enum class Cost { WarehouseRent, Rent, Building, Furniture, Staff, Ingredients, Rest, Purchasing, Advertising, Donations, Training, Count };
} // namespace
void fill_town_balance(gui::Window& w) {
    enum { kLabel = 1084, kAllCosts = 1111, kAllIncome = 1122, kSales, kDelivery, kOther, kResult, kManager = 1144 };
    constexpr int32_t kLines[int(Cost::Count)] = {1113, 1112, 1130, 1129, 1134, 1133, 1138, 1137, 1142, 1141, 8002};
    enum { kStaffGroup = 1, kAdvertisingGroup = 3 };        // of Restaurant::expense_group()
    Game& g = game();
    TownViewPorts& ports = town_view_ports();
    Company& own = own_company(g);
    const int32_t year = g.clock().year, quarter = g.clock().days, town = g.played_city().number();
    Sum costs[int(Cost::Count)], all_costs, all_income, sales, delivery, manager, other;
    const auto cost = [&](Cost c) -> Sum& { return costs[int(c)]; };
    for (int32_t i = 0; i < own.restaurants().live; ++i) {
        Restaurant& r = *own.restaurants().at<Restaurant>(i);
        if (r.city() != town) continue;
        const auto spent = [&](int32_t kind) { return r.expenses(kind, year, quarter); };
        const auto earned = [&](int32_t kind) { return r.income(kind, year, quarter); };
        all_costs.add(spent(kAll));
        cost(Cost::Ingredients).add(spent(12));
        cost(Cost::WarehouseRent).add(spent(0) + float(spent(14)));
        cost(Cost::Rent).add(spent(1));
        cost(Cost::Building).add(spent(2));
        cost(Cost::Furniture).add(spent(4));
        cost(Cost::Staff).add(r.expense_group(kStaffGroup, quarter));
        cost(Cost::Advertising).add(r.expense_group(kAdvertisingGroup, quarter));
        cost(Cost::Rest).add(spent(9) + float(spent(18) + float(spent(5))));
        cost(Cost::Purchasing).add(spent(19));
        cost(Cost::Training).add(spent(11));
        all_income.add(earned(kAll));
        Sum guests;
        for (int32_t group = 0; group < kGuestGroups; ++group) guests.add(earned(group));
        sales.add(guests.value);
        delivery.add(earned(22));
        manager.add(earned(23));
        other.add(earned(21));
    }
    constexpr struct { int32_t kind; Cost line; } kOfCompany[] = {{20, Cost::Donations}, {21, Cost::Donations}, {11, Cost::Training}, {12, Cost::Ingredients}, {10, Cost::Staff},
        {6, Cost::Staff}, {7, Cost::Staff}, {8, Cost::Staff}, {13, Cost::Staff}, {3, Cost::Rent}, {1, Cost::Rent}, {2, Cost::Building}, {0, Cost::WarehouseRent}, {14, Cost::WarehouseRent},
        {4, Cost::Furniture}, {19, Cost::Purchasing}, {15, Cost::Advertising}, {17, Cost::Advertising}, {16, Cost::Advertising}, {9, Cost::Rest}, {5, Cost::Rest}, {24, Cost::Rest},
        {18, Cost::Rest}, {23, Cost::Rest}, {22, Cost::Rest}};
    Sum of_company;
    for (const auto& [kind, line] : kOfCompany) {
        constexpr int32_t kPlanning = 9, kRepairs = 5;
        of_company.add(ports.expenses(own, kind, year, quarter));
        // The original counts planning twice in this line, in the place of repairs.
        cost(line).add(ports.expenses(own, kind == kRepairs ? kPlanning : kind, year, quarter));
    }
    all_costs.add(of_company.value);
    Sum besides;
    for (const int32_t kind : {21, 24, 25}) besides.add(ports.income(own, kind, year, quarter));
    const double earned_by_company = ports.income(own, 20, year, quarter) + besides.value;
    all_income.value = float(all_income.value + earned_by_company);
    show_amount(w, kAllCosts, all_costs.value);
    for (int32_t i = 0; i < int(Cost::Count); ++i) show_amount(w, kLines[i], costs[i].value);
    show_amount(w, kAllIncome, all_income.value);
    show_amount(w, kSales, sales.value);
    show_amount(w, kDelivery, delivery.value);
    show_amount(w, kManager, manager.value);
    show_amount(w, kOther, float(other.value + earned_by_company));
    const double profit = double(all_income.value) - all_costs.value;
    const bool lost = profit < 0;
    w.set_text_colour(kLabel, lost ? kBad : kGood);
    show_phrase(w, kLabel, lost ? 291 : 292);
    w.set_text_colour(kResult, lost ? kBad : kGood);
    show_amount(w, kResult, std::fabs(profit));
}
void on_town_balance_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    if (note == gui::Note::Button) {
        if (id == kHelp) help(game(), "st_bilanz.txt", 278);
    } else if (note == gui::Note::Answer && (id == kMoneyMoved || id == kDayPassed || id == kHourPassed)) fill_town_balance(w);
}

// ---- the user himself -------------------------------------------------------------------------------------------------------------------
void show_talent(gui::Window& w, int32_t id, int32_t value) {
    w.set_text_colour(id, value > 0 ? kGood : warning_if(value < 0));
    show_number(w, id, value);
}
// A row of medals in the middle of the canvas, closer to each other when there are too many.
void show_medals(gui::Window& w, int32_t id, int32_t count, int32_t kind) {
    constexpr int32_t kWidth = 18, kFirstName = 448;
    constexpr const char* kFiles[] = {"Medallien_filiale.spr", "Medallien_pizza.spr", "Medallien_speisekarte.spr"};
    if (!w.tell(id, gui::Kind::Canvas, gui::Message::GetContent)) return;
    const int32_t width = canvas(w, id).size().width;
    int32_t x, y, element_width, element_height;
    place_of(w, id, x, y);
    w.size_of(id, element_width, element_height);
    y += (element_height - kWidth) >> 1;
    float left = float(x), step = 0;
    if (count > 1 && width <= count * kWidth) step = float(double(width - kWidth) / (count - 1));
    else {
        left = float(double((width - count * kWidth) >> 1) + left);
        if (count > 1) step = kWidth;
    }
    int32_t medal = (kind * 5 + 2000) * 100;
    for (int32_t i = 0; i < count; ++i, ++medal) {
        bool is_new = !w.find(medal);
        if (is_new) w.add_picture(medal, truncate(left), y, kFiles[kind]);
        else {
            move(w, medal, truncate(left), y);
            is_new = strcasecmp(from_address<gui::PictureRef>(w.tell(medal, gui::Kind::Picture, gui::Message::GetPicture))->name, kFiles[kind]) != 0;
            if (is_new) w.set_picture(medal, kFiles[kind]);
        }
        if (is_new) {
            char hint[256];
            std::snprintf(hint, sizeof hint, "%d %s", count, texts()[kFirstName + kind]);
            w.set_hint(medal, hint);
        }
        left = float(double(step) + left);
    }
    for (; w.find(medal); ++medal) w.remove(medal);
}
void fill_character(gui::Window& w) {
    enum { kCampaign = 9009, kBorn = 9020, kLearned = 9026, kTogether = 9032, kMedals = 9039, kMedalCounts = 9042, kPortrait = 9047, kLogo, kMissions = 1299, kAge, kName, kCompany = 1307 };
    constexpr int32_t kTalents = 6, kMedalKinds = 3;
    Game& g = game();
    Player& user = *g.player(g.user());
    Company& own = own_company(g);
    town_view_ports().show_portrait(w, kPortrait, *user.file());
    w.set_text(kName, user.name());
    show_count(w, kAge, user.file()->field_40(), 55);
    show_number(w, kMissions, user.missions_won());
    show_number(w, kCampaign, user.campaign_city() + 1);
    for (int32_t i = 0; i < kTalents; ++i) {
        const int32_t born = user.born_talents()[i], learned = user.learned_talents()[i];
        show_talent(w, kBorn + i, born);
        show_talent(w, kLearned + i, learned);
        show_talent(w, kTogether + i, learned + born);
    }
    w.set_text(kCompany, own.name());
    show_logo(w, kLogo, &own);
    int32_t counts[kMedalKinds] = {};
    for (int32_t i = 0; i < user.medals().live; ++i) switch (user.medals().at<Medal>(i)->kind) {
    case MedalKind::BestRestaurant: ++counts[0]; break;
    case MedalKind::BestRoom: ++counts[1]; break;
    case MedalKind::Contest: ++counts[2]; break;
    }
    for (int32_t i = 0; i < kMedalKinds; ++i) {
        if (!counts[i]) print(w, kMedalCounts + i, "%s", texts()[kBlank]);
        else {
            show_number(w, kMedalCounts + i, counts[i]);
            show_medals(w, kMedals + i, counts[i], i);
        }
    }
}
void on_character_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    if (note == gui::Note::Button) {
        if (id == kHelp) help(game(), "st_charakter.txt", 373);
    } else if (note == gui::Note::Answer && id == kHourPassed) fill_character(w);
}

// ---- who lives here ----------------------------------------------------------------------------------------------------------------------
void fill_town_information(gui::Window& w) {
    enum { kShares = 1106, kPopulation = 8011, kFirstTrend = 1079, kTrendsEnd = 1097 };
    constexpr int32_t kFavourites = 200'000;                // ids of new pictures
    constexpr int32_t kIngredientName = 487, kGroupName = 475, kPictureWidth = 21;
    constexpr int32_t kTrends[][6] = {{1092, 1093, 1094, 1091, 1095, 1096}, {1080, 1081, 1082, 1079, 1083, 1084}, {1086, 1087, 1088, 1085, 1089, 1090}}; // no, in and out of fashion
    constexpr int32_t kRows[kGuestGroups] = {1123, 1124, 1126, 1125, 1129, 1130, 1128, 1127}, kFaces[kGuestGroups] = {8013, 8016, 8015, 8014, 8018, 8012, 8019, 8017};
    Game& g = game();
    TownViewPorts& ports = town_view_ports();
    City& town = g.played_city();
    int32_t counts[kGuestGroups], all = 0;
    for (int32_t i = 0; i < kGuestGroups; ++i) all += counts[i] = ports.count_people(g, Role(i));
    for (int32_t i = 0; i < kGuestGroups; ++i) show_number(w, kShares + i, counts[i] * 100 / all);
    const CityFile& file = town.file();
    const struct { int32_t slider; float value; } kValues[] = {{1074, file.rents}, {1073, file.prices}, {1071, file.quality}, {1077, file.patience}, {1076, file.income}, {1075, file.comfort}};
    for (const auto& v : kValues) w.set_value(v.slider, truncate(double(v.value) * 50));
    hide_range(w, kFirstTrend, kTrendsEnd);
    for (int32_t i = 0; i < int32_t(std::size(file.trend)); ++i) w.show(kTrends[file.trend[i] == 0 ? 0 : file.trend[i] == 1 ? 1 : 2][i], true);
    int32_t picture = kFavourites;
    for (int32_t group = 0; group < kGuestGroups; ++group) {
        int32_t x, y;
        place_of(w, kRows[group], x, y);
        for (int32_t i = 0; i < City::kFavourites; ++i, ++picture) {
            const int32_t ingredient = town.favourites()[group][i];
            char name[64];
            std::snprintf(name, sizeof name, "zutaten\\zmi_%02d_a.spr", ingredient + 1);
            w.add_picture(picture, x + i * kPictureWidth, y, name);
            w.set_hint(picture, texts()[kIngredientName + ingredient]);
        }
    }
    show_number(w, kPopulation, ports.count_guests(g));
    for (int32_t i = 0; i < kGuestGroups; ++i) w.set_hint(kFaces[i], texts()[kGroupName + i]);
}
void on_town_information_event(gui::Window&, int32_t id, gui::Note note, uint32_t) {
    if (note == gui::Note::Button && id == kHelp) help(game(), "st_info.txt", 374);
}

// ---- what has to be reached in this town ---------------------------------------------------------------------------------------------------
namespace aims { enum { kText = 1067, kFinish = 8002, kListTitle, kGoals, kNumbers = 8007, kNumbersEnd = 8010, kTimeTitle = 8010, kTime, kMoneyTitle, kMoney }; }
void fill_town_aims(gui::Window& w, bool tells) {
    using namespace aims;
    constexpr int32_t kFirstGoal = 1111, kNoLimit = 11, kLastCity = 8;
    constexpr int32_t kLargestHeadquarters = 0;
    const auto is_a_limit = [](int32_t kind) { return kind == 14 || kind == 28; }; // reached as long as the game goes on
    Game& g = game();
    TownViewState& state = town_view_state();
    Player::Tasks& t = tasks(g);
    const bool free_game = state.settings.free_game;
    for (int32_t i = 0; i < Player::Tasks::kActive; ++i) {
        show_phrase(w, kGoals + i, kNothing);
        w.set_text_colour(kGoals + i, kPlain);
        w.set_text_colour(kNumbers + i, kPlain);
    }
    int32_t row = 0;
    for (int32_t i = 0; i < Player::Tasks::kActive; ++i) {
        const int32_t kind = t.kind(i);
        if (kind < 0) continue;
        const Colour colour = is_a_limit(kind) || t.is_done(i) ? kGood : kBad;
        w.set_text_colour(kGoals + row, colour);
        w.set_text_colour(kNumbers + row, colour);
        show_phrase(w, kGoals + row, kind == kLargestHeadquarters && !free_game ? 1157 : kFirstGoal + kind);
        ++row;
    }
    if (!row) {
        show_phrase(w, kListTitle, 1159);
        hide_range(w, kGoals, kNumbersEnd);
    }
    if (!row || state.settings.play_time == kNoLimit) {
        w.hide_now(kTime);
        show_phrase(w, kTimeTitle, 1160);
    } else show_count(w, kTime, t.hours_left(), 55);
    CityFile& file = g.played_city().file();
    w.set_text(kText, free_game ? texts()[t.all_done() ? 1156 : 1155] : t.all_done() ? file.debriefing : file.briefing);
    if (!free_game && t.all_done() && tells) window_ports().sound().tell_mission(state.campaign_city, true);
    if (t.all_done()) {
        w.show(kFinish, true);
        w.set_button_text(kFinish, texts()[392]);
        hide_all(w, {kListTitle, kTimeTitle, kTime});
    } else w.hide_now(kFinish);
    if (state.campaign_city == kLastCity) {
        show_all(w, {kMoneyTitle, kMoney});
        show_price(w, kMoney, truncate(town_view_ports().income(own_company(g), int32_t(Income::ProtectionMoney), kAll, kAll)));
    } else hide_all(w, {kMoneyTitle, kMoney});
}
void on_town_aims_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    Game& g = game();
    if (note == gui::Note::Button) {
        if (id == kHelp) help(g, "st_mission.txt", 375);
        else if (id == aims::kFinish) question(g, kLeaveCity, kAttention, texts()[393]);
    } else if (note == gui::Note::Answer) {
        if (id == kLeaveCity) tell_main_window(g, kCityLeft);
        else if (id == kHourPassed) fill_town_aims(w, false);
    }
}

// ---- the administration ----------------------------------------------------------------------------------------------------------------------
namespace administration { enum { kFavour = 8104, kInspections = 8108, kInfluence = 8112, kMood = 8131, kPrices = 8133, kStars = 8135, kSponsor = 8137, kStopPaying = 8142, kPayMore, kPaid = 8147, kLogo }; }
void fill_town_administration(gui::Window& w) {
    using namespace administration;
    window_ports().sound().play_building(int32_t(BuildingType::Administration), 0);
    Game& g = game();
    City& town = g.played_city();
    const int32_t own = own_company(g).number(), favour = town.official_favour()[own], influence = (100 - favour) / 3;
    w.set_value(kFavour, favour);
    if (influence) print(w, kInfluence, "-%d %%", influence);
    else w.set_text(kInfluence, "0%");
    show_percent(w, kInspections, town.inspection_share(own));
    show_price(w, kPaid, int32_t(town.mayor_donations()[own]));
    Company* const sponsor = g.company_or_none(town.best_sponsor());
    w.set_text(kSponsor, sponsor ? sponsor->name() : texts()[kNothing]);
    show_logo(w, kLogo, sponsor);
    const int32_t mood = town.mayor_favour()[own], dearer = 60 - mood;
    if (dearer / 2 < 0) show_percent(w, kPrices, dearer / 2);
    else print(w, kPrices, "+%d %%", dearer / 2);
    show_number(w, kStars, dearer / 8 + 75);
    w.set_value(kMood, mood);
    constexpr struct { int32_t all, ordered, found; } kRows[kOffices] = {{8121, 8114, 8124}, {8122, 8116, 8125}, {8123, 8118, 8126}};
    for (int32_t i = 0; i < kOffices; ++i) {
        const City::Inspections& n = town.inspections(Office(i));
        show_number(w, kRows[i].all, n.all);
        show_number(w, kRows[i].ordered, n.ordered);
        w.set_text_colour(kRows[i].found, warning_if(n.with_violation > 0));
        show_number(w, kRows[i].found, n.with_violation);
    }
}
void on_town_administration_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    using namespace administration;
    constexpr int32_t kStep = 5000;
    Game& g = game();
    if (note == gui::Note::Button) {
        City& town = g.played_city();
        const int32_t own = g.own_player_company();
        if (id == kHelp) help(g, "vw_b\xfcrgermeister.txt", 370);
        else if (id == kStopPaying && town.mayor_donations()[own]) {
            town.donate_to_mayor(own, 0);
            town.mayor_favour()[own] = 0;
        } else if (id == kPayMore) {
            const uint32_t before = town.mayor_donations()[own];
            town_view_ports().pay(own_company(g), Expense::MayorDonation, float(kStep), false);
            town.donate_to_mayor(own, before + kStep);
        }
    } else if (note == gui::Note::Answer && id == kMayorPaid) fill_town_administration(w);
}

// ---- the police: the same page as for a police station -----------------------------------------------------------------------------------------
void fill_town_police(gui::Window& w) { town_view_ports().show_police(w); }
void on_town_police_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) { town_view_ports().on_police_event(w, id, int32_t(note), value); }
} // namespace pc2::sim
