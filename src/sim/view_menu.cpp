// The main menu: its first page, the briefing before a mission, the options and the character of the user.
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include "sim/city_file.h"
#include "sim/film_screen.h"
#include "sim/game.h"
#include "sim/game_windows.h"
#include "sim/gui_press.h"
#include "sim/gui_text.h"
#include "sim/host.h"
#include "sim/menu_windows.h"
#include "sim/names.h"
#include "sim/portraits.h"
#include "sim/sound.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
constexpr int kSpace = 16;                                  // phrase
MenuPorts* g_ports;
}
void set_menu_ports(MenuPorts& p) { g_ports = &p; }
MenuPorts& menu_ports() { return *g_ports; }

void print(gui::Window& w, int32_t id, const char* format, ...) {
    char text[256];
    va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(text, sizeof text, format, arguments);
    va_end(arguments);
    w.tell(id, gui::Kind{}, gui::Message::SetText, 0, gui::ports().share_text(text));
}
void make_repeating(gui::Window& w, int32_t button) { w.tell(button, gui::Kind::Button, gui::Message::SetMode, int32_t(gui::PressMode::Repeat)); }
void set_help_texts(gui::Window& w, const HelpText* t, size_t count) { for (size_t i = 0; i < count; ++i) w.set_help(t[i].id, 1, texts()[t[i].phrase]); }
void show_help_line(gui::Window& w, gui::Note note, uint32_t value) {
    if (note == gui::Note::Hover) w.set_text(kHelpLine, gui::pointer<const char>(value));
    else if (note == gui::Note::HoverLeave) w.set_text(kHelpLine, texts()[kSpace]);
}

static gui::Window* open_window(Window kind) {
    uint32_t number;
    gui::Window* const w = window_ports().open(kind, number);
    fill_page(kind, *w);
    return w;
}
gui::Window* open_loading_window() { return open_window(Window::PleaseWait); }
gui::Window* open_notice() { return open_window(Window::PleaseWaitWithProgress); }
gui::Window* open_menu_page(MenuPage page) {
    switch (page) {
    case MenuPage::Campaigns: return open_window(Window::MissionBriefing);
    case MenuPage::FreeGame: return open_window(Window::FreeGame);
    case MenuPage::LoadGame: return open_window(Window::StartLoadGame);
    case MenuPage::Options: return open_window(Window::StartOptions);
    case MenuPage::Character: return open_window(Window::CharacterSelection);
    default: return open_window(Window::StartScreen);
    }
}

// ---- the first page --------------------------------------------------------------------------------------------------------------------------
void on_main_menu_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    enum { kNewGame = 1006, kFreeGame, kLoad, kOptions, kQuit = 1014, kCredits };
    if (note != gui::Note::Button) return;
    const auto open = [](MenuPage page) {
        close_upper_page();
        menu_ports().next_page() = page;
    };
    switch (id) {
    case kNewGame:
        open(MenuPage::Character);
        menu_ports().game_end() = GameEnd::None;
        break;
    case kFreeGame:
        open(MenuPage::Character);
        menu_ports().settings().free_game = 1;
        break;
    case kLoad: if (menu_ports().page() != MenuPage::LoadGame) open(MenuPage::LoadGame); break;
    case kOptions: if (menu_ports().page() != MenuPage::Options) open(MenuPage::Options); break;
    case kQuit:
        close_upper_page();
        gui::ports().end_program();
        break;
    case kCredits:
        close_upper_page();
        play_film(address_of(&w), "credits_s.bik");
        break;
    default: break;
    }
}

