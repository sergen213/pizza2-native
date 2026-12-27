// Messages, questions, lists and help that lie over the pages.
#include <algorithm>
#include <cstdio>
#include "sim/archives.h"
#include "sim/clock.h"
#include "sim/game.h"
#include "sim/game_windows.h"
#include "sim/gui_menu.h"
#include "sim/messages.h"
#include "sim/page_subjects.h"
#include "sim/player.h"
#include "sim/sound.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/window_events.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
constexpr int32_t kEnter = 13, kEscape = 27;
constexpr int32_t kNoLetter = -1;
constexpr int32_t kOffer = 4567;                            // as dialog_no() while the offer of a mission is open

void close(Ptr<gui::Window>& place) {
    gui::Window* const w = place.get();
    place = nullptr;
    window_ports().menu().close(w);
}
// Opens one if there is none.
gui::Window* open(Game& g, Window kind, uint32_t& number) {
    if (g.dialog()) return nullptr;
    g.dialog() = window_ports().open(kind, number);
    return g.dialog().get();
}
void expect(Game& g, int32_t yes, int32_t no, gui::Window* owner) {
    g.dialog_yes() = yes;
    g.dialog_no() = no;
    g.dialog_owner() = owner;
    g.dialog_list() = nullptr;
    g.dialog_position() = 0;
}
void show(uint32_t number) { window_ports().menu().show(int32_t(number)); }
// A slider beside lines of which only a part is seen. It counts in hundredths of a line so that it moves smoothly.
constexpr int32_t kLine = 100;
void set_scroll_bar(gui::Window& w, int32_t id, int32_t hidden_lines, int32_t first) {
    w.set_range(id, 0, hidden_lines * kLine, true);
    w.set_value(id, first * kLine);
    w.follow_slider(id, true);
}
} // namespace

void close_dialog(Game& g) {
    question_was_closed();
    if (List* const lines = g.dialog_list().get()) {
        for (int32_t i = 0, n = lines->count; i < n; ++i) if (auto* const line = lines->at<Object>(i)) window_ports().remove(line);
        window_ports().remove(reinterpret_cast<Object*>(lines));
        g.dialog_list() = nullptr;
    }
    close(g.dialog());
    g.dialog_owner() = nullptr;
    g.dialog_position() = 0;
}
gui::Window* dialog_owner(Game& g) { return g.dialog_owner() ? g.dialog_owner().get() : g.page().get(); }
void set_dialog_position(Game& g, int32_t position) { g.dialog_position() = position; }
void keep_chosen_line(Game& g) { g.dialog_value() = int32_t(g.dialog_list()->at<ListEntry>(g.dialog_position())->value); }
void show_player_status(Game& g) {
    uint32_t number;
    gui::Window* const w = open(g, Window::ComputerPlayerStatus, number);
    if (!w) return;
    fill_page(Window::ComputerPlayerStatus, *w);
    show(number);
}

// ---- a message, a question -------------------------------------------------------------------------------------------
void show_message(Game& g, int32_t reply, const char* title, const char* text, gui::Window* owner) {
    enum { kTitle = 1067, kText, kOk = 1070 };
    uint32_t number;
    gui::Window* const w = open(g, Window::Message, number);
    if (!w) return;
    w->set_text(kTitle, title);
    w->set_text(kText, text);
    w->set_text_overflow(kText, 2);
    expect(g, reply, kNoAnswer, owner);
    show(number);
    w->add_hotkey(kOk, kEnter);
    w->add_hotkey(kOk, kEscape);
}
void ask(Game& g, int32_t yes, const char* title, const char* text, int32_t no, gui::Window* owner, int32_t letter, bool state) {
    enum { kTitle = 1069, kText = 1071, kNo, kYes };
    if (g.dialog()) return;
    window_ports().asked_letter() = letter;
    uint32_t number;
    gui::Window* const w = open(g, Window::ConfirmEndGame, number);
    expect(g, yes, no, owner);
    if (Window kind; dialog_owner(g) && window_ports().kind_of(*dialog_owner(g), kind)) question_was_asked(kind, yes);
    g.question_state() = state ? 0 : -1;
    g.dialog_position() = 1;
    g.dialog_subject() = letter;
    if (letter != kNoLetter) {
        int32_t position;
        if (g.messages().with_element(letter, position)->values[0] != -1) w->set_button_text(kYes, texts()[text_id::kGoTo]);
    }
    w->set_text(kTitle, title);
    w->set_text(kText, text);
    w->set_text_overflow(kText, 2);
    w->add_hotkey(kYes, kEnter);
    w->add_hotkey(kNo, kEscape);
    show(number);
}
void open_letter(Game& g, int32_t kind, int32_t button) {
    constexpr int32_t kLeftClick = 1, kRightClick = 21;     // the second throws it away
    constexpr int32_t kLetterOpens = 20, kLetterGoes = 19;  // sounds
    Messages& letters = g.messages();
    Sound& sound = window_ports().sound();
    int32_t position = kind;                                // the original's, when the letter is gone already
    if (kind == kLeftClick) {
        Message& letter = *letters.with_element(button, position);
        if (letter.kind == MessageKind::Mission) {
            if (g.dialog()) {
                if (g.dialog_no() == kOffer) return;
                close_dialog(g);
            }
            show_offer(g, position);
        } else {
            if (window_ports().asked_letter() != button && g.dialog()) close_dialog(g);
            ask(g, kNoAnswer, texts()[text_id::kMessage], letter.text, 1, nullptr, button, false);
        }
        sound.play(kLetterOpens);
        letters.mark_as_read(position);
    } else if (kind == kRightClick) {
        if (g.dialog_no() == 1 && g.dialog()) close_dialog(g);
        letters.with_element(button, position);
        letters.remove(position, false);
        sound.play(kLetterGoes);
    }
}

