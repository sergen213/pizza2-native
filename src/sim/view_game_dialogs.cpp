// What happens in the windows that lie over a page: questions, lists, the tutorial, offers of missions, the end of a mission. How they are
// opened: view_dialogs.cpp.
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/game_end.h"
#include "sim/game_queries.h"
#include "sim/game_windows.h"
#include "sim/gui_menu.h"
#include "sim/host.h"
#include "sim/menu_windows.h"
#include "sim/messages.h"
#include "sim/page_subjects.h"
#include "sim/player.h"
#include "sim/rivals.h"
#include "sim/sound.h"
#include "sim/texts.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
void go_to_page(Game& g, int32_t view, int32_t page) {
    g.last_page_number(view) = g.page_number(view);
    g.page_number(view) = page;
    change_view(g, view, 0);
}
constexpr int32_t kLine = 100;                              // scroll bars count in hundredths of a line
} // namespace

// ---- the computer players, for the authors ----------------------------------------------------------------------------------------------------
namespace player_status {
enum { kName = 8012, kLogo = 8015, kPrevious, kNext, kIsComputer = 8019, kBoldness = 8021, kMoney, kLessMoney, kMoreMoney, kLife = 8026, kPlay, kNumber = 8030,
    kCompanyNumber, kClose, kAnger = 8034 };
constexpr float kStep = 5000;
constexpr int32_t kThisQuarter = -1;
// The authors book the money under crime.
void pay(Company& c, float amount) { c.pay(Expense::Crime, amount, false, kThisQuarter); }
void earn(Company& c, float amount) { c.earn(Income::ProtectionMoney, amount, kThisQuarter, false); }
constexpr double kRich = 10'000'000;                        // with more the buttons do nothing
int32_t& shown() { return menu_ports().state().shown_player; }
Company& company(Game& g) { return *g.company_or_none(g.player(shown())->company()); }
void show_money(gui::Window& w, Company& c) { print(w, kMoney, "%.2lf", c.money()); }
void show_life(gui::Window& w, Rival& r) { w.set_button_text(kLife, r.state() == Plan::CloseDown ? "reset" : "kill"); }
}
void show_chosen_player(gui::Window& w) {
    using namespace player_status;
    Game& g = game();
    Company& c = company(g);
    Rival& r = g.rivals()->rival(shown());
    show_logo(w, kLogo, &c);
    w.set_text(kName, c.name());
    w.press(kIsComputer, r.is_computer());
    show_money(w, c);
    w.set_value(kBoldness, r.boldness());
    w.set_value(kAnger, r.anger());
    print(w, kNumber, "%d", shown());
    print(w, kCompanyNumber, "%d", c.number());
    show_life(w, r);
}
void fill_player_status(gui::Window& w) {
    using namespace player_status;
    for (const int32_t id : {kPrevious, kNext, kLessMoney, kMoreMoney}) make_repeating(w, id);
    show_chosen_player(w);
}
void on_player_status_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    using namespace player_status;
    Game& g = game();
    Rival& shown_player = g.rivals()->rival(shown());
    if (note == gui::Note::Slider) {
        if (id == kBoldness) shown_player.boldness() = int16_t(value);
        else if (id == kAnger) shown_player.anger() = int16_t(value);
    } else if (note == gui::Note::Edit && id == kMoney) {
        Company& c = company(g);
        const auto change = float(std::atof(w.input(kMoney)) - c.money());
        if (change > 0) earn(c, change);
        else if (change < 0) pay(c, -change);
        show_money(w, c);
    }
    if (note != gui::Note::Button) return;
    switch (id) {
    case kPrevious:
        if (--shown() == -1) shown() = g.company_count() - 1;
        show_chosen_player(w);
        break;
    case kNext:
        if (++shown() == g.company_count()) shown() = 0;
        show_chosen_player(w);
        break;
    case kIsComputer: shown_player.is_computer() = int32_t(value); break;
    case kLessMoney:
    case kMoreMoney: {
        Company& c = company(g);
        if (c.money() >= kRich) break;
        if (id == kLessMoney) pay(c, kStep);
        else earn(c, kStep);
        show_money(w, c);
        break;
    }
    case kLife:
        if (shown_player.state() == Plan::CloseDown) g.rivals()->restart(company(g));
        else g.rivals()->close_down(company(g));
        show_life(w, shown_player);
        break;
    case kPlay: become_company(g, shown()); break;
    case kClose: close_dialog(g); break;
    default: break;
    }
}