// ---- the briefing -----------------------------------------------------------------------------------------------------------------------------
namespace briefing {
enum { kText = 1068, kCity, kScrollBar, kPicturePlace = 1077, kBack = 1075, kStart, kPicture = 200'000 };
constexpr int32_t kLine = 100;                              // the scroll bar counts in hundredths
}
void fill_briefing(gui::Window& w) {
    using namespace briefing;
    constexpr int kStatistics = 1651, kReturn = 1652;
    const GameEnd end = menu_ports().game_end();
    if (end != GameEnd::None) w.set_button_text(kBack, texts()[kStatistics]);
    if (end == GameEnd::MissionLost) w.set_button_text(kBack, texts()[kReturn]);
    const int32_t mission = menu_ports().settings().mission;
    char file[64];
    std::snprintf(file, sizeof file, "%s.ini", menu_ports().campaign_cities().at<char>(mission));
    CityFile& city = *load_city_file(window_ports().archives(), file);  // the original never gives it back
    w.set_text(kText, city.briefing);
    w.set_text(kCity, city.name);
    std::snprintf(file, sizeof file, "maps\\%s.spr", city.short_name);
    int32_t x = 0, y = 0;
    w.position(kPicturePlace, x, y);
    w.add_picture(kPicture, x, y, file);
    const int32_t lines = w.lines_of(kText), visible = w.visible_lines_of(kText) / gui::pointer<gui::Font>(w.tell(kText, gui::Kind::Text,
        gui::Message::GetFont))->line_height();
    if (visible < lines) {
        w.show(kScrollBar, true);
        w.set_range(kScrollBar, 0, (lines - visible) * kLine, true);
        w.set_value(kScrollBar, 0);
        w.follow_slider(kScrollBar, true);
    } else {
        w.hide_now(kScrollBar);
        w.set_first_line(kText, 0);
    }
    for (const int32_t id : {int32_t(kPicture), int32_t(kScrollBar), int32_t(kBack), int32_t(kStart)}) w.set_help(id, 1, nullptr);
    w.set_text(kHelpLine, texts()[kSpace]);
    window_ports().sound().tell_mission(mission, false);
}
void on_briefing_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    using namespace briefing;
    const bool is_in_game = menu_ports().game_end() != GameEnd::None;
    switch (note) {
    case gui::Note::Button:
        window_ports().sound().stop_mission();
        if (id == kBack) {
            if (is_in_game) change_view(game(), result_view::kPoints, 0);
            else menu_ports().next_page() = MenuPage::Character;
        } else if (id == kStart) {
            if (is_in_game && has_game()) game().goes_on() = 0;
            menu_ports().next_page() = MenuPage::Play;
        }
        break;
    case gui::Note::Hover: {
        const int text = id == kScrollBar ? 1520 : id == kPicture ? 1521 : id == kBack ? 1522 : id == kStart ? 1523 : 0;
        if (text) w.set_text(kHelpLine, texts()[text]);
        break;
    }
    case gui::Note::HoverLeave: show_help_line(w, note, value); break;
    case gui::Note::Slider:
    case gui::Note::SliderChanged: w.set_first_line(kText, int32_t(value) / kLine); break;
    default: break;
    }
}

// ---- options -----------------------------------------------------------------------------------------------------------------------------------
namespace start_options {
enum { kEffectVolume = 8000, kMusic, kSpeech, kOwnLanguage = 8004, kMapDetail, kMapDetailText, kAutosave, kAutosaveText };
constexpr int32_t kDetails = 4;
constexpr int32_t kMinutes[] = {1, 2, 5, 10, 15, 20, 25, 30, 45, 60, 120};
constexpr int32_t kUsual = 2;                               // position in kMinutes
}
static void show_autosave(gui::Window& w, int32_t minutes) { print(w, start_options::kAutosaveText, "%d %s", minutes, texts()[4]); }
static void show_map_detail(gui::Window& w, int32_t detail) {
    constexpr int kLow = 1516;                              // phrase; the better ones follow
    w.set_text(start_options::kMapDetailText, texts()[kLow + detail]);
}
void fill_start_options(gui::Window& w) {
    using namespace start_options;
    SoundOptions sound;
    Sound::copy_options(sound);
    const auto set_slider = [&](int32_t id, int32_t last, int32_t value) {
        w.set_range(id, 0, last, false);
        w.follow_slider(id, true);
        w.set_value(id, value);
    };
    set_slider(kEffectVolume, int32_t(kFullVolume), int32_t(sound.effects));
    set_slider(kMusic, int32_t(kFullVolume), int32_t(sound.music));
    set_slider(kSpeech, int32_t(kFullVolume), int32_t(sound.speech));
    w.press(kOwnLanguage, sound.own_language);
    const UserOptions& o = menu_ports().options();
    const int32_t detail = std::clamp(o.map_detail, 0, kDetails - 1);
    set_slider(kMapDetail, kDetails - 1, detail);
    show_map_detail(w, detail);
    const auto* const found = std::ranges::find(kMinutes, o.autosave_minutes);
    const auto minutes = found == std::end(kMinutes) ? kUsual : int32_t(found - kMinutes);
    set_slider(kAutosave, int32_t(std::size(kMinutes)) - 1, minutes);
    show_autosave(w, kMinutes[minutes]);
}
void on_start_options_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    using namespace start_options;
    Sound& sound = window_ports().sound();
    UserOptions& o = menu_ports().options();
    const bool is_volume = id >= kEffectVolume && id <= kSpeech;
    switch (note) {
    case gui::Note::Button: if (id == kOwnLanguage) sound.choose_language(value == 1); break;
    case gui::Note::Slider:
        if (is_volume) sound.end_volume_test();
        else if (id == kMapDetail) menu_ports().set_map_detail(int32_t(value));
        break;
    case gui::Note::SliderChanged:
        if (is_volume) sound.change_tested_volume(value);
        else if (id == kMapDetail) {
            show_map_detail(w, int32_t(value));
            o.map_detail = int32_t(value);
            menu_ports().set_map_detail(int32_t(value));
        } else if (id == kAutosave) {
            o.autosave_minutes = kMinutes[value];
            show_autosave(w, o.autosave_minutes);
        }
        break;
    case gui::Note::SliderStart: if (is_volume) sound.begin_volume_test(Volume(id - kEffectVolume + int32_t(Volume::Effects))); break;
    case gui::Note::WindowHide:
        sound.apply_language();
        write_options();
        break;
    case gui::Note::Answer:
        if (id != kLeaveProgram) break;
        menu_ports().game_end() = GameEnd::Quit;
        game().main_window()->notify(kLeaveProgram, gui::Note::Answer);
        break;
    default: break;
    }
}

