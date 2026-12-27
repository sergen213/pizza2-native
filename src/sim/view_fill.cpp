// Which function puts the present state of the game into a window that was just opened, and which one presses the tab of the shown page.
#include "sim/branch_views.h"
#include "sim/film_screen.h"
#include "sim/game.h"
#include "sim/game_windows.h"
#include "sim/menu_windows.h"
#include "sim/object_windows.h"
#include "sim/page_subjects.h"
#include "sim/view_pages_town.h"
#include "sim/view_saves.h"
#include "sim/window_ports.h"

namespace pc2::sim {
void fill_page(Window kind, gui::Window& w) {
    if (has_game() && !has_subject(kind)) return;           // it is gone; the message that closes the page is on its way. The original crashes
    switch (kind) {
    case Window::BranchInformation: return fill_branch_information(w);
    case Window::BranchStaff: return fill_branch_staff(w, false, false);
    case Window::BranchFurnishing: return fill_branch_furnishing(w);
    case Window::BranchMenu: return fill_branch_menu(w, true);
    case Window::BranchBalance: return fill_branch_balance(w);
    case Window::BranchAdvertising: return fill_branch_advertising(w);
    case Window::BranchDecorator: return fill_branch_decorator(w);
    case Window::BranchManager: return fill_branch_manager(w);
    case Window::BranchExpansion: return fill_branch_expansion(w);
    case Window::UnderConstruction: return show_building_site(w);
    case Window::HireStaff: return fill_hire_staff(w, false);
    case Window::TownInformation: return fill_town_information(w);
    case Window::TownCharacters: return fill_town_character(w);
    case Window::ConstructBuilding: return fill_construct_building(w);
    case Window::RentBuilding: return fill_rent_building(w, true);
    case Window::TownAims: return fill_town_aims(w, true);
    case Window::TownBalance: return fill_town_balance(w);
    case Window::TownAdvertising: return fill_town_advertising(w);
    case Window::WarehouseDeliveries: return show_deliveries(w);
    case Window::WarehouseExpansion: return show_warehouse_expansion(w);
    case Window::RivalInformation: return show_rival_information(w, false);
    case Window::RivalStaff: return show_rival_staff(w);
    case Window::RivalFurnishing: return show_rival_furnishing(w);
    case Window::RivalMenu: return show_rival_menu(w);
    case Window::RivalContest: return show_rival_contest(w);
    case Window::RivalAnnoyances: return fill_rival_annoyances(w);
    case Window::RivalAttacks: return show_rival_attacks(w);
    case Window::RivalManager: return show_rival_manager(w);
    case Window::Syndicate: return fill_syndicate(w);
    case Window::HeadquartersGuards: return fill_guards(w);
    case Window::HeadquartersExpansion: return fill_extension(w);
    case Window::HeadquartersInformation: return fill_headquarters(w);
    case Window::TownPolice: return fill_town_police(w);
    case Window::TownAdministration: return fill_town_administration(w);
    case Window::RecipeBook: return fill_recipe_book(w);
    case Window::CreateRecipe: return fill_create_recipe(w, true);
    case Window::ContestIngredients: return fill_contest_ingredients(w);
    case Window::MenuCard: return fill_menu_card(w, true);
    case Window::AutomaticRecipes: return fill_automatic_recipes(w);
    case Window::ContestTask: return fill_contest_task(w);
    case Window::CreateContestRecipe: return fill_create_contest_recipe(w);
    case Window::RecipeIngredients: return fill_recipe_ingredients(w);
    case Window::StatisticsBranches: return fill_branches(w, true);
    case Window::StatisticsStaff: return fill_staff_statistics(w);
    case Window::StatisticsRecipes: return fill_recipe_statistics(w, true);
    case Window::StatisticsBalance: return fill_balance(w);
    case Window::StatisticsCompanies: return fill_companies(w);
    case Window::GlossaryPersons: return fill_glossary_persons(w);
    case Window::GlossaryHouses: return fill_glossary_houses(w);
    case Window::GlossaryBuildings: return fill_glossary_buildings(w);
    case Window::GlossaryIcons: return fill_glossary_icons(w);
    case Window::LoadGame: return fill_load_game(w);
    case Window::SaveGame: return fill_save_game(w);
    case Window::SoundOptions: return fill_sound_options(w);
    case Window::SelectedCriminal: return show_criminal(w);
    case Window::WarehouseInformation: return show_warehouse(w);
    case Window::SelectedRivalWarehouse: return show_rival_warehouse(w);
    case Window::SelectedRivalHeadquarters: return show_rival_headquarters(w);
    case Window::Mayor: return show_mayor(w, true);
    case Window::HireCriminals: return show_hiring(w);
    case Window::PosterAdvertising: return show_poster_advertising(w);
    case Window::Stadium: return show_stadium(w);
    case Window::WarehouseSupplier: return show_supplier(w);
    case Window::SelectedFurniture: return show_furniture(w);
    case Window::SelectedJobSeekingGuard: return show_unemployed_guard(w);
    case Window::SelectedRivalGuard: return show_rival_guard(w, true);
    case Window::SelectedGuest: return show_guest(w);
    case Window::CivilServant: return show_official(w, true);
    case Window::SelectedOwnCriminal: return show_own_criminal(w);
    case Window::SelectedPublicBuilding: return show_public_building(w);
    case Window::SelectedOwnGuard: return show_own_guard(w);
    case Window::SelectedRivalBranch: return show_rival_branch(w);
    case Window::WarehouseStock: return show_stock(w);
    case Window::SelectedRivalEmployee: return show_rival_employee(w, true);
    case Window::Pests: return show_pests(w);
    case Window::RivalPosterAdvertising: return show_rival_poster(w);
    case Window::SelectedBranch: return show_branch(w);
    case Window::PoliceStation: return show_police_station(w);
    case Window::SelectedEmployee: return fill_branch_staff(w, true, true);
    case Window::ComputerPlayerStatus: return fill_player_status(w);
    case Window::TownScreen: return open_town_screen(w);
    case Window::RivalScreen: return open_rival_screen(w);
    case Window::BranchScreen: return fill_restaurant_window(w);
    case Window::PizzaEditor: return fill_pizza_editor(w);
    case Window::StatisticsScreen: return open_statistics_screen(w);
    case Window::HeadquartersScreen: return open_options_screen(w);
    case Window::ResultPoints: return fill_result_points(w);
    case Window::ResultCurves: return fill_result_curves(w);
    case Window::MissionFailed: return play_defeat(address_of(&w));
    case Window::MissionBriefing: return fill_briefing(w);
    case Window::LoadGameScreen: return fill_load_game_screen(w);
    case Window::StartLoadGame: return fill_start_load_game(w);
    case Window::FreeGame: return fill_free_game(w);
    case Window::StartOptions: return fill_start_options(w);
    case Window::CharacterSelection: return fill_character(w);
    case Window::SelectedOven: return show_oven(w);
    default: return;                                        // nothing to fill, as in the options of the pictures and of the game
    }
}
void mark_tab(int32_t view, gui::Window& tabs) {
    switch (view) {
    case Game::CityView: return mark_town_tabs(tabs);
    case Game::HeadquartersView: return mark_headquarters_tabs(tabs);
    case Game::OfficeView: return mark_administration_tabs(tabs);
    case Game::RestaurantView: return mark_restaurant_tabs(tabs);
    case Game::PizzaView: return mark_recipe_tabs(tabs);
    case Game::StatisticsView: return mark_statistics_tabs(tabs);
    case Game::SystemView: return mark_option_tabs(tabs);
    default: return;
    }
}
} // namespace pc2::sim
