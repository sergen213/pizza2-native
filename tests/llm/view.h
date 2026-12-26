#pragma once
#include <format>
#include "sim/rival_mind.h"

namespace pc2::llm::test {
using sim::MindView;
using sim::Move;

// A game in its middle: `own` restaurants, `rivals` other companies with `theirs` each. Restaurant numbers: own 10, 11, ..., others 100, 101, ...
inline MindView view(int own = 5, int rivals = 3, int theirs = 5, int sites = 5) {
    static const char* const districts[] = {"Mitte", "Kreuzberg", "Prenzlauer Berg", "Charlottenburg", "Neukölln"};
    MindView v;
    v.player = 1; v.year = 2002; v.quarter = 3; v.hour = 14; v.days_played = 7;
    v.company = "Pizza Mafiosa"; v.name = "Tony Calzone"; v.goal = "Have the highest company value at the end of the year 2005.";
    v.money = 184'500; v.debts = 50'000; v.costs_a_day = 6'200; v.rank = 2; v.score = 152'000; v.headquarters_level = 1; v.gangsters = 2; v.anger = 15; v.pizzas = 7; v.most_pizzas = 12; v.mayor_money = 1'000;
    v.styles = {{1, "Italian"}, {2, "Modern"}, {4, "Rustic"}, {5, "Asian"}, {7, "Fifties"}, {8, "Punk"}};
    v.guests = {{0, "Students"}, {1, "Punks"}, {2, "Managers"}, {3, "Pensioners"}, {5, "Families"}, {6, "Tourists"}, {8, "Workers"}};
    for (int i = 0; i < own; ++i) {
        MindView::Place p;
        p.number = 10 + i; p.name = std::format("Mafiosa {}", i + 1); p.city = "Berlin"; p.district = districts[i % 5]; p.style = v.styles[size_t(i) % 6].name;
        p.size = 1; p.seats = 32 + i; p.guests_yesterday = 210 - 9 * i; p.staff = 6; p.profit_yesterday = 1450 - 400 * i; p.profit_week = 9'800 - 2'500 * i;
        p.is_open = i != 3; p.needs_furniture = i == 3; p.guests_today = 90 - i; p.profit_today = 310 - 100 * i; p.advertising = i ? 0 : 800; p.rating = 52 + i; p.menu = 71; p.prices = 96 - i; p.room = 40 + i; p.service = 47; p.sales_yesterday = 24'000 - 900 * i; p.ingredients_yesterday = 8'100; p.staff_yesterday = 6'900; p.posters = i == 1; p.free_walls = 3 - i / 2; p.frequent_guests = {"Students", "Families"};
        if (i == 3) p.problems = {"is being furnished, opens again soon"};
        else if (i % 2) p.problems = {"too few waiters", "guests find it too expensive"};
        v.places.push_back(p);
    }
    for (int i = 0; i < sites; ++i) v.sites.push_back({1200 + 7 * i, "Berlin", districts[i % 5], i % 2 ? 0 : 95'000 + 4'000 * i, i % 2 ? 480 + i : 0, i % 3, 340 - 20 * i, {"Pizza Bella"}});
    for (int c = 0; c < rivals; ++c) {
        MindView::Other o{std::format("Company {}", c), c ? std::format("Boss {}", c) : "Sergen", c == 0, c ? c + 2 : 1, 170'000 - 9'000 * c, {}};
        for (int i = 0; i < theirs; ++i) o.places.push_back({100 + c * theirs + i, std::format("Bella {} {}", c, i + 1), "Berlin", districts[(c + i) % 5], v.styles[size_t(i) % 6].name, 1, 80 - 3 * i});
        v.others.push_back(o);
    }
    for (int i = 0; i < Move::kKinds; ++i) v.possible.push_back(Move::Kind(i));
    for (int i = 0; i < Move::kSabotages; ++i) v.possible_sabotage.push_back(Move::Sabotage(i));
    v.news = {"Cockroaches were found in Mafiosa 2.", "The mayor has raised the taxes.", "Company 0 opened a restaurant in Mitte."};
    return v;
}
} // namespace pc2::llm::test