// ---- the user's character ---------------------------------------------------------------------------------------------------------------------
namespace character {
constexpr int32_t kTalents = 6, kMostTalent = 3, kLogos = 8, kColours = 8;
enum {
    kLessHair = 1006, kMoreHair, kLessEyes, kMoreEyes, kLessMouth, kMoreMouth, kLessHead, kMoreHead, kLessLogo, kMoreLogo, kLessColour, kMoreColour,
    kTalentButtons = 1018,                                  // two for each talent
    kDifficultyLabel = 1030, kDifficulty, kDifficultyText, kCompanyName = 1034, kPlayerName = 1036, kTalentTexts = 1048, kPointsLeft = 1054, kLogoLabel = 1059,
    kPortrait = 1075, kBack, kOk, kMan = 1083, kWoman = 1082, kLogo = 1084
};
void show_portrait(gui::Window& w) {
    const Character& c = menu_ports().state().character;
    program().portraits->show(address_of(&w), kPortrait, c.look, {c.hair, c.eyes, c.mouth, c.head});
}
void show_logo(gui::Window& w) {
    const Character& c = menu_ports().state().character;
    char file[64];
    std::snprintf(file, sizeof file, "PLAYLOG_%d_0%d_00.spr", c.logo + 1, c.colour + 1);
    w.set_picture(kLogo, file);
}
void show_number(gui::Window& w, int32_t id, int32_t v, gui::Colour colour) {
    w.set_text_colour(id, colour);
    print(w, id, "%d", v);
}
void show_talents(gui::Window& w) {
    const Character& c = menu_ports().state().character;
    for (int32_t t = 0; t < kTalents; ++t) show_number(w, kTalentTexts + t, c.talents[t], c.talents[t] < 0 ? kNegative : c.talents[t] ? kPositive : kZero);
    show_number(w, kPointsLeft, c.points_left, c.points_left > 0 ? kPositive : kZero);
}
void turn(int32_t& value, bool on, int32_t count) { // round and round
    value += on ? 1 : -1;
    if (value < 0) value = count - 1;
    else if (value == count) value = 0;
}
// The next page starts with this person.
void take(gui::Window& w) {
    Character& c = menu_ports().state().character;
    GameSettings& s = menu_ports().settings();
    if (s.free_game) menu_ports().next_page() = MenuPage::FreeGame;
    else {
        s.has_missions = 1;
        menu_ports().next_page() = MenuPage::Campaigns;
    }
    std::strcpy(c.player_name, w.input(kPlayerName));
    std::strcpy(c.company_name, w.input(kCompanyName));
    CompanyChoice& user = s.companies[0];
    UserOptions& o = menu_ports().options();
    const int32_t portrait[] = {c.hair, c.eyes, c.mouth, c.head};
    user.look = o.look = c.look;
    std::ranges::copy(portrait, user.portrait);
    std::ranges::copy(portrait, o.portrait);
    std::ranges::copy(c.talents, user.talents);
    std::ranges::copy(c.talents, o.talents);
    user.logo = o.logo = c.logo;
    user.colour = o.colour = c.colour;
    s.difficulty = o.difficulty = c.difficulty;
    std::strcpy(user.player_name, c.player_name);
    std::strcpy(user.company_name, c.company_name);
    std::strcpy(o.player_name, c.player_name);
    std::strcpy(o.company_name, c.company_name);
    write_options();
}
} // namespace character

