// The lists of saved games, and loading one while the game runs.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <tuple>
#include "core/save_name.h"
#include "sim/messages.h"
#include "sim/lock.h"
#include "sim/new_list.h"
#include "sim/text_numbers.h"
#include "sim/view_saves.h"
#include "sim/view_town_internal.h"

namespace pc2::sim {
namespace {
constexpr const char *kSaves = "save\\games\\save_*.piz", *kAutosaves = "save\\games\\auto_*.piz";
constexpr int32_t kNewest = 0xff0000;                       // colour of a line
constexpr int32_t kRows = 13;
struct Elements { int32_t buttons, texts, scroll_bar; };
constexpr Elements kLoad{1092, 1107, 1122}, kSave{8029, 8042, 1122};

auto in_order(const SaveHead::Time& t) { return std::tie(t.year, t.month, t.day, t.hour, t.minute, t.second); }
ListEntry& entry(SaveListState& s, int32_t position) { return *s.games->at<ListEntry>(position); }

void show_games(gui::Window& w, SaveListState& s, const Elements& at, int32_t first) {
    const int32_t count = s.games->live;
    if (count <= kRows) first = 0;
    for (int32_t row = 0; row < std::min(count, kRows); ++row) {
        const ListEntry& e = entry(s, first + row);
        w.set_text(at.texts + row, e.text);
        w.set_text_colour(at.texts + row, e.extra);
        if (e.second) w.set_hint(at.buttons + row, e.second.get());
    }
}
void open_list(gui::Window& w, SaveListState& s, const Elements& at, bool with_new) {
    s.games = new_list();
    list_saved_games(*s.games, with_new);
    s.first = 0;
    if (with_new) {                                         // this page is filled again after every change
        for (int32_t row = kRows - 1; row > 0; --row) {     // the first line is always there
            w.show(at.buttons + row, true);
            w.show(at.texts + row, true);
            w.set_feels_mouse(at.texts + row, 0);
        }
        w.show(at.scroll_bar, true);
    }
    const int32_t count = s.games->live;
    if (count > kRows) set_scroll_bar(w, at.scroll_bar, count - kRows, 0, true);
    else {
        w.hide_now(at.scroll_bar);
        for (int32_t row = kRows - 1; row >= count; --row) {
            w.hide_now(at.buttons + row);
            w.hide_now(at.texts + row);
        }
    }
    show_games(w, s, at, s.first);
}
bool is_row(int32_t id, const Elements& at) { return id >= at.buttons && id < at.buttons + kRows; }
// The user presses a line with the right button: asks whether the game shall be deleted.
void ask_to_delete(Game& g, gui::Window& w, SaveListState& s, int32_t row) {
    s.chosen = s.first + row;
    const ListEntry& e = entry(s, s.chosen);
    if (!e.third || !town_view_ports().file_exists(e.third.get())) return;
    std::strcpy(s.to_delete, e.third.get());
    char text[256];
    std::snprintf(text, sizeof text, texts()[3], e.text);
    question(g, kDeleteGame, text_id::kDeleteGame, text, &w);
}
} // namespace

void delete_list_of_games(Ptr<List>& games) {
    if (!games) return;
    for (int32_t i = 0, n = games->live; i < n; ++i) if (auto* const e = games->at<Object>(i)) window_ports().remove(e);
    window_ports().remove(reinterpret_cast<Object*>(games.get()));
    games = nullptr;
}
bool has_saved_games() {
    return !town_view_ports().saved_games(kSaves).empty() || !town_view_ports().saved_games(kAutosaves).empty();
}
// The newest one gets another colour.
void add_saved_games(List& to, const char* first_pattern, const char* second_pattern) {
    TownViewPorts& ports = town_view_ports();
    ListEntry* newest = nullptr;
    SaveHead::Time newest_time;
    for (const char* const pattern : {first_pattern, second_pattern}) {
        if (!pattern) continue;
        const std::string directory(pattern, size_t(std::strrchr(pattern, '\\') + 1 - pattern));
        for (const std::string& name : ports.saved_games(pattern)) {
            const std::string path = directory + name;
            SaveHead head;
            if (!ports.read_head(path.c_str(), head)) continue;
            if (head.magic != SaveHead::kMagic) {
                to.add(new_entry(texts()[text_id::kInvalidSave], uint32_t(-1), texts()[text_id::kInvalidSaveHint]));
                continue;
            }
            char title[64], date[64], time[64], hint[512];
            std::snprintf(title, sizeof title, "%s", head.title);
            ports.format_date(head.saved_at, date, time);
            std::snprintf(hint, sizeof hint, "%s  -  %s\n%s:%d\n%s:%d/%d %d:%d\n%s %s %s", head.player, head.company, texts()[text_id::kNumberOfPlayers],
                head.companies, texts()[text_id::kGameTime], head.quarter + 1, head.year,
                          head.hour, head.minute, texts()[text_id::kSavedOn], date, time);
            auto* const copy = static_cast<char*>(host().allocate(uint32_t(path.size() + 1)));
            std::strcpy(copy, path.c_str());
            ListEntry* const e = new_entry(title, 0);
            ListEntry::set(e->third, copy);
            ListEntry::set(e->second, hint);
            if (!newest || in_order(newest_time) < in_order(head.saved_at)) {
                newest = e;
                newest_time = head.saved_at;
            }
            to.add(e);
            host().release(copy);
        }
    }
    if (newest) newest->extra = kNewest;
}
void list_saved_games(List& to, bool with_new) {
    if (with_new) to.add(new_entry(texts()[text_id::kNewSavedGame], uint32_t(-1), texts()[text_id::kNewSavedGameHint]));
    add_saved_games(to, with_new ? nullptr : kAutosaves, kSaves);
}

// ---- loading ----------------------------------------------------------------------------------------------------------------
void fill_load_game(gui::Window& w) {
    town_view_ports().at_end(w, TownViewPorts::Page::LoadGame);
    open_list(w, town_view_state().load, kLoad, false);
}
void end_load_game() { delete_list_of_games(town_view_state().load.games); }

bool load_saved_game(const char* path) {
    constexpr int32_t kStepMs = 3125;                       // the clock at normal speed
    TownViewPorts& ports = town_view_ports();
    ports.show_loading();
    ports.show_hourglass(true);
    TownViewPorts::Loading& file = ports.open_save(path);
    bool loaded = false;
    if (file.good()) {
        Game& g = game();
        ports.load_error() = nullptr;
        window_ports().sound().stop_statement();
        file.skip(sizeof(SaveHead));
        g.lock(true);
        window_ports().menu().drop_events();
        g.figures_lock().enter();
        loaded = file.load(g, ports.load_error()) && file.good();
        if (!loaded) g.clear();
        g.figures_lock().leave();
        g.clock().step_ms = kStepMs;
        g.unlock();
    }
    ports.close_save();
    ports.show_hourglass(false);
    end_loading();
    return loaded;
}

void on_load_game_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    enum { kHelp = 8000, kLeave = 8002 };
    Game& g = game();
    SaveListState& s = town_view_state().load;
    switch (note) {
    case gui::Note::Button:
        if (id == kHelp) help(g, "op_laden.txt", text_id::kLoadGame);
        else if (id == kLeave) ask_to_leave_program(g);
        else if (is_row(id, kLoad)) {
            for (int32_t row = 0; row < kRows; ++row) w.press(kLoad.buttons + row, false);
            s.chosen = s.first + id - kLoad.buttons;
            const ListEntry& e = entry(s, s.chosen);
            if (e.third && town_view_ports().file_exists(e.third.get())) question(g, kLoadChosenGame, text_id::kLoadGame, texts()[text_id::kReallyLoadGame]);
        }
        break;
    case gui::Note::RightButtonDown: if (is_row(id, kLoad)) ask_to_delete(g, w, s, id - kLoad.buttons); break;
    case gui::Note::Slider: if (id == kLoad.scroll_bar) s.first = int32_t(value) / kSliderStep; break;
    case gui::Note::SliderChanged: if (id == kLoad.scroll_bar) show_games(w, s, kLoad, int32_t(value) / kSliderStep); break;
    case gui::Note::Answer:
        if (id == kLeaveProgram) leave_program(g);
        else if (id == kDeleteGame) {
            if (!town_view_ports().remove_file(s.to_delete)) break;
            end_load_game();
            fill_load_game(w);
        } else if (id == kLoadChosenGame) {
            const ListEntry& e = entry(s, s.chosen);
            if (!e.third) break;
            if (!town_view_ports().load_game(e.third.get())) {
                show_message(g, kLoadFailed, texts()[text_id::kLoadGame], town_view_ports().load_error().get(), nullptr);
                break;
            }
            tell_main_window(g, kRestaurantsHaveChanged, 1);
            constexpr int32_t kMessageMs = 7000;
            g.messages().show(address_of(g.main_window().get()), kMessageMs);
        }
        break;
    default: break;
    }
}