// ---- the end of a mission ----------------------------------------------------------------------------------------------------------------------
void on_not_fulfilled_event(gui::Window&, int32_t id, gui::Note note, uint32_t) {
    constexpr int32_t kOk = 1016;
    if (note != gui::Note::Button || id != kOk) return;
    Game& g = game();
    close_dialog(g);
    switch (menu_ports().game_end()) {
    case GameEnd::Pause: g.resume(); break;
    case GameEnd::FreeGameLost: change_view(g, result_view::kLost, 0); break;
    default: change_view(g, result_view::kNotFulfilled, 0); break;
    }
}
void on_pause_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    constexpr int32_t kOk = 1016;
    if (note != gui::Note::Button || id != kOk) return;
    window_ports().menu().close(&w);
    game().resume();
}
void on_mission_failed_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    enum { kFilm = 100, kGiveUp = 1000, kGoOn };
    if (note == gui::Note::MovieStopped) w.tell(kFilm, gui::Kind::Picture, gui::Message::StartFilm);        // once more
    if (note != gui::Note::Button) return;
    Game& g = game();
    GameEnd& end = menu_ports().game_end();
    if (id == kGiveUp) {
        end = GameEnd::GivenUp;
        menu_ports().film_plays() = 0;
        g.goes_on() = 0;
        menu_ports().next_page() = MenuPage::Main;
    } else if (id == kGoOn) {
        if (menu_ports().settings().free_game) end = GameEnd::FreeGameLost;
        else {
            end = GameEnd::MissionLost;
            keep_player(g);
        }
        menu_ports().film_plays() = 0;
        change_view(g, result_view::kPoints, 0);
    }
}

// ---- questions ------------------------------------------------------------------------------------------------------------------------------------
namespace {
constexpr int32_t kLetterClosed = 1;                        // as dialog_no(): the question is a letter, and "yes" leads to what it is about
constexpr int32_t kSaidNo = 1, kSaidYes = 2;                // as dialog_position() afterwards
// The page that a letter is about. False: that restaurant is gone, or the letter.
bool follow_letter(Game& g) {
    int32_t position;
    const Message* const found = g.messages().with_element(g.dialog_subject(), position);
    if (!found) return false;                               // it was thrown away for a new one while the user read it; the original crashes
    const Message& letter = *found;
    const int32_t view = letter.values[0], page = letter.values[1];
    if (view == -1) return true;
    Building* const b = view == Game::RestaurantView || view == Game::HeadquartersView ? g.played_city().buildings().at<Building>(letter.building) : nullptr;
    if (b && view == Game::RestaurantView) {
        Restaurant* const r = restaurant_of(g, b->company(), b->premises());
        if (!r) return false;
        g.shown_restaurant() = r;
        window_ports().sound().choose_music();
    } else if (b) {
        g.shown_person() = nullptr;
        g.person_was_chosen() = 1;
        g.shown_furniture() = nullptr;
        g.shown_building() = b;
    }
    go_to_page(g, view, page);
    return true;
}
} // namespace
void on_question_event(gui::Window&, int32_t id, gui::Note note, uint32_t) {
    enum { kNo = 1072, kYes };
    constexpr int32_t kNoLetter = -1;
    if (!has_game() || note != gui::Note::Button || (id != kNo && id != kYes)) return;
    Game& g = game();
    window_ports().asked_letter() = kNoLetter;
    const int32_t reply = id == kYes ? g.dialog_yes() : g.dialog_no(), said = id == kYes ? kSaidYes : kSaidNo;
    if (id == kYes && g.dialog_no() == kLetterClosed) {
        if (!follow_letter(g)) {
            close_dialog(g);
            set_dialog_position(g, said);
            return;
        }
    } else if (id == kYes || (reply != kNoAnswer && reply != kLetterClosed)) {
        if (id == kYes) question_was_answered();
        dialog_owner(g)->notify(reply, gui::Note::Answer, 1);
    }
    close_dialog(g);
    if (g.question_state() == 0) set_dialog_position(g, said);
}
void on_text_request_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    enum { kCancel = 1076, kDone, kFirstField, kSecondField };
    if (note == gui::Note::Edit) id = kDone;                // Enter and Escape in the field itself
    else if (note == gui::Note::EditCancel) id = kCancel;
    else if (note != gui::Note::Button) return;
    Game& g = game();
    if (id == kDone) {
        const int32_t field = w.is_visible(kFirstField) ? kFirstField : kSecondField;
        char (&typed)[64] = menu_ports().state().typed;
        std::strncpy(typed, w.input(field), sizeof typed - 1);
        typed[sizeof typed - 1] = 0;
        const int32_t reply = g.dialog_yes();
        if (!g.dialog_no()) window_ports().menu().tell_game(gui::Note(reply), address_of(typed));
        else {
            const bool any_text = !w.tell(field, gui::Kind::Input, gui::Message::GetAllowed);
            dialog_owner(g)->notify(reply, gui::Note::Answer, any_text ? address_of(typed) : 0);
        }
    } else if (id != kCancel) return;
    close_dialog(g);
}

