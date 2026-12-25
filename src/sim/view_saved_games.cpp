// Lists of saved games: in the main menu, and in the game after a lost mission.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include "sim/game.h"
#include "sim/game_windows.h"
#include "sim/gui_menu.h"
#include "sim/host.h"
#include "sim/menu_windows.h"
#include "sim/new_list.h"
#include "sim/texts.h"
#include "sim/view_saves.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
constexpr int32_t kLine = 100;                              // the scroll bar counts in hundredths of a line
enum { kTitle = 1088, kSubtitle, kScrollBar = 1122 };
// Where a window has its lines, and what is kept while it is open.
struct GameList {
    int32_t rows, buttons, lines;                           // ids of the first ones
    Ptr<List>& games;                                       // of ListEntry: the name, when it was saved, the file
    int32_t& first;

    int32_t button_row(int32_t id) const { return id >= buttons && id < buttons + rows ? id - buttons : -1; }
    const ListEntry& game_at(int32_t row) const { return *games->at<ListEntry>(first + row); }

    void show(gui::Window& w, int32_t from) const {
        const int32_t count = std::min(games->live, rows);
        if (games->live <= rows) from = 0;
        for (int32_t i = 0; i < count; ++i) {
            const auto& game = *games->at<ListEntry>(from + i);
            w.set_text_colour(lines + i, game.extra);
            w.set_text(lines + i, game.text);
            if (game.second) w.set_hint(buttons + i, game.second.get());
        }
    }
    void fill(gui::Window& w, uint32_t end_function) const {
        constexpr int kLoad = 223, kChoose = 445, kNoGames = 446;       // phrases
        w.end_function = end_function;
        w.end_argument = 0;
        w.set_text(kTitle, texts()[kLoad]);
        w.set_text(kSubtitle, texts()[kChoose]);
        games = new_list();
        first = 0;
        list_saved_games(*games, false);
        // With a single game the original adds the line for none as well, but its row is hidden.
        const int32_t count = games->live, others = count - 1;
        if (others >= rows) {
            w.set_range(kScrollBar, 0, (count - rows) * kLine, true);
            w.set_value(kScrollBar, 0);
            w.follow_slider(kScrollBar, true);
        } else {
            w.hide_now(kScrollBar);
            for (int32_t i = rows - 1; i > std::max(others, 0); --i) {
                w.hide_now(buttons + i);
                w.hide_now(lines + i);
            }
            if (others <= 0) {
                auto* const nothing = static_cast<ListEntry*>(host().allocate(sizeof(ListEntry)));
                nothing->create(texts()[kNoGames], uint32_t(-1), 0);
                games->add(nothing);
            }
        }
        show(w, first);
    }
    void scroll(gui::Window& w, gui::Note note, uint32_t value) const {
        if (note == gui::Note::Slider) first = int32_t(value) / kLine;
        else if (note == gui::Note::SliderChanged) show(w, int32_t(value) / kLine);
    }
    // False: this line is no game.
    bool choose(gui::Window& w, int32_t row) const {
        const ListEntry& game = game_at(row);
        if (!game.third) {
            w.press(buttons + row, false);
            return false;
        }
        std::strcpy(menu_ports().settings().saved_game, game.third.get());
        return true;
    }
    void forget() const {
        if (!games) return;
        for (int32_t i = 0, n = games->live; i < n; ++i) if (auto* const line = games->at<Object>(i)) window_ports().remove(line);
        window_ports().remove(reinterpret_cast<Object*>(games.get()));
        games = nullptr;
    }
};
GameList in_menu() { return {13, 1092, 1107, menu_ports().state().games, menu_ports().state().first_game}; }
GameList in_view() { return {19, 2100, 2000, menu_ports().state().games_in_view, menu_ports().state().first_game_in_view}; }

// The question of the game (see ask()) without a game. The answer is a note of its own, with 0 or 1 as id.
void ask_in_menu(gui::Window& owner, int32_t reply, const char* title, const char* text) {
    enum { kQuestionTitle = 1069, kText = 1071, kNo, kYes };
    constexpr int32_t kEnter = 13, kEscape = 27;
    MenuState& s = menu_ports().state();
    s.question_owner = &owner;
    s.question_reply = reply;
    uint32_t number;
    gui::Window& w = *window_ports().open(Window::ConfirmEndGame, number);
    w.handler = menu_ports().question_handler();
    w.set_text(kQuestionTitle, title);
    w.set_text(kText, text);
    w.set_text_overflow(kText, 2);
    w.add_hotkey(kYes, kEnter);
    w.add_hotkey(kNo, kEscape);
    window_ports().menu().show(int32_t(number));
}
} // namespace

void on_menu_question_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    enum { kNo = 1072, kYes };
    if (note != gui::Note::Button || (id != kNo && id != kYes)) return;
    MenuState& s = menu_ports().state();
    s.question_owner->notify(id == kYes, gui::Note(s.question_reply), 0);
    window_ports().menu().close(&w);
}

void fill_start_load_game(gui::Window& w) { in_menu().fill(w, menu_ports().end_of_saved_games(false)); }
void fill_load_game_screen(gui::Window& w) { in_view().fill(w, menu_ports().end_of_saved_games(true)); }
void forget_saved_games() { in_menu().forget(); }
void forget_saved_games_in_view() { in_view().forget(); }

void on_start_load_game_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    const GameList list = in_menu();
    const int32_t row = list.button_row(id);
    MenuState& s = menu_ports().state();
    if (note == gui::Note(kDeleteGame)) {                   // the answer to the question below
        if (id != 1 || !menu_ports().delete_file(s.game_to_delete)) return;
        forget_saved_games();
        fill_start_load_game(w);
    } else if (note == gui::Note::RightButtonDown && row >= 0) {
        constexpr int kDelete = 2, kAreYouSure = 3;         // phrases
        const ListEntry& game = list.game_at(row);
        if (!game.third) return;
        std::strcpy(s.game_to_delete, game.third.get());
        char question[512];
        std::snprintf(question, sizeof question, texts()[kAreYouSure], game.text);
        ask_in_menu(w, kDeleteGame, texts()[kDelete], question);
    } else if (note == gui::Note::Button && row >= 0) {
        if (list.choose(w, row)) menu_ports().next_page() = MenuPage::PlaySavedGame;
    } else if (id == kScrollBar) list.scroll(w, note, value);
}
void on_load_game_screen_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    constexpr int32_t kBack = 1123;
    const GameList list = in_view();
    const int32_t row = list.button_row(id);
    if (note == gui::Note::Button) {
        if (id == kBack) change_view(game(), result_view::kPoints, 0);
        else if (row >= 0 && list.choose(w, row)) change_view(game(), result_view::kPlaySavedGame, 0);
    } else if (id == kScrollBar) list.scroll(w, note, value);
}
} // namespace pc2::sim
