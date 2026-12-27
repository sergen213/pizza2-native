// The letters at the lower edge of the town.
#include "sim/messages.h"
#include <cstring>
#include <string>
#include "sim/city.h"
#include "sim/game.h"
#include "sim/gui_menu.h"
#include "sim/gui_tooltip.h"
#include "sim/gui_window.h"
#include "sim/host.h"
#include "sim/sound.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
MessagePorts* g_ports = nullptr;
constexpr int32_t kAppearsAt = 600, kMostMessages = 9, kHintWidth = 300;
constexpr const char* kPictures[][2] = {                                // read, new
    {"BRIEFBUTTONS_ALLGEM_00", "BRIEFBUTTONS_ALLGEM_00"}, {"BRIEFBUTTONS_MISSION_AKTIV_00", "BRIEFBUTTONS_MISSION_00"},
    {"BRIEFBUTTONS_FILIALE_00", "BRIEFBUTTONS_FILIALE_00"}, {"BRIEFBUTTONS_STADT_00", "BRIEFBUTTONS_STADT_00"},
    {"BRIEFBUTTONS_ANGRIFF_00", "BRIEFBUTTONS_ANGRIFF_00"}, {"BRIEFBUTTONS_WARNUNG_00", "BRIEFBUTTONS_WARNUNG_00"},
    {"BRIEFBUTTONS_MISSION_AKTIV_00", "BRIEFBUTTONS_MISSION_00"},
};
// It arrives after a second. Rounded only once: letters that are not shown have an accidental target, which may be large.
float speed_to(int32_t target, float x) { return float(-(double(x) - target)); }
gui::Window& window_at(uint32_t address) { return *from_address<gui::Window>(address); }
int32_t number_of(const Building* b) {
    return game().city(game().current_city())->buildings().position_of(address_of(b));
}
} // namespace
void set_message_ports(MessagePorts& p) { g_ports = &p; }

void Messages::create() {
    all().create(0);
    first_x() = 290;
    y() = 557;
    distance() = 32;
    window() = 0;
    shown() = false;
}
void Messages::destroy() {
    for (int32_t i = 0, n = all().live; i < n; ++i) host().release(all().at<Message>(i));
    all().clear();
    all().destroy();
}
void Messages::clear() {
    hide(true);
    for (int32_t i = 0, n = all().live; i < n; ++i) host().release(all().at<Message>(i));
    all().clear();
}
void Messages::save(Writer& w) {
    const int32_t n = all().live;
    w.put(n);
    for (int32_t i = 0; i < n; ++i) {
        int32_t id = 0;
        const auto* const m = from_address<Message>(all().find(i, &id));
        w.put(id);
        w.put(m->bytes);
        w.write(m, uint32_t(m->bytes));
    }
}
void Messages::load(Reader& r) {
    clear();
    const auto n = r.get<int32_t>();
    if (n > kMostSavedEntries) return r.fail();
    for (int32_t i = 0; i < n; ++i) {
        const auto id = r.get<int32_t>();
        const auto bytes = r.get<uint32_t>();
        if (bytes < sizeof(Message)) return r.fail();
        auto* const m = static_cast<Message*>(host().allocate(bytes));
        r.read(m, bytes);
        all().add(address_of(m), id);
    }
}

