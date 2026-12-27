// Pages of a restaurant of the user: its furniture, and the decorator who chooses everything.
#include <array>
#include <cstdio>
#include "sim/branch_views.h"
#include "sim/furniture.h"
#include "sim/game_queries.h"
#include "sim/gui_canvas.h"
#include "sim/gui_menu.h"
#include "sim/map.h"
#include "sim/rounding.h"
#include "sim/sound.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/view_tools.h"
#include "sim/window_events.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
constexpr int32_t kHelp = 8000;
constexpr int32_t kColours = 8;
constexpr int kFirstStyle = 451, kFirstOven = 455, kFirstColour = 458, kFirstMusic = 466;   // phrases

void show_colour(gui::Window& w, int32_t id, int32_t colour) {
    constexpr gui::Colour kShown[kColours] = {0xff0000, 0x0000ff, 0x00ffff, 0x00c800, 0xcd00cd, 0x004188, 0xffffff, 0x000000};
    auto& canvas = *gui::pointer<gui::Canvas>(w.tell(id, gui::Kind::Canvas, gui::Message::GetContent));
    canvas.clear();
    const auto size = canvas.size();
    canvas.fill(0, 0, size.width, size.height, kShown[colour]);
    canvas.redraw();
}
// One further in a row of so many, from the last one to the first.
void step(int32_t& value, int32_t by, int32_t count) {
    value += by;
    if (value < 0) value = count - 1;
    else if (value >= count) value = 0;
}
List* phrase_choices(int first, int32_t count, bool numbered) {
    List* const all = new_choices();
    for (int32_t i = 0; i < count; ++i) add_choice(*all, texts()[first + i], numbered ? uint32_t(i) : 0);
    return all;
}
void choose_colour(Game& g, int32_t now) {
    choose_from_list(g, kColourChosen, texts()[text_id::kDecorator], texts()[text_id::kChooseColour], phrase_choices(kFirstColour, kColours, false), now,
        nullptr);
}
} // namespace

