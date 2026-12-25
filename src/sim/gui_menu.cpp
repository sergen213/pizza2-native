// The window system: its windows, the pictures and fonts that they share, and drawing. Input: gui_menu_input.cpp.
#include "sim/gui_menu.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>
#include "sim/gui_cursor.h"
#include "sim/gui_tooltip.h"
#include "sim/gui_window.h"
#include "sim/host.h"
#include "sim/rounding.h"

namespace pc2::sim::gui {
// ---- windows -------------------------------------------------------------------------------------------------------
int32_t MenuSystem::new_place(int32_t& number) {
    windows_changed = 1;
    int32_t place = 0;
    {
        const Locked all(*lock);
        number = next_number++;
        while (place < count && windows[place]) ++place;
        if (place < count) return place;
    }
    if (place == kWindows) {
        ports().report("To many windows created. Please delete unused windows or change define 'MAX_MENUS' in 'menu_all.h'");
        return -1;
    }
    ++count;
    return place;
}
template <class Create> uint32_t MenuSystem::open_window(Create create) {
    const Locked all(*lock);
    int32_t number;
    const int32_t place = new_place(number);
    auto* const w = static_cast<Window*>(host().allocate(sizeof(Window)));
    create(*w);
    windows[place] = w;
    w->number = number;
    return uint32_t(number);
}
uint32_t MenuSystem::open(const Rect& place, uint32_t new_handler) {
    return open_window([&](Window& w) { w.create_plain(*this, *context, place, new_handler); });
}
uint32_t MenuSystem::open_box(const Rect& place, uint32_t new_handler) {
    return open_window([&](Window& w) { w.create_box(*this, *context, place, new_handler, box_border, box.background); });
}
uint32_t MenuSystem::open(int32_t x, int32_t y, const char* sprite_file, uint32_t new_handler) {
    return open_window([&](Window& w) { w.create_with_sprite(*this, *context, sprite_file, x, y, new_handler); });
}
uint32_t MenuSystem::open(const char* image_file, uint32_t new_handler) {
    return open_window([&](Window& w) { w.create_with_image(*this, *context, image_file, new_handler); });
}
Window* MenuSystem::find(int32_t number, int32_t* position) const {
    for (int32_t i = 0; i < count; ++i) {
        if (!windows[i] || windows[i]->number != number) continue;
        if (position) *position = i;
        return windows[i].get();
    }
    if (position) *position = -1;
    return nullptr;
}
bool MenuSystem::has(const Window* w) const { return std::find(windows, windows + count, Ptr<Window>(const_cast<Window*>(w))) != windows + count; }
void MenuSystem::close(Window* w) {
    if (!has(w)) return;
    if (w->shown) {
        w->set_shown(0);
        deliver();
        if (!has(w)) return;                                // one of the handlers has closed it. The original deletes it a second time
    }
    {
        const Locked all(*lock);
        forget_window(w);
        int32_t place;
        find(w->number, &place);
        std::copy(windows + place + 1, windows + count, windows + place);
        windows[--count] = {};
        drop_events_of(w);
        delete_window(w);
    }
    drop_unused_pictures();
    windows_changed = draws_all = changed_all = 1;
}
void MenuSystem::show(int32_t number) {
    Window* const w = find(number);
    if (!w || w->shown) return;
    w->set_shown(1);
    windows_changed = 1;
    changed_part(w->area);
}
void MenuSystem::hide(int32_t number) {
    Window* const w = find(number);
    if (!w || !w->shown) return;
    changed_part(w->area);
    windows_changed = 1;
    w->set_shown(0);
    if (hover_window.get() == w && hover_element) {
        hover_element->message(Message::MouseLeave, 0, address_of(&leave_point));
        mouse_element = {};
        mouse_window = {};
    }
    forget_window(w);
}
void MenuSystem::put_to_back(int32_t number) {
    const Locked all(*lock);
    int32_t place;
    if (!find(number, &place) || place == 0) return;
    std::rotate(windows, windows + place, windows + place + 1);
    for (int32_t i = 0; i < count; ++i) if (windows[i]) windows[i]->forget_copy();
    windows_changed = 1;
}
void MenuSystem::put_to_front(int32_t number) {
    const Locked all(*lock);
    int32_t place;
    if (!find(number, &place) || place == count - 1) return;
    std::rotate(windows + place, windows + place + 1, windows + count);
    for (int32_t i = 0; i < count; ++i) if (windows[i]) windows[i]->forget_copy();
    windows_changed = 1;
}
void MenuSystem::end_hint() {
    if (hint_window && hint_element && hint_element->reports_hover) hint_window->notify(hint_element->id, Note::HoverLeave);
}
void MenuSystem::forget_window(Window* w) {
    if (keyboard && keyboard->window.get() == w) keyboard = {};
    if (hover_window.get() == w) {
        hover_window = {};
        hover_element = {};
    }
    if (mouse_window.get() == w) {
        mouse_window = {};
        mouse_element = {};
    }
    if (hint_window.get() == w) {
        end_hint();
        hide_hint();
        hint_element = {};
        hint_window = {};
    }
    if (repeat_window.get() == w) {
        repeat_element = {};
        repeat_left = 0;
    }
    if (modal.get() == w) modal = {};
}
void MenuSystem::forget_element(Element* e) {
    if (hover_element.get() == e) {
        hover_window = {};
        hover_element = {};
    }
    if (mouse_element.get() == e) {
        mouse_window = {};
        mouse_element = {};
    }
    if (hint_element.get() == e) {
        end_hint();
        hide_hint();
        hint_element = {};
        hint_window = {};
    }
    if (repeat_element.get() == e) {
        repeat_element = {};
        repeat_left = 0;
    }
}
void MenuSystem::set_background(Image* i) {
    drop_background();
    background = i;
    windows_changed = 1;
    changed_whole();
}
void MenuSystem::drop_background() {
    if (!background) return;
    const Locked all(*lock);
    drawing().destroy(background.get());
    background = {};
}

// ---- the message box -----------------------------------------------------------------------------------------------
void MenuSystem::answer_box(Window& w, int32_t id, Note note) {
    if (note != Note::Button) return;
    w.menu->box_is_answered = 1;
    w.menu->box_answer = id;
}
int32_t MenuSystem::ask(const char* text, std::span<const char* const> buttons) {
    constexpr int32_t kFirstButton = 1000, kEnter = 13, kEscape = 27, kButtonMargin = 20;
    Font* const font = load_font(box.font.get());
    if (!font || box_is_open == 1) return -1;
    box_is_open = 1;
    std::vector<std::string> lines;
    for (const char* line = text; *line || lines.empty();) {
        const char* const end = std::strchr(line, '\n');
        lines.emplace_back(line, end ? size_t(end - line) : std::strlen(line));
        if (!end) break;
        line = end + 1;
        if (!*line) lines.emplace_back();
    }
    const auto number = int32_t(buttons.size()), line_height = font->line_height();
    const double line_count = double(lines.size());
    const int32_t box_height = truncate((line_count + 1.6) * line_height);
    int32_t box_width = 0;
    for (const std::string& line : lines) box_width = std::max(box_width, drawing().width(*font, line.c_str()));
    for (const char* b : buttons) box_width = std::max(box_width, (drawing().width(*font, b) + kButtonMargin) * number);
    box_is_answered = 0;
    const uint32_t window_number = open_box({(width - box_width) >> 1, (height - box_height) >> 1, box_width, box_height}, ports().box_handler());
    Window& w = *find(int32_t(window_number));
    for (int32_t i = 0; i < int32_t(lines.size()); ++i) {
        w.add_text(i, 0, 0, box.font.get(), lines[size_t(i)].c_str());
        w.centre(i, truncate((i + 0.3) * line_height));
        w.tell(i, Kind::Text, Message::SetColour, int32_t(box.text_colour));
    }
    const int32_t button_y = truncate((line_count + 0.6) * line_height);
    std::vector<int32_t> widths(buttons.size());
    for (int32_t i = 0; i < number; ++i) {
        const int32_t id = kFirstButton + i;
        w.add_text_button(id, 0, button_y, box.font.get(), buttons[size_t(i)], false, nullptr);
        w.tell(id, Kind::TextButton, Message::SetColour, int32_t(box.button_colour));
        w.tell(id, Kind::TextButton, Message::SetHoverColour, int32_t(box.button_hover_colour));
        w.tell(id, Kind::TextButton, Message::SetActiveColour, int32_t(box.button_active_colour));
        int32_t button_height;
        w.size_of(id, widths[size_t(i)], button_height);
    }
    if (number == 1) w.centre(kFirstButton, button_y);
    else for (int32_t i = 0; i < number; ++i) ports().move(w, kFirstButton + i, (box_width / number - widths[size_t(i)]) / 2 + i * (box_width / number), button_y);
    if (number == 1 || number == 2) {
        w.add_hotkey(kFirstButton, kEnter);
        w.add_hotkey(kFirstButton + number - 1, kEscape);
    }
    show(int32_t(window_number));
    modal = &w;
    while (!box_is_answered && !ports().is_ending()) {
        run_once(false);
        ports().wait_for_input(10);
    }
    modal = {};
    close(&w);
    box_is_open = 0;
    release_font(font);
    return box_answer - kFirstButton;
}

// "NAME": NAME_00.spr to NAME_07.spr
bool MenuSystem::load_box_border(const char* name) {
    const auto drop = [this](int32_t parts) {
        for (Ptr<Sprite>& s : std::span(box_border).first(size_t(parts))) {
            if (s) drawing().destroy(s.get());
            s = {};
        }
    };
    drop(Window::BorderParts);
    for (int32_t i = 0; i < Window::BorderParts; ++i) {
        char file[260];
        std::snprintf(file, sizeof file, "%s_%02d.spr", name, i);
        bool found;
        box_border[i] = drawing().load_sprite(file, *context, *archives, found);
        if (found) continue;
        drop(i + 1);
        return false;
    }
    return true;
}

// ---- pictures and fonts ---------------------------------------------------------------------------------------------
namespace {
// "DIR\Name.spr" -> "NAME.SPR", at most 63 characters
void short_name(const char* file, char (&to)[64]) {
    if (const char* const slash = std::strrchr(file, '\\')) file = slash + 1;
    std::strncpy(to, file, 63);
    to[63] = 0;
    for (char& c : to) if (c >= 'a' && c <= 'z') c = char(c - 32);
}
} // namespace
bool MenuSystem::picture_position(const char* name, int32_t& position) const {
    const PictureEntry* const begin = pictures.get();
    const PictureEntry* const found = std::lower_bound(begin, begin + picture_count, name, [](const PictureEntry& p, const char* n) { return std::strcmp(p.picture.name, n) < 0; });
    position = int32_t(found - begin);
    return position < picture_count && std::strcmp(found->picture.name, name) == 0;
}
bool MenuSystem::load_picture(const char* file, bool required, PictureRef& to) {
    constexpr int32_t kMoreRoom = 100;
    char name[64];
    short_name(file, name);
    int32_t position;
    if (picture_position(name, position)) ++pictures[position].users;
    else {
        bool found;
        Sprite* const sprite = drawing().load_sprite(file, *context, *archives, found);
        if (!found) {
            if (!required) {
                drawing().destroy(sprite);
                return false;
            }
            ports().report("Unable to load sprite '%s' !", file);
        }
        if (picture_count >= picture_room) {
            auto* const more = static_cast<PictureEntry*>(host().allocate(uint32_t(picture_room + kMoreRoom) * sizeof(PictureEntry)));
            if (picture_count > 0) {
                std::copy_n(pictures.get(), picture_count, more);
                host().release(pictures.get());
            }
            pictures = more;
            picture_room += kMoreRoom;
        }
        std::copy_backward(&pictures[position], &pictures[picture_count], &pictures[picture_count + 1]);
        ++picture_count;
        PictureEntry& p = pictures[position];
        p.users = 1;
        p.picture.sprite = sprite;
        std::strcpy(p.picture.name, name);
    }
    to.sprite = pictures[position].picture.sprite;
    std::strcpy(to.name, name);
    return true;
}
void MenuSystem::release_picture(const char* name) {        // it stays until drop_unused_pictures()
    int32_t position;
    if (picture_position(name, position)) --pictures[position].users;
}
const MenuSystem::PictureEntry* MenuSystem::find_picture(const char* name) const {
    int32_t position;
    return picture_position(name, position) ? &pictures[position] : nullptr;
}
void MenuSystem::drop_unused_pictures() {
    for (int32_t i = 0; i < picture_count; ++i) {
        int32_t end = i;
        for (; end < picture_count && !pictures[end].users; ++end) if (pictures[end].picture.sprite) drawing().destroy(pictures[end].picture.sprite.get());
        if (end == i) continue;
        std::copy(&pictures[end], &pictures[picture_count], &pictures[i]);
        picture_count -= end - i;
    }
}
Font* MenuSystem::load_font(const char* file) {
    std::string font_file = file;
    if (const size_t end = font_file.rfind('.'); end != std::string::npos) font_file.resize(end);
    font_file += ".fnt";
    char name[64];
    short_name(font_file.c_str(), name);
    FontEntry* entry = fonts.get();
    while (entry && std::strcmp(entry->name, name) != 0) entry = entry->next.get();
    if (!entry) {
        Font* const font = drawing().load_font(font_file.c_str(), *context, *archives);
        if (!font) return nullptr;
        entry = static_cast<FontEntry*>(host().allocate(sizeof(FontEntry)));
        *entry = {};
        std::strcpy(entry->name, name);
        entry->font = font;
        entry->next = fonts;
        fonts = entry;
    }
    ++entry->users;
    return entry->font.get();
}
void MenuSystem::release_font(Font* font) {
    Ptr<FontEntry>* link = &fonts;
    while (*link && (*link)->font.get() != font) link = &(*link)->next;
    FontEntry* const entry = link->get();
    if (!entry || --entry->users) return;
    *link = entry->next;
    if (entry->font) drawing().destroy(entry->font.get());
    host().release(entry);
}
void MenuSystem::drop_fonts() {
    while (FontEntry* const entry = fonts.get()) {
        fonts = entry->next;
        if (entry->font) drawing().destroy(entry->font.get());
        host().release(entry);
    }
}

// ---- drawing ------------------------------------------------------------------------------------------------------------
static bool is_empty(const Rect& r) { return r.left == kNoWhere; }
static Rect around(const Rect& a, const Rect& b) { return {std::min(a.left, b.left), std::min(a.top, b.top), std::max(a.right, b.right), std::max(a.bottom, b.bottom)}; }
static std::mutex g_changed;                                // of MenuSystem::changed, as the map is drawn on another thread. The original can forget a part
void MenuSystem::changed_part(const Rect& r) {
    const std::lock_guard lock(g_changed);
    changed = is_empty(changed) ? r : around(changed, r);
}
static Rect take_changed(Rect& changed) {
    const std::lock_guard lock(g_changed);
    const Rect r = changed;
    changed.left = kNoWhere;
    return r;
}
static bool has_changes(const Rect& changed) {
    const std::lock_guard lock(g_changed);
    return !is_empty(changed);
}
void MenuSystem::changed_whole() { changed_part({0, 0, width, height}); }
void MenuSystem::show_hint(const char* text, int32_t x, int32_t y) {
    hint_was_shown = 1;
    if (tooltip->is_shown) return;
    tooltip->show(x == kNoWhere ? hint_x + mouse_x : x, y == kNoWhere ? hint_y + mouse_y : y, {width, height}, text);
    draws_all = 1;
}
void MenuSystem::hide_hint() {
    if (!tooltip->is_shown) return;
    const Rect place = tooltip->area();
    tooltip->hide();
    changed_part(place);
}
void MenuSystem::draw(Context& to) {
    Drawing& d = drawing();
    cursor_was_erased = ports().erase_cursor(*cursor, to, cursor_area);
    drawn.left = kNoWhere;
    const bool everything = changed_all || reserved_83e4;
    bool draws = everything;                                // from here on every window that lies on something new is drawn again
    if (everything) {
        changed_all = 0;
        if (background) d.draw(*background, to, 0, 0);
        else if (is_full_screen) d.clear(to);
        else if (screen_image) d.clear(*screen_image);
        draws_all = 0;
    } else if (const Rect part = take_changed(changed); !is_empty(part)) {
        draws = true;
        drawn = part;
        if (background) d.draw_part(*background, to, part);
    }
    for (int32_t i = 0; i < count; ++i) {
        Window* const w = windows[i].get();
        if (!w || !w->shown) continue;
        const bool has_changed = w->changed_all || !is_empty(w->changed);
        if (everything) drawn = {0, 0, width, height};
        else if (has_changed) {
            const Rect r = w->changed_area();
            drawn = !draws || is_empty(drawn) ? r : around(drawn, r);
            draws = true;
        } else {
            const Rect& a = w->area;
            if (!draws || is_empty(drawn) || drawn.left >= a.right || drawn.right <= a.left || drawn.top >= a.bottom || drawn.bottom <= a.top) continue;
        }
        if (!is_empty(drawn)) w->redraw(drawn, false);
        w->draw(to);
    }
    if (tooltip->has_changed) drawn = around(drawn, tooltip->area());
    const Size screen = d.screen_size();
    d.set_clip(to, {0, 0, screen.width, screen.height});
    tooltip->draw(to);
    ports().draw_cursor(*cursor, to);
}
void MenuSystem::draw_if_changed() {
    if (hint_element && !hint_was_shown && hint_time < ports().milliseconds() && !tooltip->is_shown) {
        if (const char* const text = hint_element->hint.get()) show_hint(text);
        hint_time = uint32_t(-1);
        hint_was_shown = 1;
    }
    const Locked all(*lock);
    bool has_changed = draws_all || has_changes(changed);
    for (int32_t i = 0; i < count && !has_changed; ++i) {
        const Window* const w = windows[i].get();
        has_changed = w && w->shown && (w->changed_all || !is_empty(w->changed));
    }
    if (has_changed && count > 0) ports().present(*this);
}
void MenuSystem::take_screen(Image& to) {
    const Locked all(*lock);
    ports().begin_picture(*this);
    drawing().take_from(to, *context, 0, 0);
}
Sprite* MenuSystem::load_cursor(const char* file) {
    drop_cursor();
    bool found;
    Sprite* const sprite = drawing().load_sprite(file, *context, *archives, found);
    if (found) cursor_sprite = sprite;
    else drawing().destroy(sprite);
    return cursor_sprite.get();
}
void MenuSystem::show_cursor(bool now, int32_t dx, int32_t dy) {
    if (now && cursor_sprite) cursor->show(*cursor_sprite, dx, dy);
    else cursor->hide();
}
void MenuSystem::drop_cursor() {
    cursor->hide();
    if (cursor_sprite) drawing().destroy(cursor_sprite.get());
    cursor_sprite = {};
}
} // namespace pc2::sim::gui