// ---- lists ----------------------------------------------------------------------------------------------------------------------------------------
namespace {
// The chosen line stays as dialog_position() when the dialog is closed.
void choose_line(Game& g, int32_t line) {
    gui::Window* const owner = dialog_owner(g);
    const int32_t reply = g.dialog_yes();
    const bool tells_game = !g.dialog_no();
    set_dialog_position(g, line);
    keep_chosen_line(g);
    if (tells_game) window_ports().menu().tell_game(gui::Note(reply), 1);
    else owner->notify(reply, gui::Note::Answer, 1);
    close_dialog(g);
    set_dialog_position(g, line);
}
} // namespace
namespace line_list {
constexpr int32_t kRows = 13, kPage = kRows * kLine;
enum { kScrollBar = 1069, kClose = 1091, kButtons = 1092, kLines = 1105 };

void put_mouse_on(gui::Window& w, int32_t id) {
    const gui::Element* const e = w.find(id);
    if (!e) return;
    Point p{((e->area.right - e->area.left) >> 1) + e->x, ((e->area.bottom - e->area.top) >> 1) + e->y};
    w.to_outside(p);
    window_ports().menu().set_mouse(p.x, p.y, true, true);
}
// The arrows move the mouse from line to line. False: another key.
bool press_key(gui::Window& w, int32_t key) {
    enum { kEnter = 13, kUp = 303, kPageUp = 304, kDown = 309, kPageDown = 310 };
    int32_t& line = menu_ports().marked_line();
    switch (key) {
    case kEnter: on_line_list_event(w, kButtons + line, gui::Note::Button, 0); break;      // without a line this is the button that closes it
    case kUp:
        line = line <= 0 ? kRows - 1 : line - 1;
        while (line > 0 && !w.is_visible(kLines + line)) --line;
        put_mouse_on(w, kLines + line);
        break;
    case kDown:
        line = line < 0 || line == kRows - 1 ? 0 : line + 1;
        if (!w.is_visible(kLines + line)) line = 0;
        put_mouse_on(w, kLines + line);
        break;
    case kPageUp:
    case kPageDown:
        if (!w.is_visible(kScrollBar)) break;
        w.set_value(kScrollBar, w.value_of(kScrollBar) + (key == kPageDown ? kPage : -kPage));
        on_line_list_event(w, kScrollBar, gui::Note::SliderChanged, uint32_t(w.value_of(kScrollBar)));
        break;
    default: return false;
    }
    return true;
}
}
void on_line_list_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    using namespace line_list;
    Game& g = game();
    if (note == gui::Note(kDoYouTakeKey)) {
        if (press_key(w, id)) *gui::pointer<int32_t>(value) = 1;
    } else if (note == gui::Note::Button) {
        if (id == kClose) close_dialog(g);
        else if (id >= kButtons && id < kButtons + kRows) choose_line(g, g.dialog_position() + id - kButtons);
    } else if (note == gui::Note::SliderChanged && id == kScrollBar) {
        const int32_t first = int32_t(value) / kLine;
        show_lines(g, first);
        set_dialog_position(g, first);
    } else if (note == gui::Note::WindowShow) menu_ports().marked_line() = -1;
}
void on_town_list_event(gui::Window&, int32_t id, gui::Note note, uint32_t value) {
    constexpr int32_t kScrollBar = 1000, kButtons[] = {1003, 1004, 1006, 1005, 1007};
    Game& g = game();
    if (note == gui::Note::Button) {
        const auto* const button = std::ranges::find(kButtons, id);
        if (button != std::end(kButtons)) choose_line(g, g.dialog_position() + int32_t(button - kButtons));
    } else if (id == kScrollBar) {
        if (note == gui::Note::Slider) set_dialog_position(g, int32_t(value) / kLine);
        else if (note == gui::Note::SliderChanged) show_towns(g, int32_t(value) / kLine);
    }
}