void fill_character(gui::Window& w) {
    using namespace character;
    set_help_texts(w, {{kWoman, 1524}, {kMan, 1525}, {kLessHair, 1526}, {kMoreHair, 1526}, {kLessEyes, 1526}, {kMoreEyes, 1526}, {kLessMouth, 1526},
        {kMoreMouth, 1526}, {kLessHead, 1526}, {kMoreHead, 1526},
                       {1018, 1527}, {1019, 1527}, {1020, 1528}, {1021, 1528}, {1022, 1529}, {1023, 1529}, {1024, 1530}, {1025, 1530}, {1026, 1531},
                       {1027, 1531}, {1028, 1532}, {1029, 1532},
                       {kPlayerName, 1533}, {kLessColour, 1534}, {kMoreColour, 1534}, {kLessLogo, 1535}, {kMoreLogo, 1535}, {kCompanyName, 1536}, {1088, 1536},
                       {1087, 1533},
                       {kDifficulty, 1537}, {kBack, 1538}, {kOk, 1539}});
    w.set_text(kHelpLine, texts()[kSpace]);
    Character& c = menu_ports().state().character;
    const UserOptions& o = menu_ports().options();
    c.hair = o.portrait[0];
    c.eyes = o.portrait[1];
    c.mouth = o.portrait[2];
    c.head = o.portrait[3];
    c.look = o.look;
    c.logo = o.logo;
    c.colour = o.colour;
    if (*o.player_name) std::strcpy(c.player_name, o.player_name);
    else menu_ports().names().full_name(c.look, c.player_name, texts()[kSpace]);
    w.set_input(kPlayerName, c.player_name);
    constexpr int kCompanyNames = 698, kLastName = 41;      // phrases
    std::strcpy(c.company_name, *o.company_name ? o.company_name : texts()[kCompanyNames + int(random().in_range(0, kLastName))]);
    w.set_input(kCompanyName, c.company_name);
    const int32_t sexes[] = {kWoman, kMan};
    w.add_group(gui::Group::Kind::OneDown, sexes);
    w.press(kMan - c.look, true);
    w.set_text(kLogoLabel, texts()[text_id::kLogo]);
    c.points_left = 0;
    for (int32_t t = 0; t < kTalents; ++t) {
        c.talents[t] = o.talents[t];
        c.points_left -= c.talents[t];
    }
    c.difficulty = o.difficulty;
    w.set_range(kDifficulty, 0, 10, false);
    w.set_value(kDifficulty, c.difficulty);
    w.follow_slider(kDifficulty, true);
    show_portrait(w);
    show_talents(w);
    show_logo(w);
    for (const int32_t id : {kDifficultyLabel, kDifficulty, kDifficultyText}) w.hide_now(id);   // that belongs to a free game
}
void on_character_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    using namespace character;
    Character& character = menu_ports().state().character;
    show_help_line(w, note, value);
    if (note == gui::Note::Edit) {
        if (id == kCompanyName) std::strcpy(character.company_name, gui::pointer<const char>(value));
        else if (id == kPlayerName) std::strcpy(character.player_name, gui::pointer<const char>(value));
    }
    if (note != gui::Note::Button) return;
    if (id >= kLessHair && id <= kMoreHead) {
        int32_t* const parts[] = {&character.hair, &character.eyes, &character.mouth, &character.head};
        const int32_t part = (id - kLessHair) / 2;
        turn(*parts[part], (id - kLessHair) % 2 != 0, menu_ports().portrait_count(part));
        show_portrait(w);
    } else if (id == kLessLogo || id == kMoreLogo) {
        turn(character.logo, id == kMoreLogo, kLogos);
        show_logo(w);
    } else if (id == kLessColour || id == kMoreColour) {
        turn(character.colour, id == kMoreColour, kColours);
        show_logo(w);
    } else if (id >= kTalentButtons && id < kTalentButtons + 2 * kTalents) {
        int32_t& talent = character.talents[(id - kTalentButtons) / 2];
        const int32_t change = (id - kTalentButtons) % 2 ? 1 : -1;
        if (talent * change >= kMostTalent) return;         // from -3 to 3
        talent += change;
        character.points_left -= change;
        show_talents(w);
    } else if (id == kWoman || id == kMan) {
        character.look = kMan - id;
        show_portrait(w);
    } else if (id == kBack) menu_ports().next_page() = MenuPage::Main;
    else if (id == kOk) {
        constexpr int kTooManyPoints = 13, kTooBad = 14;    // phrases
        if (character.points_left < 0) show_notice(texts()[kTooBad], texts()[kTooManyPoints]);
        else take(w);
    }
}
} // namespace pc2::sim