static gui::Window& open_failure(const char* text, const char* title, uint32_t& number) {
    enum { kTitle = 1001, kOk = 1016, kText };
    gui::Window& w = *window_ports().open(Window::MissionNotFulfilled, number);
    w.set_text(kTitle, title);
    w.set_text(kText, text);
    w.add_hotkey(kOk, kEnter);
    window_ports().menu().modal = &w;
    return w;
}
void show_failure(Game& g, const char* text, const char* title) {
    constexpr int32_t kMissionFailed = 0x24;                // statement of the adviser
    if (g.dialog()) return;
    g.pause();
    uint32_t number;
    g.dialog() = &open_failure(text, title, number);
    show(number);
    window_ports().sound().play_statement(kMissionFailed);
}
void show_failure_in_menu(const char* text, const char* title) {
    uint32_t number;
    open_failure(text, title, number).handler = window_ports().menu_failure_handler();
    show(number);
}

// ---- help --------------------------------------------------------------------------------------------------------------------
void show_help(Game& g, int32_t reply, const char* file, const char* title, gui::Window* owner) {
    enum { kTitle = 1067, kText, kOk = 1070, kScrollBar = 8002 };
    if (g.dialog()) return;
    char text[0x2001];
    Archives& archives = window_ports().archives();
    OpenFile& from = *archives.open(file);
    text[archives.read(reinterpret_cast<uint8_t*>(text), sizeof text - 1, from)] = 0;
    archives.close(from);
    uint32_t number;
    gui::Window* const w = open(g, Window::HelpTopic, number);
    w->set_text(kTitle, title);
    w->set_text(kText, text);
    const int32_t lines = w->lines_of(kText), visible = w->visible_lines_of(kText);
    if (visible < lines) {
        w->show(kScrollBar, true);
        w->set_range(kScrollBar, 0, lines - visible, true);
        w->set_value(kScrollBar, 0);
        w->follow_slider(kScrollBar, true);
    } else {
        w->hide_now(kScrollBar);
        w->set_first_line(kText, 0);
    }
    expect(g, reply, kNoAnswer, owner);
    w->add_hotkey(kOk, kEnter);
    w->add_hotkey(kOk, kEscape);
    show(number);
}

// ---- lists ---------------------------------------------------------------------------------------------------------------------
namespace line_list {
constexpr int32_t kRows = 13;
enum { kScrollBar = 1069, kTitle = 1088, kSubtitle, kClose = 1091, kButtons = 1092, kLines = 1105 };
}
void choose_from_list(Game& g, int32_t reply, const char* title, const char* subtitle, List* lines, int32_t marked, gui::Window* owner) {
    using namespace line_list;
    uint32_t number;
    gui::Window* const w = open(g, Window::ChooseFromList, number);
    if (!w) return;
    expect(g, reply, kNoAnswer, owner);
    g.dialog_marked() = marked;
    g.dialog_list() = lines;
    const int32_t first = std::max(std::min(marked - kRows / 2, lines->count - kRows), 0); // the marked line in the middle
    g.dialog_position() = g.dialog_subject() = first;
    w->set_text(kTitle, title);
    w->set_text(kSubtitle, subtitle);
    if (lines->count > kRows) set_scroll_bar(*w, kScrollBar, lines->count - kRows, first);
    else {
        w->hide_now(kScrollBar);
        for (int32_t row = kRows - 1; row >= lines->count; --row) {
            w->hide_now(kButtons + row);
            w->hide_now(kLines + row);
        }
    }
    show_lines(g, first);
    w->add_hotkey(kClose, kEscape);
    show(number);
}
void show_lines(Game& g, int32_t first) {
    using namespace line_list;
    gui::Window& w = *g.dialog();
    const List& lines = *g.dialog_list();
    for (int32_t row = 0, n = std::min(lines.count, kRows); row < n; ++row) {
        w.press(kButtons + row, first + row == g.dialog_marked());
        const auto& line = *lines.at<ListEntry>(first + row);
        w.set_text(kLines + row, line.text);
        w.set_text_colour(kLines + row, line.extra);
        if (line.second) w.set_hint(kButtons + row, line.second.get());
    }
}

