#include "port/windows.h"
#include <algorithm>
#include <array>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include "game/internal.h"
#include "port/internal.h"
#include "port/port.h"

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
};
static_assert(std::size(kFunctions) == sim::kWindows);

// Methods of the menu system and of a window in the original.
constexpr addr kOpen = 0x523bb0, kOpenWholeScreen = 0x523c90, kFind = 0x528040;
constexpr addr kPicture = 0x531850, kText = 0x52f850, kTextColour = 0x52f910, kTextFormat = 0x52f9d0, kButton = 0x52f5b0, kSlider = 0x52fc00,
               kSliderColours = 0x52fcc0, kTextButton = 0x52f690, kTextButtonColours = 0x52f750, kTextButtonFormat = 0x52f7a0, kCanvas = 0x531c60,
               kFilm = 0x531a50, kInput = 0x52fa40;
constexpr addr kInputColours[] = {0x52fb40, 0x52fb60, 0x52fb80, 0x52fba0};
constexpr addr kPhrases = 0x580ad4;
// The texts of the placeholders, in the user's program.
constexpr addr kPlaceholders[] = {
    0x563e7c, 0x564150, 0x5640e4, 0x5640d8, 0x5641c4, 0x5641a8, 0x564294, 0x564284, 0x564468, 0x564460, 0x564454, 0x56452c,
    0x5644d4, 0x564640, 0x564624, 0x5646b0, 0x564698, 0x56479c, 0x564900, 0x564a04, 0x5649f4, 0x5649ec, 0x5649e4, 0x564ad8,
    0x564ac4, 0x564ab8, 0x564be4, 0x564bdc, 0x564d38, 0x564d60, 0x56507c, 0x565068, 0x565034, 0x56510c, 0x565138, 0x565244,
    0x5651c4, 0x565290, 0x5654e4, 0x5655bc, 0x5655a4, 0x565574, 0x56554c, 0x565534, 0x565798, 0x565890, 0x565880, 0x565870,
    0x565a98, 0x565a88, 0x565a7c, 0x565cec, 0x565cd0, 0x565cb4, 0x565c98, 0x565c8c, 0x565c7c, 0x565c68, 0x565c58, 0x565c48,
    0x565c34, 0x565c24, 0x565c0c, 0x565bf4, 0x565bdc, 0x565bc4, 0x565bac, 0x565b94, 0x565b84, 0x565b64, 0x565e34, 0x565e28,
    0x565e20, 0x565e18, 0x565e04, 0x565df8, 0x565df0, 0x565de4, 0x565dd0, 0x565dc8, 0x565dbc, 0x565db4, 0x565dac, 0x565da4,
    0x565e84, 0x5660d4, 0x5660cc, 0x5660c4, 0x5660b8, 0x5660b0, 0x5660a4, 0x56609c, 0x566090, 0x566084, 0x566070, 0x566060,
    0x566054, 0x56604c, 0x566040, 0x566030, 0x5660f4, 0x5661f0, 0x5661d0, 0x5661c4, 0x5661b8, 0x566258, 0x566238, 0x56636c,
    0x566364, 0x56635c, 0x566340, 0x5663fc, 0x56644c, 0x56643c, 0x566428, 0x5664b8, 0x56650c, 0x5664fc, 0x566538, 0x5665e0,
    0x5665c8, 0x56661c, 0x566600, 0x566640, 0x5666ac, 0x5666d8, 0x566728, 0x56670c, 0x56674c, 0x566814, 0x5667f0, 0x566844,
    0x566880, 0x566868, 0x5668f8, 0x566958, 0x566940, 0x5669a4, 0x566a10, 0x566a00, 0x5669f0, 0x566aa4, 0x566a90, 0x566a78,
    0x566a64, 0x566a5c, 0x566a48, 0x566a34, 0x566b1c, 0x566af0, 0x566b74, 0x566b44, 0x566bf8, 0x566d10, 0x566d08, 0x566cfc,
    0x566cf0, 0x566ce0, 0x566cd8, 0x566ccc, 0x566cbc, 0x566cac, 0x566ca4, 0x566c98, 0x566d70, 0x566da8, 0x566d94, 0x566e24,
    0x566df8, 0x566e48, 0x566ea8, 0x566ea0, 0x566e88, 0x566fe4, 0x566f64, 0x566ef8, 0x566edc, 0x567104, 0x56712c, 0x567220,
    0x567178, 0x5672b8, 0x567364, 0x567358, 0x567350, 0x567344, 0x567334, 0x567328, 0x56731c, 0x5673e8, 0x5673d8, 0x5673c8,
    0x56744c, 0x567544};
