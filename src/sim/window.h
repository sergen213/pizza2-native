#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <variant>

namespace pc2::sim {
// The windows and panels of the game as data. A window is a background picture with elements on it, placed in pixels from its top left
// corner. Elements have a number, by which the code of the window finds them. File names are those of the game's archives.
using Colour = uint32_t;                        // 0xbbggrr
constexpr Colour kBlack = 0;
constexpr int kPlaceholders = 196;              // see placeholder()

namespace windows {
enum class Font : uint8_t { Verdana7, Verdana8, Verdana10, Verdana11, Verdana12, Verdana14, Verdana16, Times14, Times };
enum class Align : uint8_t { Left, Right, Centre };

// A phrase of the game's language file, a fixed text of digits and signs, or a placeholder: a text that the original's authors left in
// the layout and that the window's code replaces before it is seen. Placeholders have only a number here, because their
// words belong to the original.
struct Words {
    enum class Kind : uint8_t { Fixed, Phrase, Placeholder } kind = Kind::Fixed;
    int number = 0;
    const char* fixed = nullptr;
    constexpr Words(const char* text) : fixed(text) {}
    constexpr Words(Kind k, int n) : kind(k), number(n) {}
};
constexpr Words phrase(int number) { return {Words::Kind::Phrase, number}; }
constexpr Words placeholder(int number) { return {Words::Kind::Placeholder, number}; }
// A * in a file name stands for the short name of a town: some pictures exist for each of them.

struct Picture { int id, x, y; const char* file; };
// count pictures in a row. The #s of the file name stand for a number that begins with first. step says what changes from one to
// the next; by default they lie on top of each other, and the window's code shows one of them.
struct Frames { int id, x, y; const char* file; int first, count; struct { int id = 1, x = 0, y = 0, number = 1; } step{}; };
struct Text {
    int id, x, y; Font font; Words words; Colour colour; Align align;
    int width, height = 0;                      // 0: as large as the text; height -1 is passed on as the original does
    int overflow = 0;                           // 2 to 4; how a text that is too long for a given height is treated
};
struct Button { int id, x, y; const char* file; bool has_fourth_picture = true; }; // three or four pictures: up, down, ...
struct TextButton { int id, x, y; Font font; Words words; const char* file; Colour colour; Align align; int width, text_y = 0; Colour active_colour = kBlack; };
struct Slider { int id, x, y, length; const char* file; std::array<Colour, 3> colours; int style = 0; bool vertical = false; }; // colours along the track
struct Canvas { int id, x, y, width, height; }; // drawn by the window's code
struct Film { int id, x, y; const char* file; };
struct Input { int id, x, y; Font font; Words words; int width; Colour colours[4]; };
using Element = std::variant<Picture, Frames, Text, Button, TextButton, Slider, Canvas, Film, Input>;

constexpr int kWholeScreen = -1;                // as x: the background replaces the whole screen
struct Layout { int x, y; const char* background; std::span<const Element> elements; };
} // namespace windows

enum class Window : uint8_t {
    BranchTabs, BranchExpansion, BranchBalance, BranchFurnishing, BranchInformation, BranchDecorator, BranchManager,
    BranchStaff, HireStaff, BranchMenu, BranchAdvertising, BranchScreen,
    RecipeTabs, RecipeBook, CreateRecipe, AutomaticRecipes, MenuCard, ContestTask, CreateContestRecipe,
    RecipeIngredients, ContestIngredients, PizzaEditor,
    OptionTabs, GraphicOptions, LoadGame, SoundOptions, SaveGame, GameOptions,
    HeadquartersTabs, TownTabs, HeadquartersExpansion, Syndicate, HeadquartersInformation, HeadquartersGuards,
    ConstructBuilding, TownBalance, TownCharacters, TownInformation, RentBuilding, TownAims, TownAdvertising,
    TownAdministration, TownPolice, AdministrationTabs, TownScreen,
    StatisticsTabs, StatisticsBalance, StatisticsBranches, GlossaryBuildings, GlossaryHouses, GlossaryIcons,
    GlossaryPersons, StatisticsCompanies, StatisticsStaff, StatisticsRecipes, StatisticsScreen,
    RivalTabs, RivalAnnoyances, RivalAttacks, RivalFurnishing, RivalInformation, RivalManager, RivalStaff, RivalMenu,
    RivalContest, RivalScreen,
    CivilServant, Mayor, SelectedRivalBranch, SelectedCriminal, SelectedBranch, SelectedRivalEmployee,
    SelectedJobSeekingGuard, SelectedRivalHeadquarters, SelectedRivalWarehouse, SelectedRivalGuard, SelectedOwnCriminal,
    AssignCriminals, SelectedPublicBuilding, HireCriminals, UnderConstruction, WarehouseStock, WarehouseInformation,
    WarehouseExpansion, WarehouseDeliveries, WarehouseSupplier, SelectedFurniture, SelectedOven, SelectedEmployee,
    PosterAdvertising, RivalPosterAdvertising, PoliceStation, Stadium, Pests, SelectedOwnGuard, SelectedGuest,
    ComputerPlayerStatus, MissionNotFulfilled, ConfirmEndGame, Request, HelpTopic, ChooseFromList, MissionText,
    MissionOffer, Message, ChooseTown, PleaseWait, PleaseWaitWithProgress,
    CharacterSelection, StartOptions, ResultCurves, ResultPoints, FreeGame, StartLoadGame, LoadGameScreen,
    MissionFailed, MissionGoals,
    HeadquartersScreen, MissionBriefing, StartScreen
};
constexpr int kWindows = 120;
const windows::Layout& layout_of(Window);

// The original's window system, until it is native.
class WindowToolkit {
public:
    virtual uint32_t open(Window, const windows::Layout&) = 0;           // its number; the window gets the handler that belongs to it
    virtual bool select(uint32_t number) = 0;                   // the following calls add to this window
    virtual void add(const windows::Picture&) = 0;
    virtual bool add(const windows::Text&) = 0;                          // false: could not be made
    virtual void format(const windows::Text&) = 0;
    virtual void add(const windows::Button&) = 0;
    virtual bool add(const windows::TextButton&) = 0;
    virtual void format(const windows::TextButton&) = 0;
    virtual bool add(const windows::Slider&) = 0;
    virtual void format(const windows::Slider&) = 0;
    virtual void add(const windows::Canvas&) = 0;
    virtual void add(const windows::Film&) = 0;
    virtual bool add(const windows::Input&) = 0;
    virtual void format(const windows::Input&) = 0;
protected:
    ~WindowToolkit() = default;
};
// Returns whether the window exists; number is set in any case. town: for the names of files that depend on it.
bool build(Window, WindowToolkit&, uint32_t& number, const char* town = "");
} // namespace pc2::sim