// ---- furniture -----------------------------------------------------------------------------------------------------------
namespace {
namespace furnishing {
enum { kFirstTab = 1012, kLastTab = 1016, kLastColour = 1028, kNextColour, kLastMusic = 1052, kNextMusic = 1055, kMusic = 1233, kMood = 1369, kPrompt = 1378,
       kOvens = 1414, kColour = 1415, kSwatch = 1417, kPieces = 1430, kName = 1442, kStyleName, kPrice, kPriceName, kPictures = 8025 };
constexpr int32_t kTabs[] = {1012, 1013, 1015, 1014, 1016, kOvens};     // by shelf
enum Shelf : int32_t { kChairs, kTables, kExtras, kCentrepieces, kRoom, kOvenShelf };
// Four styles below each other. Beside each other are three grades; on the shelf of the room these are the floor, the style of the walls and partitions.
enum Column : int32_t { kFloor, kWalls, kPartition, kColumns };
constexpr int32_t kNoButton = -1, kButtons = kStyles * kColumns;
constexpr int32_t kPicture[kStyles][kColumns] = {{8025, 8026, 8027}, {8028, 8029, 8030}, {8036, 8035, 8034}, {8031, 8032, 8033}};
constexpr int32_t kSilence = -1, kMusicPieces = 9, kPartitionKind = 6;

auto& state() { return branch_views().furnishing; }
// The kind of furniture on the shelf. Of the room only partitions are furniture.
int32_t kind_on_shelf() {
    if (state().shelf == kRoom) return kPartitionKind;
    return state().shelf == kOvenShelf ? int32_t(FurnitureKind::Oven) : state().shelf + 1;
}
void show_piece(gui::Window& w, int32_t id, int32_t kind, int32_t style, int32_t grade) {
    FurnitureType* const t = find_furniture_type(game(), kind, style, uint32_t(grade), nullptr);
    if (!t) return;
    char file[256];
    const int32_t colour = state().colour;
    if (kind == FurnitureType::kChair || kind == FurnitureType::kTable) {   // there is a picture of every colour that exists
        const bool exists = t->tiles(colour)[0] != t->tiles(0)[0];
        std::snprintf(file, sizeof file, "Moebel\\%s_%c.spr", t->picture(), exists ? char('A' + colour) : 'A');
    } else std::snprintf(file, sizeof file, "Moebel\\%s.spr", t->picture());
    w.set_picture(id, file);
}
void show_shelf(gui::Window& w) {
    if (state().shelf == kRoom) {
        constexpr const char* kStyleOfFile[kStyles] = {"EINF", "RUST", "MODE", "EDEL"};
        for (int32_t column = 0; column < kColumns; ++column) for (int32_t style = 0; style < kStyles; ++style) {
            char file[64];
            const char* const name = kStyleOfFile[style];
            if (column == kFloor) std::snprintf(file, sizeof file, "Moebel\\MENU_BODEN%s0%d.spr", name, state().colour + 1);
            else if (column == kWalls) std::snprintf(file, sizeof file, "Moebel\\MENU_WAND_%s.spr", name);
            else std::snprintf(file, sizeof file, "Moebel\\MENU_TRENNWAND_%s01.spr", name);
            w.set_picture(kPicture[style][column], file);
        }
    } else {
        for (int32_t style = 0; style < kStyles; ++style) for (int32_t grade = 0; grade < kColumns; ++grade)
            show_piece(w, kPicture[style][grade], kind_on_shelf(), style, grade);
    }
    for (int32_t i = 0; i < kButtons; ++i) w.press(kPieces + i, false);
}
void show_details(gui::Window& w, int32_t button) {
    if (button == kNoButton) {
        for (const int32_t id : {kName, kStyleName, kPriceName, kPrice}) w.set_text(id, texts()[text_id::kSpace]);
        return;
    }
    const int32_t style = button / kColumns, column = button % kColumns;
    const char* name = texts()[column == kFloor ? 5 : 6];
    double price;
    if (state().shelf == kRoom && column != kPartition) price = column == kFloor ? floor_price(style) : wall_price(style);
    else {
        FurnitureType* const t = find_furniture_type(game(), kind_on_shelf(), style, uint32_t(column), nullptr);
        if (!t) return;
        name = t->name();
        price = t->price(game().player(own_company(game()).player()).get());
    }
    w.set_text(kName, name);
    w.set_text(kPriceName, texts()[text_id::kPrice]);
    w.set_text(kStyleName, texts()[kFirstStyle + style]);
    print(w, kPrice, "%0.2f", halves_up(price));
}
void show_music(gui::Window& w) {
    const int32_t music = state().music;
    w.set_button_text(kMusic, texts()[music == kSilence ? text_id::kNoMusic : kFirstMusic + music]);
}
void play(gui::Window& w) {
    show_music(w);
    state().restaurant->music() = state().music;
    window_ports().sound().choose_music();
}
void show(gui::Window& w) {
    auto& s = state();
    s.restaurant = game().shown_restaurant();
    Restaurant& r = *s.restaurant;
    r.map()->mark_furniture(r);
    s.button = kNoButton;
    s.music = r.music();
    show_music(w);
    for (int32_t i = 0; i < kButtons; ++i) w.set_feels_mouse(kPictures + i, false);
    for (int32_t i = 0; i < kButtons; ++i) w.set_help(kPieces + i, true, nullptr);
    w.set_text(kPrompt, texts()[text_id::kSpace]);
    show_shelf(w);
    show_colour(w, kSwatch, s.colour);
    w.set_feels_mouse(kSwatch, false);
    show_details(w, kNoButton);
    show_moods(w, kMood, texts()[text_id::kFurnitureRating], [&](int32_t group) { return r.room_rating(group); });
}
void take_shelf(gui::Window& w, int32_t shelf) {
    stop_placing(game(), false);
    state().button = kNoButton;
    state().shelf = shelf;
    show_shelf(w);
    show_details(w, kNoButton);
}
void take_colour(gui::Window& w) {
    show_colour(w, kSwatch, state().colour);
    show_shelf(w);
    show_details(w, state().button);
    game().placed_variant() = state().colour;
}
void take_piece(gui::Window& w, int32_t button, bool down) {
    Game& g = game();
    if (!down) stop_placing(g, false);
    state().button = button = down ? button : kNoButton;
    show_details(w, button);
    const int32_t style = button / kColumns, column = button % kColumns;
    if (state().shelf == kRoom && (column == kFloor || column == kWalls)) {
        char question[256];                                 // both name the price of the floor, although the other one is paid for the walls
        std::snprintf(question, sizeof question, texts()[column == kFloor ? 7 : 8], truncate(floor_price(style)));
        ask(g, column == kFloor ? kLayFloor : kChangeRoomStyle, texts()[text_id::kAttention], question, kNoAnswer, nullptr, -1, false);
        return;
    }
    int32_t type;
    FurnitureType* const t = find_furniture_type(g, kind_on_shelf(), style, uint32_t(column), &type);
    if (!t) return;
    g.placed_type() = type;
    g.placed_direction() = 0;
    g.placed_variant() = state().colour;
    Map& map = *state().restaurant->map();
    map.is_placing() = 1;
    map.ghost_sprite() = t->tiles(g.placed_variant())[g.placed_direction()];
}
} // namespace furnishing
} // namespace
void fill_branch_furnishing(gui::Window& w) {
    using namespace furnishing;
    window_ports().menu().tells_moves = 1;
    state().colour = game().placed_variant();
    branch_ports().at_end(w, PageEnd::Furnishing);
    w.add_group(gui::Group::Kind::OneDown, kTabs);
    w.press(kTabs[state().shelf], true);
    std::array<int32_t, kButtons> pieces;
    for (int32_t i = 0; i < kButtons; ++i) pieces[size_t(i)] = kPieces + i;
    w.add_group(gui::Group::Kind::OneDownOrNone, pieces);
    furnishing::show(w);
}
void end_branch_furnishing() {
    window_ports().menu().tells_moves = 0;
    stop_placing(game(), true);
}
void on_branch_furnishing_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    using namespace furnishing;
    Game& g = game();
    auto& s = state();
    const bool is_piece = id >= kPieces && id < kPieces + kButtons;
    switch (note) {
    case gui::Note::Button:
        if (is_piece) take_piece(w, id - kPieces, value == 1);
        else if (id >= kFirstTab && id <= kLastTab) {
            constexpr Shelf kShelves[] = {kChairs, kTables, kCentrepieces, kExtras, kRoom};
            take_shelf(w, kShelves[id - kFirstTab]);
        } else switch (id) {
        case kOvens: take_shelf(w, kOvenShelf); break;
        case kLastColour: step(s.colour, -1, kColours); take_colour(w); break;
        case kNextColour: step(s.colour, 1, kColours); take_colour(w); break;
        case kColour:
            choose_colour(g, s.colour);
            g.placed_variant() = s.colour;
            break;
        case kLastMusic: s.music = s.music == kSilence ? kMusicPieces - 1 : s.music - 1; play(w); break;
        case kNextMusic: s.music = s.music == kMusicPieces - 1 ? kSilence : s.music + 1; play(w); break;
        case kMusic: {
            List& choices = *new_choices();
            add_choice(choices, texts()[text_id::kNoMusic]);
            for (int32_t i = 0; i < kMusicPieces; ++i) add_choice(choices, texts()[kFirstMusic + i], uint32_t(i));
            choose_from_list(g, kMusicChosen, texts()[text_id::kFurnishings], texts()[text_id::kChooseMusic], &choices, s.restaurant->music(), nullptr);
            break;
        }
        case kHelp: show_help(g, kHelpWasRead, "fi_einrichtung.txt", texts()[text_id::kFurnishings], nullptr); break;
        default: break;
        }
        break;
    case gui::Note::Hover: if (is_piece && s.button == kNoButton) show_details(w, id - kPieces); break;
    case gui::Note::HoverLeave: if (is_piece && s.button == kNoButton) show_details(w, kNoButton); break;
    case gui::Note::Answer:
        switch (id) {
        case kMusicChosen: s.music = g.dialog_position() - 1; play(w); break;
        case kColourChosen:
            s.colour = g.dialog_position();
            show_colour(w, kSwatch, s.colour);
            show_shelf(w);
            show_details(w, s.button);
            break;
        case kOtherRestaurant:
            if (int32_t(value) == -1) break;
            s.restaurant = chosen_restaurant(g, value);
            if (!s.restaurant) break;
            stop_placing(g, true);
            furnishing::show(w);
            break;
        case kLayFloor: {
            const int32_t style = s.button / kColumns;
            s.restaurant->spend(int(Expense::Furniture), float(floor_price(style)), false, kAll);
            s.restaurant->show_flooring(style, s.colour);
            s.restaurant->wallpaper() = s.colour;
            s.restaurant->flooring() = style;
            break;
        }
        case kChangeRoomStyle: {
            const int32_t style = s.button / kColumns;
            s.restaurant->spend(int(Expense::Furniture), float(wall_price(style)), false, kAll);
            s.restaurant->expel_intruders();
            s.restaurant->show_style(style);
            break;
        }
        case kFurnishingEnds: for (int32_t i = 0; i < kButtons; ++i) w.press(kPieces + i, false); break;
        default: break;
        }
        break;
    default: break;
    }
}
void save_furnishing_view(Writer& to) { to.put(branch_views().furnishing.shelf); }
void load_furnishing_view(Reader& from) { from.get(branch_views().furnishing.shelf); }

