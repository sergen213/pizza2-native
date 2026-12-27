// Looking for a person or a place by its name.
#include <cctype>
#include <cstdio>
#include <cstring>
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/game_windows.h"
#include "sim/new_list.h"
#include "sim/original_sort.h"
#include "sim/person.h"
#include "sim/sound.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/view_pages_town.h"
#include "sim/window_events.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
constexpr int32_t kSearch = 173, kNameOfPerson = 174, kNobody = 175;            // phrases

char* capitals(char* text) {
    for (char* c = text; *c; ++c) if (*c >= 'a' && *c <= 'z') *c = char(*c - 'a' + 'A');
    return text;
}
template <class Before> void sort(List& lines, Before before) {
    original_sort(std::span(lines.items.get(), size_t(lines.count)), [&](uint32_t a, uint32_t b) {
        return before(*gui::pointer<ListEntry>(a), *gui::pointer<ListEntry>(b));
    });
}
} // namespace

void ask_for_person(Game& g) {
    const char nothing[] = "";
    ask_for_text(g, true, kNameWasTyped, texts()[kSearch], texts()[kNameOfPerson], nothing, 0, nullptr, 0);
}
void search_person(Game& g, char* part_of_name) {
    List* const lines = new_list();
    capitals(part_of_name);
    Person* last = nullptr;
    ListEntry* line = nullptr;
    int32_t found = 0;
    for (int32_t i = 0, n = g.people().count; i < n; ++i) {
        Person& p = *g.person(i);
        char name[64];
        std::snprintf(name, sizeof name, "%s", p.name());
        if (!std::strstr(capitals(name), part_of_name)) continue;
        ++found;
        line = static_cast<ListEntry*>(host().allocate(sizeof(ListEntry)));
        line->create(p.name(), uint32_t(i), 0);
        lines->add(line);
        last = &p;
    }
    if (found > 1) {
        sort(*lines, [](const ListEntry& a, const ListEntry& b) { return std::strcmp(a.text, b.text); });
        choose_from_list(g, kPersonWasChosen, texts()[kSearch], texts()[kNameOfPerson], lines, 0, nullptr);
        g.dialog_no() = 0;
        return;
    }
    if (found) {
        window_ports().remove(reinterpret_cast<Object*>(line));
        window_ports().remove(reinterpret_cast<Object*>(lines));
        show_person(g, *last);
        return;
    }
    show_message(g, kNoAnswer, texts()[kSearch], texts()[kNobody], nullptr);
    window_ports().remove(reinterpret_cast<Object*>(lines));
}
void show_chosen_person(Game& g) {
    if (Person* const p = g.people().at<Person>(g.dialog_value())) show_person_or_his_place(g, *p);
}
void show_person_or_his_place(Game& g, Person& p) {
    const bool is_criminal = p.role() == Role::Gangster || p.role() == Role::Thug || p.role() == Role::Courier;
    if (is_criminal && p.hired_by() == -1) show_building_page(*g.played_city().random_building(BuildingType::Jail, nullptr, false), false);
    else if (p.role() == Role::Supplier) {
        show_subject(g, p.home().get(), nullptr, nullptr, false);
        p.show_on_screen();
        g.shown_person() = &p;
        g.person_was_chosen() = 1;
        window_ports().sound().say(int32_t(p.role()), 0, p.is_man());
    } else if (p.role() == Role::JobSeeker && !g.company(g.own_company())->restaurants().count) show_message(g, kHelpWasRead, texts()[text_id::kAttention],
        texts()[text_id::kYouHaveNoRestaurants], nullptr);
    else if (p.condition() == Condition::Abducted) show_message(g, kHelpWasRead, texts()[text_id::kAttention], texts()[text_id::kPersonWasKidnapped], nullptr);
    else show_subject(g, nullptr, &p, nullptr, false);
}
void choose_place(Game& g) {
    if (g.view() == Game::RestaurantView) return;
    g.shown_person() = nullptr;
    g.person_was_chosen() = 1;
    List* const lines = new_list();
    City* const city = g.cities().at<City>(g.current_city());
    if (!city) return;
    city->list_places(*lines);
    sort(*lines, [](const ListEntry& a, const ListEntry& b) { return int32_t(a.place) > int32_t(b.place) ? 1 : a.place != b.place ? -1 : 0; });
    choose_from_list(g, kPlaceWasChosen, texts()[text_id::kJumpTo], texts()[text_id::kPleaseChoose], lines, -1, nullptr);
    g.dialog_no() = 0;
}
void become_company(Game& g, int32_t company) {
    if (company == -1) company = g.dialog_value();
    Company* const c = g.company_or_none(company);
    if (!c || company == g.own_company()) return;
    g.own_company() = company;
    g.user() = c->player();
    g.last_page_number(Game::CityView) = g.page_number(Game::CityView);
    g.page_number(Game::CityView) = 1;
    change_view(g, Game::CityView, 0);
}
} // namespace pc2::sim