static_assert(std::size(kPlaceholders) == sim::kPlaceholders);
constexpr const char* kFonts[] = {"VERDANA7.fnt", "VERDANA8.fnt", "VERDANA10.fnt", "VEDANA11.fnt", "VEDANA12.fnt", "VERDANA14.fnt", "VERDANA16.fnt",
                                  "TIMES14.fnt", "TIMESFONT.fnt"};

// Original code can only read game memory, so prepare_windows() copies every text and colour range used by a layout there, once. Read-only afterwards.
std::map<std::string, addr, std::less<>>& g_texts = *new std::map<std::string, addr, std::less<>>; // guest threads outlive main()
std::map<std::array<sim::Colour, 3>, addr>& g_colours = *new std::map<std::array<sim::Colour, 3>, addr>;
addr shared(std::string_view text) { return g_texts.find(text)->second; }
addr shared(const sim::Words& w) {
    switch (w.kind) {
    case sim::Words::Kind::Fixed: break;
    case sim::Words::Kind::Phrase: return ref<addr>(ref<addr>(kPhrases) + uint32_t(w.number) * 4);
    case sim::Words::Kind::Placeholder: return kPlaceholders[w.number];
    }
    return shared(std::string_view(w.fixed));
}
addr font(sim::Font f) { return shared(std::string_view(kFonts[size_t(f)])); }
uint32_t u(int v) { return uint32_t(v); }