// ---- saving -----------------------------------------------------------------------------------------------------------------
void fill_save_game(gui::Window& w) {
    town_view_ports().at_end(w, TownViewPorts::Page::SaveGame);
    open_list(w, town_view_state().save, kSave, true);
}
void end_save_game() { delete_list_of_games(town_view_state().save.games); }

int32_t first_free_save() {
    for (int32_t number = 0;; ++number) {
        char path[260];
        std::snprintf(path, sizeof path, "save\\games\\save_%03d.piz", number);
        if (!town_view_ports().file_exists(path)) return number;
    }
}
static void ask_for_name(Game& g, const ListEntry& e) {
    char name[64];
    std::snprintf(name, sizeof name, "%s", e.text);
    ask_for_text(g, true, kSaveGame, texts()[text_id::kSaveGame], texts()[text_id::kEnterNameOfGame], name, kNoAnswer, nullptr, 0);
}
static int32_t slot_of(std::string_view path) {
    return save_slot(path.substr(path.rfind('\\') + 1));
}
static void save_as(Game& g, gui::Window& w, SaveListState& s, const char* title) {
    TownViewState& state = town_view_state();
    const char* const path = entry(s, s.chosen).third.get();
    const int32_t number = path ? slot_of(path) : first_free_save();
    if (number < 0 || !g.save_to(title, number)) {
        refuse(g, kAttention, text_id::kGameNotSaved);
        return;
    }
    state.last_save = number;
    std::strcpy(state.last_title, title);
    end_save_game();
    fill_save_game(w);
}
// The key for a quick save: again as the last time, or the page for it.
void save_again() {
    constexpr int32_t kSavePage = 2;
    Game& g = game();
    TownViewState& state = town_view_state();
    if (state.last_save != -1) {
        g.save_to(state.last_title, state.last_save);
        return;
    }
    change_view(g, Game::SystemView, 0);
    open_page_number(g, Game::SystemView, kSavePage);
}
void on_save_game_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    enum { kHelp = 8000, kLeave = 8002 };
    Game& g = game();
    SaveListState& s = town_view_state().save;
    switch (note) {
    case gui::Note::Button:
        if (id == kHelp) help(g, "op_speichern.txt", text_id::kSaveGame);
        else if (id == kLeave) ask_to_leave_program(g);
        else if (is_row(id, kSave)) {
            for (int32_t row = 0; row < kRows; ++row) w.press(kSave.buttons + row, false);
            s.chosen = s.first + id - kSave.buttons;
            const ListEntry& e = entry(s, s.chosen);
            if (e.third && slot_of(e.third.get()) < 0) refuse(g, kAttention, text_id::kGameNotSaved);
            else if (e.third && town_view_ports().file_exists(e.third.get())) question(g, kReplaceGame, text_id::kSaveGame, texts()[text_id::kReallyReplaceGame]);
            else ask_for_name(g, e);
        }
        break;
    case gui::Note::RightButtonDown: if (is_row(id, kSave)) ask_to_delete(g, w, s, id - kSave.buttons); break;
    case gui::Note::Slider: if (id == kSave.scroll_bar) s.first = int32_t(value) / kSliderStep; break;
    case gui::Note::SliderChanged: if (id == kSave.scroll_bar) show_games(w, s, kSave, int32_t(value) / kSliderStep); break;
    case gui::Note::Answer:
        if (id == kLeaveProgram) leave_program(g);
        else if (id == kReplaceGame) ask_for_name(g, entry(s, s.chosen));
        else if (id == kSaveGame) save_as(g, w, s, from_address<const char>(value));
        else if (id == kDeleteGame && town_view_ports().remove_file(s.to_delete)) {
            end_save_game();
            fill_save_game(w);
        }
        break;
    default: break;
    }
}
} // namespace pc2::sim