namespace town_list {
constexpr int32_t kRows = 5;
enum { kScrollBar = 1000, kTitle, kText, kLines = 1008 };
constexpr int32_t kButtons[kRows] = {1003, 1004, 1006, 1005, 1007};
}
void choose_town(Game& g, int32_t reply, const char* title, const char* text, List* towns, int32_t marked, gui::Window* owner) {
    using namespace town_list;
    uint32_t number;
    gui::Window* const w = open(g, Window::ChooseTown, number);
    if (!w) return;
    expect(g, reply, kNoAnswer, owner);
    g.dialog_list() = towns;
    g.dialog_subject() = marked;
    w->set_text(kTitle, title);
    w->set_text(kText, text);
    if (towns->count > kRows) {
        g.dialog_position() = std::min(marked, towns->count - kRows);
        set_scroll_bar(*w, kScrollBar, towns->count - kRows, g.dialog_position());
    } else {
        w->hide_now(kScrollBar);
        for (int32_t row = kRows - 1; row >= towns->count; --row) {
            w->hide_now(kLines + row);
            w->hide_now(kButtons[row]);
        }
    }
    show_towns(g, g.dialog_position());
    show(number);
}
void show_towns(Game& g, int32_t first) {
    using namespace town_list;
    gui::Window& w = *g.dialog();
    const List& towns = *g.dialog_list();
    if (towns.count <= kRows) first = 0;
    for (int32_t row = 0, n = std::min(towns.count, kRows); row < n; ++row) {
        w.press(kButtons[row], first + row == g.dialog_subject());
        w.set_text(kLines + row, towns.at<ListEntry>(first + row)->text);
    }
}

// ---- a line of text -----------------------------------------------------------------------------------------------------------
void ask_for_text(Game& g, bool first_field, int32_t yes, const char* title, const char* text, const char* value, int32_t no, gui::Window* owner,
    int32_t characters) {
    enum { kOk = 1070, kTitle, kText = 1073, kCancel = 1076, kDone, kFirstField, kSecondField };
    uint32_t number;
    gui::Window* const w = open(g, Window::Request, number);
    if (!w) return;
    w->set_text(kTitle, title);
    w->set_text(kText, text);
    const int32_t field = first_field ? kFirstField : kSecondField;
    w->set_input(field, value);
    w->allow_input(field, characters);
    w->hide_now(first_field ? kSecondField : kFirstField);
    if (!characters) w->hide_now(kOk);
    expect(g, yes, no, owner);
    show(number);
    w->add_hotkey(kCancel, kEscape);
    w->add_hotkey(kDone, kEnter);
    window_ports().menu().give_keyboard(*w, field);
}

