// Opens windows from their tables, and says which function belongs to which window.
#include "port/windows.h"
#include <algorithm>
#include <array>
#include <utility>
#include "game/internal.h"
#include "port/internal.h"
#include "port/port.h"
#include "port/program_content.h"
#include "sim/city.h"
#include "sim/game.h"
#include "sim/gui_menu.h"
#include "sim/gui_window.h"
#include "sim/texts.h"

namespace pc2::port {
using namespace guest;
using sim::Window;
namespace {
constexpr WindowFunction kFunctions[] = {
    {Window::BranchTabs, 0x40bb00, 0x4d0f00},
    {Window::BranchExpansion, 0x40bc50, 0x48f8b0},
    {Window::BranchBalance, 0x40cee0, 0x48ffd0},
    {Window::BranchFurnishing, 0x40daa0, 0x490e90},
    {Window::BranchInformation, 0x40f1d0, 0x491ef0},
    {Window::BranchDecorator, 0x410740, 0x492480},
    {Window::BranchManager, 0x411b90, 0x492d90},
    {Window::BranchStaff, 0x4132a0, 0x4936a0},
    {Window::HireStaff, 0x415620, 0x495560},
    {Window::BranchMenu, 0x417590, 0x496be0},
    {Window::BranchAdvertising, 0x418d60, 0x497410},
    {Window::BranchScreen, 0x41a2b0, 0x48eaf0},
    {Window::RecipeTabs, 0x41a6d0, 0x4d14d0},
    {Window::RecipeBook, 0x41a800, 0x498f40},
    {Window::CreateRecipe, 0x41c000, 0x49a1c0},
    {Window::AutomaticRecipes, 0x41d610, 0x49b0b0},
    {Window::MenuCard, 0x41ed20, 0x49c670},
    {Window::ContestTask, 0x420490, 0x49d190},
    {Window::CreateContestRecipe, 0x421380, 0x49dc60},
    {Window::RecipeIngredients, 0x422900, 0x49e6d0},
    {Window::ContestIngredients, 0x4240a0, 0x49ef10},
    {Window::PizzaEditor, 0x4258c0, 0x49fbf0},
    {Window::OptionTabs, 0x425e70, 0x4d19d0},
    {Window::GraphicOptions, 0x425f30, 0x4a0840},
    {Window::LoadGame, 0x426200, 0x4a0da0},
    {Window::SoundOptions, 0x426840, 0x4a1250},
    {Window::SaveGame, 0x426c30, 0x4a1c50},
    {Window::GameOptions, 0x427270, 0x4a22b0},
    {Window::HeadquartersTabs, 0x427930, 0x4d06c0},
    {Window::TownTabs, 0x427a80, 0x4d02e0},
    {Window::HeadquartersExpansion, 0x427bb0, 0x4a3060},
    {Window::Syndicate, 0x4281e0, 0x4a3720},
    {Window::HeadquartersInformation, 0x429290, 0x4a41e0},
    {Window::HeadquartersGuards, 0x429fb0, 0x4a4b60},
    {Window::ConstructBuilding, 0x42ad30, 0x4a54c0},
    {Window::TownBalance, 0x42b220, 0x4a6620},
    {Window::TownCharacters, 0x42bde0, 0x4a6bd0},
    {Window::TownInformation, 0x42caa0, 0x4a6f50},
    {Window::RentBuilding, 0x42d560, 0x4a7510},
    {Window::TownAims, 0x42d990, 0x4a7f80},
    {Window::TownAdvertising, 0x42ddf0, 0x4a8470},
    {Window::TownAdministration, 0x42f340, 0x4aa540},
    {Window::TownPolice, 0x42fe10, 0x4aa6a0},
    {Window::AdministrationTabs, 0x430950, 0x4d0ab0},
    {Window::TownScreen, 0x430a80, 0x4a9690},
    {Window::StatisticsTabs, 0x430ed0, 0x4d1830},
    {Window::StatisticsBalance, 0x430fd0, 0x4abba0},
    {Window::StatisticsBranches, 0x433790, 0x4adc80},
    {Window::GlossaryBuildings, 0x43aca0, 0x4aeb30},
    {Window::GlossaryHouses, 0x43b940, 0x4af0c0},
    {Window::GlossaryIcons, 0x43c7e0, 0x4af470},
    {Window::GlossaryPersons, 0x43cee0, 0x4afe70},
    {Window::StatisticsCompanies, 0x43e430, 0x4b0920},
    {Window::StatisticsStaff, 0x43edb0, 0x4b2850},
    {Window::StatisticsRecipes, 0x442870, 0x4b4c10},
    {Window::StatisticsScreen, 0x443520, 0x4b5410},
    {Window::RivalTabs, 0x443980, 0x4d12c0},
    {Window::RivalAnnoyances, 0x443ab0, 0x4b6400},
    {Window::RivalAttacks, 0x444ee0, 0x4b7b10},
    {Window::RivalFurnishing, 0x445c80, 0x4b83a0},
    {Window::RivalInformation, 0x447310, 0x4b87a0},
    {Window::RivalManager, 0x448650, 0x4b89c0},
    {Window::RivalStaff, 0x449a80, 0x4b8fe0},
    {Window::RivalMenu, 0x44b5a0, 0x4b9b40},
    {Window::RivalContest, 0x44cc90, 0x4b9ea0},
    {Window::RivalScreen, 0x44d4a0, 0x4ba580},
    {Window::CivilServant, 0x44d8c0, 0x4bb0c0},
    {Window::Mayor, 0x44e390, 0x4bb4e0},
    {Window::SelectedRivalBranch, 0x44ee20, 0x4bb660},
    {Window::SelectedCriminal, 0x4501c0, 0x4bbdb0},
    {Window::SelectedBranch, 0x4508a0, 0x4bc190},
    {Window::SelectedRivalEmployee, 0x451dd0, 0x4bc860},
    {Window::SelectedJobSeekingGuard, 0x453760, 0x4bd4d0},
    {Window::SelectedRivalHeadquarters, 0x453ec0, 0x4bde20},
    {Window::SelectedRivalWarehouse, 0x454ee0, 0x4be530},
    {Window::SelectedRivalGuard, 0x4556f0, 0x4be980},
    {Window::SelectedOwnCriminal, 0x455be0, 0x4bf000},
    {Window::AssignCriminals, 0x456450, 0x4bf0f0},
    {Window::SelectedPublicBuilding, 0x456f70, 0x4bf6a0},
    {Window::HireCriminals, 0x458140, 0x4bfda0},
    {Window::UnderConstruction, 0x458f50, 0x4c0750},
    {Window::WarehouseStock, 0x459300, 0x4c0b80},
    {Window::WarehouseInformation, 0x45aad0, 0x4c1060},
    {Window::WarehouseExpansion, 0x45c150, 0x4c1830},
    {Window::WarehouseDeliveries, 0x45d3e0, 0x4c20c0},
    {Window::WarehouseSupplier, 0x45ebd0, 0x4c29b0},
    {Window::SelectedFurniture, 0x4602d0, 0x4c3110},
    {Window::SelectedOven, 0x461b20, 0x4c36f0},
    {Window::SelectedEmployee, 0x4632c0, 0x4c39d0},
    {Window::PosterAdvertising, 0x465600, 0x4c3c90},
    {Window::RivalPosterAdvertising, 0x466b10, 0x4c4ad0},
    {Window::PoliceStation, 0x468090, 0x4c4eb0},
    {Window::Stadium, 0x468bd0, 0x4c5230},
    {Window::Pests, 0x469e30, 0x4c5340},
    {Window::SelectedOwnGuard, 0x46a390, 0x4c5720},
    {Window::SelectedGuest, 0x46ac80, 0x4c5e00},
    {Window::ComputerPlayerStatus, 0x46bfa0, 0x4c6000},
    {Window::MissionNotFulfilled, 0x46c570, 0x4c6390},
    {Window::ConfirmEndGame, 0x46c690, 0x4c6420},
    {Window::Request, 0x46c820, 0x4c6640},
    {Window::HelpTopic, 0x46cad0, 0x4c6730},
    {Window::ChooseFromList, 0x46cc70, 0x4c67f0},
    {Window::MissionText, 0x46d290, 0x4c6ab0},
    {Window::MissionOffer, 0x46d400, 0x4c6cf0},
    {Window::Message, 0x46d7d0, 0x4c6dd0},
    {Window::ChooseTown, 0x46d910, 0x4c6e10},
    {Window::PleaseWait, 0x474b90, 0x48e0a0},
    {Window::PleaseWaitWithProgress, 0x474c70, 0x4cda70},
    {Window::CharacterSelection, 0x46dbd0, 0x4c75a0},
    {Window::StartOptions, 0x46e960, 0x4c7f30},
    {Window::ResultCurves, 0x46ee80, 0x4c8ab0},
    {Window::ResultPoints, 0x46f9c0, 0x4cad80},
    {Window::FreeGame, 0x472da0, 0x4cc640},
    {Window::StartLoadGame, 0x4750b0, 0x4ce090},
    {Window::LoadGameScreen, 0x4756e0, 0x4ce610},
    {Window::MissionFailed, 0x475f90, 0x4ce770},
    {Window::MissionGoals, 0x476100, 0x4ce810},
    {Window::HeadquartersScreen, 0x4275a0, 0x4a2670},
    {Window::MissionBriefing, 0x474df0, 0x4cdcb0},
    {Window::StartScreen, 0x476920, 0x4ceb80},
};
static_assert(std::size(kFunctions) == sim::kWindows);

constexpr const char* kFonts[] = {"VERDANA7.fnt", "VERDANA8.fnt", "VERDANA10.fnt", "VEDANA11.fnt", "VEDANA12.fnt", "VERDANA14.fnt", "VERDANA16.fnt",
                                  "TIMES14.fnt", "TIMESFONT.fnt"};

const char* words(const sim::windows::Words& w) {
    switch (w.kind) {
    case sim::windows::Words::Kind::Fixed: break;
    case sim::windows::Words::Kind::Phrase: return sim::texts()[w.number];
    case sim::windows::Words::Kind::Placeholder: return placeholder(size_t(w.number));
    }
    return w.fixed;
}
const char* font(sim::windows::Font f) { return kFonts[size_t(f)]; }
uint32_t u(int v) { return uint32_t(v); }

struct Toolkit final : sim::WindowToolkit {
    sim::gui::Window* window = nullptr;
    static sim::gui::MenuSystem& menu() { return ref<sim::gui::MenuSystem>(ref<addr>(game::kMenu)); }
    uint32_t open(Window w, const sim::windows::Layout& l) override {
        const addr handler = kFunctions[size_t(w)].handler, background = sim::gui::ports().share_text(l.background);
        // By address: the wide screen moves windows when they are created. See src/game/widescreen.cpp.
        constexpr addr kOpen = 0x523bb0, kOpenWholeScreen = 0x523c90;
        return l.x == sim::windows::kWholeScreen ? thiscall(kOpenWholeScreen, to_guest(&menu()), {background, handler})
            : thiscall(kOpen, to_guest(&menu()), {u(l.x), u(l.y), background, handler});
    }
    bool select(uint32_t number) override { return (window = menu().find(int32_t(number))) != nullptr; }
    void add(const sim::windows::Picture& p) override { window->add_picture(p.id, p.x, p.y, p.file); }
    bool add(const sim::windows::Text& t) override { return window->add_text(t.id, t.x, t.y, font(t.font), words(t.words)); }
    void format(const sim::windows::Text& t) override {
        window->tell(t.id, Kind::Text, Message::SetColour, int32_t(t.colour));
        set_format(t.id, Kind::Text, {int16_t(t.width), int16_t(t.height), 0, 0, int32_t(t.align), int32_t(t.overflow)});
    }
    void add(const sim::windows::Button& b) override { window->add_button(b.id, b.x, b.y, b.file, b.has_fourth_picture, false); }
    bool add(const sim::windows::TextButton& b) override { return window->add_text_button(b.id, b.x, b.y, font(b.font), words(b.words), false, b.file); }
    void format(const sim::windows::TextButton& b) override {
        window->tell(b.id, Kind::TextButton, Message::SetColour, int32_t(b.colour));
        window->tell(b.id, Kind::TextButton, Message::SetHoverColour, 0);
        window->tell(b.id, Kind::TextButton, Message::SetActiveColour, int32_t(b.active_colour));
        set_format(b.id, Kind::TextButton, {int16_t(b.width), 0, 0, int16_t(b.text_y), int32_t(b.align), 0});
    }
    bool add(const sim::windows::Slider& s) override { return window->add_slider(s.id, s.x, s.y, s.length, s.file, s.style, s.vertical); }
    void format(const sim::windows::Slider& s) override { window->tell(s.id, Kind::Slider, Message::SetColours, 0, sim::gui::ports().share(s.colours)); }
    void add(const sim::windows::Canvas& c) override { window->add_canvas(c.id, c.x, c.y, c.width, c.height); }
    void add(const sim::windows::Film& f) override { window->add_animation(f.id, f.x, f.y, f.file); }
    bool add(const sim::windows::Input& i) override { return window->add_input(i.id, i.x, i.y, font(i.font), words(i.words), i.width); }
    void format(const sim::windows::Input& i) override {
        constexpr Message kColours[] = {Message::SetColour, Message::SetActiveColour, Message::SetHoverColour, Message::SetCursorColour};
        for (size_t n = 0; n < 4; ++n) window->tell(i.id, Kind::Input, kColours[n], int32_t(i.colours[n]));
    }
private:
    using Kind = sim::gui::Kind;
    using Message = sim::gui::Message;
    void set_format(int id, Kind k, const sim::gui::Format& f) { window->tell(id, k, Message::SetFormat, 0, sim::gui::ports().share(f)); }
};
// The town whose pictures a window shows.
const char* town_of(Window w) {
    if (w == Window::HeadquartersScreen) return sim::game().played_city().short_name();
    if (w != Window::MissionBriefing) return "";
    constexpr addr kTowns = 0x57c590, kMission = 0x57bb40;      // of the missions of a campaign
    const char* const town = ref<sim::List>(kTowns).at<char>(ref<int32_t>(kMission));
    return town ? town : "LON";
}
template <size_t I> void build(Call& c) { c.r.eax = build_window(kFunctions[I].window, ref<uint32_t>(c.args[0])); }
} // namespace

std::span<const WindowFunction> window_functions() { return kFunctions; }
addr build_window(Window w, uint32_t& number) {
    Toolkit toolkit;
    return sim::build(w, toolkit, number, town_of(w)) ? to_guest(toolkit.window) : 0;
}
void install_windows() {
    // The compiler scheduled the first instructions in three ways: make room on the stack, load the menu system, load the number of the mission.
    constexpr std::array<uint8_t, 5> kBeginnings[] = {{0x83, 0xec, 0x10, 0x8b, 0x0d}, {0x8b, 0x0d, 0xe0, 0xc5, 0x57}, {0xa1, 0x40, 0xbb, 0x57, 0x00}};
    const auto install = [&](addr builder, Handler handler) {
        const auto* const b = std::ranges::find(kBeginnings, has_program() ? ref<uint8_t>(builder) : 0, [](const auto& bytes) { return bytes[0]; });
        replace(builder, "build window", b == std::end(kBeginnings) ? kBeginnings[0] : *b, handler, 0);
    };
    [&]<size_t... I>(std::index_sequence<I...>) { (install(kFunctions[I].builder, build<I>), ...); }(std::make_index_sequence<std::size(kFunctions)>{});
}
} // namespace pc2::port