// ---- decorator ------------------------------------------------------------------------------------------------------------
namespace {
namespace decorator {
enum { kLastColour = 1028, kNextColour, kMood = 1266, kColour = 1277, kSwatch = 1279, kLastStyle = 8004, kStyle, kNextStyle, kLastOvens, kOvens, kNextOvens,
       kArchitects, kBestArchitect = 8012, kFurnish = 8014, kPrice = 8016 };
constexpr int32_t kOvenSizes = 3;

auto& state() { return branch_views().decorator; }
void show_price(gui::Window& w) {
    auto& s = state();
    Missions& m = game().missions();
    constexpr int32_t kPrice = 250;                         // of the usual architect; the cheap one takes four fifths, the best one five quarters
    const int32_t wishes = s.ovens + 5 + s.style * 4;
    const int32_t price = s.architect == 0 ? wishes * (kPrice * 8) / 10 : s.architect == 2 ? wishes * (kPrice * 10) / 8 : wishes * kPrice;
    s.price = ChangedPrice{m.free_furnishing(), m.dear_furnishing(), 0}.of(price);
    print(w, decorator::kPrice, "%d $", s.price);
}
void show(gui::Window& w) {
    auto& s = state();
    s.restaurant = game().shown_restaurant();
    show_colour(w, kSwatch, s.colour);
    show_price(w);
    w.set_feels_mouse(kSwatch, false);
    w.set_button_text(kStyle, texts()[kFirstStyle + s.style]);
    w.set_button_text(kOvens, texts()[kFirstOven + s.ovens]);
    show_moods(w, kMood, texts()[text_id::kFurnitureRating], [&](int32_t group) { return s.restaurant->room_rating(group); });
}
} // namespace decorator
} // namespace
void fill_branch_decorator(gui::Window& w) {
    using namespace decorator;
    w.add_group(gui::Group::Kind::OneDown, std::array<int32_t, 3>{kArchitects, kArchitects + 1, kBestArchitect});
    w.press(kArchitects + decorator::state().architect, true);
    decorator::show(w);
}
void on_branch_decorator_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    using namespace decorator;
    Game& g = game();
    auto& s = decorator::state();
    if (note == gui::Note::Button) switch (id) {
    case kLastColour: step(s.colour, -1, kColours); show_colour(w, kSwatch, s.colour); break;
    case kNextColour: step(s.colour, 1, kColours); show_colour(w, kSwatch, s.colour); break;
    case kColour: choose_colour(g, s.colour); break;
    case kLastStyle: step(s.style, -1, kStyles); decorator::show(w); break;
    case kNextStyle: step(s.style, 1, kStyles); decorator::show(w); break;
    case kStyle:
        choose_from_list(g, kStyleChosen, texts()[text_id::kDecorator], texts()[text_id::kChooseStyle], phrase_choices(kFirstStyle, kStyles, true), s.style,
            nullptr);
        break;
    case kLastOvens: step(s.ovens, -1, kOvenSizes); decorator::show(w); break;
    case kNextOvens: step(s.ovens, 1, kOvenSizes); decorator::show(w); break;
    case kOvens:
        choose_from_list(g, kOvensChosen, texts()[text_id::kDecorator], texts()[text_id::kChooseOven], phrase_choices(kFirstOven, kOvenSizes, true), s.ovens,
            nullptr);
        break;
    case kArchitects: case kArchitects + 1: case kBestArchitect:
        s.architect = id - kArchitects;
        show_price(w);
        break;
    case kFurnish:
        if (own_company(g).money() <= 0) show_too_expensive(g);
        else s.restaurant->furnish_as(s.style, s.architect, s.ovens, s.colour);
        break;
    case kHelp: show_help(g, kHelpWasRead, "fi_innenarchitekt.txt", texts()[text_id::kDecorator], nullptr); break;
    default: break;
    } else if (note == gui::Note::Answer) switch (id) {
    case kColourChosen: s.colour = g.dialog_position(); show_colour(w, kSwatch, s.colour); break;
    case kStyleChosen: s.style = g.dialog_value(); decorator::show(w); break;
    case kOvensChosen: s.ovens = g.dialog_value(); decorator::show(w); break;
    case kOtherRestaurant:
        if (int32_t(value) == -1) break;
        s.restaurant = chosen_restaurant(g, value);
        if (s.restaurant) decorator::show(w);
        break;
    default: break;
    }
}
void save_decorator_view(Writer& to) { to.put(branch_views().decorator.colour); }
void load_decorator_view(Reader& from) { from.get(branch_views().decorator.colour); }
} // namespace pc2::sim
