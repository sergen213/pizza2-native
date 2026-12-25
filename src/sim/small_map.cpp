// The small map of the city, a window that the player can open: symbols on its buildings.
#include <string>
#include "sim/animation.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/gui_menu.h"
#include "sim/gui_window.h"
#include "sim/restaurant.h"
#include "sim/rounding.h"
#include "sim/texts.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
constexpr int32_t kSize = 128;                          // of the map, in both directions
constexpr int32_t kHalfSymbol = 7;
constexpr int32_t kNoSymbol = -1;
constexpr int32_t kBuildingWord = 618;                  // phrase

gui::Window* small_map() { return window_ports().menu().find(game().small_map_number()); }
// A frame of Game::building_symbols(): for every kind of business one in each colour of a company.
int32_t symbol_of(BuildingType type, int32_t colour) {
    constexpr int32_t kWarehouses = 8, kHeadquarters = 16, kJail = 24, kAdministration = 25, kPolice = 26;
    switch (type) {
    case BuildingType::Restaurant: return colour;
    case BuildingType::Warehouse: return kWarehouses + colour;
    case BuildingType::Headquarters: return kHeadquarters + colour;
    case BuildingType::Jail: return kJail;
    case BuildingType::Administration: return kAdministration;
    case BuildingType::Police: return kPolice;
    default: return kNoSymbol;
    }
}
std::string name_of(Building& b, Company* owner) {
    switch (b.type()) {
    case BuildingType::Restaurant: {
        Restaurant* const r = owner->restaurants().at<Restaurant>(b.premises());
        return r ? r->name() : "Error";
    }
    case BuildingType::BuildingSite: return std::string(phrases::kBuildings[int32_t(b.next_type())]) + " (" + texts()[kBuildingWord] + ")";
    default: return phrases::kBuildings[int32_t(b.type())];
    }
}
} // namespace

void Building::show_on_small_map() {
    gui::Window* const window = small_map();
    if (!window) return;
    Company* const owner = game().company_or_none(company());
    const int32_t colour = owner ? owner->colour_index() : 0;
    // The symbol has the number of the door. A building without an address has none.
    const BuildingType shown = door() == -1 ? BuildingType::Any : type() == BuildingType::BuildingSite ? next_type() : type();
    const int32_t symbol = symbol_of(shown, colour);
    if (window->find(door())) window->remove(door());
    if (symbol == kNoSymbol) return;

    const Rect part = home()->map()->visible_part();
    const auto place = [](int32_t at, int32_t first, int32_t last) { return truncate((at - first) * (double(kSize) / (last - first)) - kHalfSymbol); };
    AnimationSet& symbols = *game().building_symbols();
    if (!window->add_animation(door(), place(x(), part.left, part.right), place(y(), part.top, part.bottom), symbols)) return;
    const uint32_t number = gui::ports().share(int32_t{});  // of the animation in symbols
    window->tell(door(), gui::Kind::Picture, gui::Message::GetContent, 0, number);
    window->set_feels_mouse(door(), 1);
    symbols.set_frame(*from_address<int32_t>(number), symbol);
    window->set_hint(door(), name_of(*this, owner).c_str());
}
void Building::remove_from_small_map() {
    gui::Window* const window = small_map();
    if (window && window->find(door())) window->remove(door());
}
} // namespace pc2::sim