// ---- missions, and the tutorial --------------------------------------------------------------------------------------------------
void show_offer(Game& g, int32_t letter) {
    enum { kTitle = 1069, kGreeting = 1071, kNo, kYes, kNoPicture = 1077, kMission, kReward, kUntil = 1081 };
    constexpr int kGreetings = 773, kLevels = 4, kMissions = 825, kRewards = 861;   // phrases: a greeting for every giver and level
    if (g.dialog()) return;
    Missions& m = *g.player(0)->missions();
    uint32_t number;
    gui::Window* const w = open(g, Window::MissionOffer, number);
    w->set_text(kTitle, texts()[text_id::kMissionOffer]);
    w->set_text(kGreeting, texts()[kGreetings + m.giver() * kLevels + m.level()]);
    w->set_text(kMission, texts()[kMissions + int32_t(m.mission())]);
    w->set_text(kReward, texts()[kRewards + int32_t(m.reward()) - 1]);
    const Clock& now = g.clock();
    int32_t hour = now.hour + m.hours_left(), quarter = now.shown_quarter, year = now.year;
    constexpr int32_t kDay = 24;
    if (hour > kDay) for (int32_t days = (hour - 1) / kDay; days; --days) {
        hour -= kDay;
        if (++quarter > 3) {
            quarter = 0;
            ++year;
        }
    }
    char until[512];
    std::snprintf(until, sizeof until, "%d. %s %d %02d.00 %s", quarter + 1, texts()[text_id::kQuarter], year, hour, texts()[text_id::kOClock]);
    w->set_text(kUntil, until);
    m.letter() = letter;
    expect(g, letter, kOffer, nullptr);
    if (m.accepted()) {
        w->hide_now(kNo);
        w->hide_now(kNoPicture);
    }
    show(number);
    w->add_hotkey(kYes, kEnter);
    w->add_hotkey(kNo, kEscape);
}
void tutorial_to_front(Game& g) { if (g.tutorial()) window_ports().menu().put_to_front(g.tutorial()->number); }
void close_tutorial(Game& g) { if (g.tutorial()) close(g.tutorial()); }
void show_or_hide_tutorial(Game& g, int32_t shown) {
    const gui::Window* const w = g.tutorial().get();
    if (!w || w->shown == shown) return;
    gui::MenuSystem& menu = window_ports().menu();
    if (shown) menu.show(w->number);
    else menu.hide(w->number);
}
void show_tutorial(Game& g, bool opens) {
    enum { kNext = 1075, kText = 1081, kTitle, kPicture = 1130 };
    constexpr int32_t kIcons[] = {1112, 1121, 1128};
    constexpr const char* kIconFiles[] = {nullptr, "new_gebaeudemieten.spr", "new_stadtverwicon.spr", "new_arbeitsamt.spr", "new_rezeptneu.spr",
        "new_speisekarte.spr",
                                          "new_wohnhausicon.spr", "new_lupe.spr", "new_hq1icon.spr", "new_missionen.spr"};
    struct Step { bool has_adviser; uint8_t icons[3]; };
    constexpr Step kSteps[Player::Tasks::kTutorialEnd] = {{true, {}},  {true, {1}},     {true, {2}},  {true, {2, 3}},   {true, {2, 3}},
                                                          {false, {4}}, {false, {4}}, {false, {5}}, {true, {6, 7, 8}}, {true, {9}}};
    const int32_t number_of_step = g.player(0)->tasks()->tutorial_step();
    if (number_of_step >= Player::Tasks::kTutorialEnd) return close_tutorial(g);
    uint32_t number = 0;
    if (opens) {
        if (g.tutorial()) window_ports().menu().close(g.tutorial().get());
        g.tutorial() = window_ports().open(Window::MissionText, number);
    }
    gui::Window& w = *g.tutorial();
    const Step& step = kSteps[number_of_step];
    w.set_button_text(kNext, texts()[number_of_step == 0 ? text_id::kNextStep : text_id::kGoToStep]);
    w.set_text(kTitle, texts()[text_id::kFirstTutorialTitle + number_of_step]);
    w.set_text(kText, texts()[text_id::kFirstTutorialText + number_of_step]);
    window_ports().sound().tell_tutorial(number_of_step, false, true);
    for (int i = 0; i < 3; ++i) {
        if (!step.icons[i]) {
            w.hide_now(kIcons[i]);
            continue;
        }
        w.show(kIcons[i], true);
        w.set_picture(kIcons[i], kIconFiles[step.icons[i]]);
    }
    w.set_picture(kPicture, step.has_adviser ? "rb01_00.spr" : "rb03_00.spr");
    if (opens) show(number);
}

// ---- events ----------------------------------------------------------------------------------------------------------------------
void on_help_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    enum { kText = 1068, kOk = 1070, kClose = 8001 };
    if (note == gui::Note::Button) {
        if (id == kOk || id == kClose) close_dialog(game());
    } else if (note == gui::Note::Slider || note == gui::Note::SliderChanged) w.set_first_line(kText, int32_t(value)); // the scroll bar
}
void on_message_event(gui::Window&, int32_t id, gui::Note note, uint32_t) {
    constexpr int32_t kOk = 1070;
    if (note != gui::Note::Button || id != kOk) return;
    Game& g = game();
    dialog_owner(g)->notify(g.dialog_yes(), gui::Note::Answer, 1);
    close_dialog(g);
}
} // namespace pc2::sim