// ---- the tutorial and missions -----------------------------------------------------------------------------------------------------------------
void on_tutorial_event(gui::Window&, int32_t id, gui::Note note, uint32_t) {
    constexpr int32_t kNext = 1075;
    if (note != gui::Note::Button || id != kNext) return;
    Game& g = game();
    int32_t& step = g.player(0)->tasks()->tutorial_step();
    const auto next_step = [&](int32_t next) {
        step = next;
        show_tutorial(g, false);
    };
    constexpr int32_t kInformation = 1, kAims = 4, kRent = 11, kStaff = 9, kCreate = 2, kMenu = 4;  // pages
    const auto administration = [&] { return g.played_city().random_building(BuildingType::Administration, nullptr, false); };
    switch (step) {                                         // most steps end when the user has done what they say
    case 0: next_step(1); break;
    case 1: go_to_page(g, Game::CityView, kRent); break;
    case 2:
        administration()->show();
        if (g.page_number(g.view()) == kRent) {
            g.last_page_number(Game::CityView) = g.page_number(Game::CityView);
            g.page_number(Game::CityView) = kInformation;
        }
        change_view(g, Game::CityView, 0);
        break;
    case 3:
    case 4:
        go_to_page(g, Game::OfficeView, kStaff);
        g.shown_building() = administration();
        break;
    case 5:
        go_to_page(g, Game::PizzaView, kCreate);
        next_step(6);
        break;
    case 6: go_to_page(g, Game::PizzaView, kCreate); break;
    case 7: go_to_page(g, Game::PizzaView, kMenu); break;
    case 8: change_view(g, Game::CityView, 0); break;
    case 9:
        go_to_page(g, Game::CityView, kAims);
        next_step(Player::Tasks::kTutorialEnd);
        break;
    default: break;
    }
}
void on_offer_event(gui::Window&, int32_t id, gui::Note note, uint32_t) {
    enum { kNo = 1072, kYes };
    Game& g = game();
    Missions& m = *g.player(0)->missions();
    if (note == gui::Note::Button) {
        if (id == kYes) m.accepted() = 1;
        else if (id == kNo) {
            m.offered() = 0;
            m.hours_to_offer() = Missions::hours_until_next();
        } else return;
        close_dialog(g);
    } else if (note == gui::Note::WindowHide && !m.accepted()) {    // also without an answer
        g.messages().remove(m.letter(), true);
        m.forget();
        close_dialog(g);
    }
}

// ---- a notice while the game waits ---------------------------------------------------------------------------------------------------------------
void on_notice_event(gui::Window&, int32_t id, gui::Note note, uint32_t) {
    enum { kOk = 1016, kYes, kNo };
    int32_t& answer = menu_ports().state().notice_is_read;
    if (note == gui::Note::WindowShow) answer = 0;
    else if (note == gui::Note::Button) {
        if (id == kOk || id == kYes) answer = 1;
        else if (id == kNo) answer = 2;
    }
}
} // namespace pc2::sim