int32_t Messages::tell(int32_t statement, MessageKind kind, int32_t value, int32_t value_2, Building* building, bool stays, const char* title,
    const char* text) {
    Sound& sound = window_ports().sound();
    sound.play_message(int32_t(kind));                      // and once more in add()
    sound.play_statement(statement);
    return add(statement, kind, value, value_2, building, stays, title, text);
}
int32_t Messages::add(int32_t statement, MessageKind kind, int32_t value, int32_t value_2, Building* building, bool stays, const char* title,
    const char* text) {
    Sound& sound = window_ports().sound();
    sound.play_message(int32_t(kind));
    sound.play_statement(statement);
    const size_t length = std::strlen(text) + 1;
    const auto bytes = uint32_t(offsetof(Message, text) + length + 3);
    auto& m = *static_cast<Message*>(host().allocate(bytes));
    std::memcpy(m.text, text, length);
    const size_t shown_title = strnlen(title, Message::kTitle);         // without an end when it is too long: the text follows then
    std::memcpy(m.title, title, shown_title);
    std::memset(m.title + shown_title, 0, Message::kTitle - shown_title);
    m.bytes = int32_t(bytes);
    m.kind = kind;
    m.stays = stays;
    m.was_read = false;
    m.element = Message::kNoElement;
    m.x = -1;
    m.owner = this;
    m.values[0] = value;
    m.values[1] = value_2;
    m.building = building ? number_of(building) : Message::kNoBuilding;
    m.statement = statement;
    m.tag = 0;
    const int32_t id = all().add(&m);
    if (!shown()) {
        while (all().live > kMostMessages && remove_oldest()) {}
        return id;
    }
    int32_t x = 0, element;
    while ((element = free_element(x)) < 0) if (!remove_oldest()) return -1;
    add_element(m, element, kAppearsAt);
    m.target_x = x;
    m.speed = speed_to(x, m.x);
    return id;
}
bool Messages::remove(int32_t number, bool even_if_it_stays) {
    auto* const m = all().at<Message>(number);
    if (!m || (m->stays && !even_if_it_stays)) return false;
    if (m->element != Message::kNoElement) {
        window_at(window()).remove(m->element);
        for (int32_t i = 0, n = all().live; i < n; ++i) {               // those behind it move up
            auto* const other = all().at<Message>(i);
            if (!other || other->target_x <= m->target_x) continue;
            other->target_x -= distance();
            other->speed = speed_to(other->target_x, other->x);
        }
    }
    all().remove_item(address_of(m));
    host().release(m);
    return true;
}
bool Messages::remove_oldest() {
    for (int32_t i = 0, n = all().live; i < n; ++i) if (!all().at<Message>(i)->stays) { remove(i, false); return true; }
    return false;
}
void Messages::mark_as_read(int32_t number) {
    auto* const m = all().at<Message>(number);
    if (!m || m->was_read) return;
    m->was_read = true;
    if (m->element == Message::kNoElement) return;
    window_at(window()).remove(m->element);                      // another picture
    add_element(*m, m->element, int32_t(m->x));
}
void Messages::set_tag(int32_t number, int32_t tag) {
    if (auto* const m = all().at<Message>(number)) m->tag = tag;
}
Message* Messages::with_element(int32_t element, int32_t& number) {
    for (int32_t i = 0, n = all().live; i < n; ++i) {
        int32_t id = 0;
        auto* const m = from_address<Message>(all().find(i, &id));
        if (m && m->element == element) { number = id; return m; }
    }
    return nullptr;
}
Message* Messages::with_tag(int32_t tag) {
    for (int32_t i = 0, n = all().live; i < n; ++i) if (auto* const m = all().at<Message>(i); m->tag == tag) return m;
    return nullptr;
}
Message* Messages::with_tag(int32_t tag, Building* building) {
    const int32_t number = number_of(building);
    for (int32_t i = 0, n = all().live; i < n; ++i) if (auto* const m = all().at<Message>(i); m->tag == tag && m->building == number) return m;
    return nullptr;
}

bool Messages::show(uint32_t new_window, int32_t first) {
    if (window()) return false;
    window() = new_window;
    first_element() = first;
    int32_t x = first_x(), element = first;
    for (int32_t i = std::max(all().live - kMostMessages - 1, 0); i < kShown; ++i) {
        auto* const m = all().at<Message>(i);
        if (!m || window_at(new_window).find(element)) continue;
        add_element(*m, element++, x);
        m->target_x = x;
        m->speed = 0;
        m->owner = this;
        x += distance();
    }
    shown() = true;
    return true;
}
void Messages::hide(bool window_stays) {
    const bool remove_elements = window_stays && window();
    for (int32_t i = 0, n = all().live; i < n; ++i) {
        auto* const m = all().at<Message>(i);
        if (!remove_elements) {
            if (m) m->element = Message::kNoElement;
        } else if (m->element != Message::kNoElement && window_at(window()).find(m->element)) {
            window_at(window()).remove(m->element);
            m->element = Message::kNoElement;
            m->x = -1;
        }
    }
    shown() = false;
    window() = 0;
}
void Messages::move(uint32_t element, uint32_t passed_ms, Message& m) {
    if (m.speed == 0) return;
    const double to = double(passed_ms) * m.speed * 0.001f + m.x;
    m.x = float(to);
    int32_t x = int32_t(to);
    if (x < m.target_x) {
        x = m.target_x;
        m.speed = 0;
        m.x = float(x);
    }
    from_address<gui::Element>(element)->move(x, y());
}
void Messages::add_element(Message& m, int32_t element, int32_t x) {
    gui::Window& w = window_at(window());
    w.add_button(element, x, y(), kPictures[int32_t(m.kind)][!m.was_read], false, false);
    w.set_help(element, true, nullptr);
    char* const hint = from_address<char>(gui::ports().share_text(std::string(m.title).c_str()));
    w.menu->tooltip->font->break_lines(hint, kHintWidth);
    w.set_hint(element, hint);
    m.element = element;
    m.x = float(x);
    if (gui::Element* const e = w.find(element)) e->start_timer(g_ports->move_function(), address_of(&m));
}
int32_t Messages::free_element(int32_t& x) {
    bool used[kShown] = {};
    x = first_x();
    for (int32_t i = 0, n = all().live; i < n; ++i) {
        const auto* const m = all().at<Message>(i);
        if (m->element == Message::kNoElement) continue;
        if (const int32_t place = m->element - first_element(); place >= 0 && place < kShown) used[place] = true;
        x = std::max(x, m->target_x + distance());
    }
    for (int32_t i = 0; i < kShown; ++i) if (!used[i]) return first_element() + i;
    return -1;
}

void tell_of_attack(Building& b, int32_t statement, int32_t view, int32_t page) {
    constexpr int32_t kAttacks = 7;
    Messages& all = game().messages();
    if (!all.with_tag(kAttacks, &b))
        all.set_tag(all.tell(statement, MessageKind::Attack, view, page, &b, false, texts()[text_id::kAttack], texts()[text_id::kBuildingIsAttacked]),
            kAttacks);
}
} // namespace pc2::sim