struct Toolkit final : sim::WindowToolkit {
    addr window = 0;
    uint32_t open(Window w, const sim::Layout& l) override {
        const addr menu = ref<addr>(game::kMenu), handler = kFunctions[size_t(w)].handler, background = shared(std::string_view(l.background));
        return l.x == sim::kWholeScreen ? thiscall(kOpenWholeScreen, menu, {background, handler}) : thiscall(kOpen, menu, {u(l.x), u(l.y), background, handler});
    }
    bool select(uint32_t number) override { return (window = thiscall(kFind, ref<addr>(game::kMenu), {number, 0})) != 0; }
    void add(const sim::Picture& p) override { thiscall(kPicture, window, {u(p.id), u(p.x), u(p.y), shared(std::string_view(p.file))}); }
    bool add(const sim::Text& t) override { return thiscall(kText, window, {u(t.id), u(t.x), u(t.y), font(t.font), shared(t.words)}); }
    void format(const sim::Text& t) override {
        thiscall(kTextColour, window, {u(t.id), t.colour});
        thiscall(kTextFormat, window, {u(t.id), uint32_t(t.align), u(t.width), u(t.height), u(t.overflow)});
    }
    void add(const sim::Button& b) override { thiscall(kButton, window, {u(b.id), u(b.x), u(b.y), shared(std::string_view(b.file)), b.has_fourth_picture, 0}); }
    bool add(const sim::TextButton& b) override {
        return thiscall(kTextButton, window, {u(b.id), u(b.x), u(b.y), font(b.font), shared(b.words), 0, shared(std::string_view(b.file))});
    }
    void format(const sim::TextButton& b) override {
        thiscall(kTextButtonColours, window, {u(b.id), b.colour, 0, 0});
        thiscall(kTextButtonFormat, window, {u(b.id), uint32_t(b.align), u(b.width), 0, 0, u(b.text_y)});
    }
    bool add(const sim::Slider& s) override {
        return thiscall(kSlider, window, {u(s.id), u(s.x), u(s.y), u(s.length), shared(std::string_view(s.file)), u(s.style), s.vertical});
    }
    void format(const sim::Slider& s) override {
        thiscall(kSliderColours, window, {u(s.id), g_colours.find(s.colours)->second});
    }
    void add(const sim::Canvas& c) override { thiscall(kCanvas, window, {u(c.id), u(c.x), u(c.y), u(c.width), u(c.height), 16}); }
    void add(const sim::Film& f) override { thiscall(kFilm, window, {u(f.id), u(f.x), u(f.y), shared(std::string_view(f.file))}); }
    bool add(const sim::Input& i) override { return thiscall(kInput, window, {u(i.id), u(i.x), u(i.y), font(i.font), shared(i.words), u(i.width)}); }
    void format(const sim::Input& i) override { for (size_t n = 0; n < 4; ++n) thiscall(kInputColours[n], window, {u(i.id), i.colours[n]}); }
};
// Runs through a layout only to learn its texts.
struct TextCollector final : sim::WindowToolkit {
    static void take(const char* text) { if (text && !g_texts.contains(std::string_view(text))) g_texts.emplace(text, guest::strdup(text)); }
    uint32_t open(Window, const sim::Layout& l) override { take(l.background); return 0; }
    bool select(uint32_t) override { return true; }
    void add(const sim::Picture& p) override { take(p.file); }
    bool add(const sim::Text& t) override { take(t.words.fixed); return false; }
    void format(const sim::Text&) override {}
    void add(const sim::Button& b) override { take(b.file); }
    bool add(const sim::TextButton& b) override { take(b.words.fixed); take(b.file); return false; }
    void format(const sim::TextButton&) override {}
    bool add(const sim::Slider& s) override {
        take(s.file);
        if (!g_colours.contains(s.colours)) std::ranges::copy(s.colours, ptr<sim::Colour>(g_colours[s.colours] = alloc(sizeof s.colours)));
        return false;
    }
    void format(const sim::Slider&) override {}
    void add(const sim::Canvas&) override {}
    void add(const sim::Film& f) override { take(f.file); }
    bool add(const sim::Input& i) override { take(i.words.fixed); return false; }
    void format(const sim::Input&) override {}
};
template <size_t I> void build(Call& c) { c.r.eax = build_window(kFunctions[I].window, ref<uint32_t>(c.args[0])); }
} // namespace

std::span<const WindowFunction> window_functions() { return kFunctions; }
void prepare_windows() {
    if (!g_texts.empty()) return;
    for (const char* f : kFonts) TextCollector::take(f);
    TextCollector collector;
    uint32_t number;
    for (const WindowFunction& f : kFunctions) sim::build(f.window, collector, number);
}
addr build_window(Window w, uint32_t& number) {
    Toolkit toolkit;
    return sim::build(w, toolkit, number) ? toolkit.window : 0;
}
void install_windows() {
    prepare_windows();
    // The compiler scheduled the first two instructions either way: make room on the stack, load the menu system.
    constexpr std::array<uint8_t, 5> kRoomFirst{0x83, 0xec, 0x10, 0x8b, 0x0d}, kMenuFirst{0x8b, 0x0d, 0xe0, 0xc5, 0x57};
    const auto install = [&](addr builder, Handler handler) { replace(builder, "build window", ref<uint8_t>(builder) == kRoomFirst[0] ? kRoomFirst : kMenuFirst, handler, 0); };
    [&]<size_t... I>(std::index_sequence<I...>) { (install(kFunctions[I].builder, build<I>), ...); }(std::make_index_sequence<std::size(kFunctions)>{});
}
} // namespace pc2::port
