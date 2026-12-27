#pragma once
#include <cstdint>

namespace pc2::sim {
// The statistics page of a company for one quarter: facts, and the points they earn. Same layout as the original's.
struct Score {
    struct Buildings { int32_t restaurants_built, restaurants_leased, warehouses_built, warehouses_leased, police_stations, police_donations,
        headquarters_level, headquarters_level_since; };
    struct Missions { int32_t rating_improvements, medals, is_mayor, donations_to_mayor, achieved, failed, first_goal, second_goal; };
    struct Count { int32_t total, best; };              // best: of a single restaurant
    struct Staff { Count cooks, service, errand_boys, managers; };
    struct Finances { Count sales, profit, yield; int32_t cash; };
    struct Advertising { Count expenses, influence, guests, lured_guests; };
    struct Recipes { int32_t total, on_menu; Count sold; int32_t rating, best_rating, contests_won, contests_started; };
    // most, fewest: of all companies
    struct Crimes { int32_t annoyances, most_annoyances, attacks, most_attacks, shots, fewest_shots, bombs_set, bombs_suffered; };
    struct Ratings { Count staff, furniture, menu, overall; };   // best: with a single target group
    struct Sums { int32_t buildings, staff, recipes, finances, advertising, ratings, missions, crimes, total; };
    using Points = int32_t[4];                          // in the order of the facts

    Buildings buildings;
    Missions missions;
    Staff staff;
    Finances finances;
    Advertising advertising;
    Recipes recipes;
    Crimes crimes;
    Ratings ratings;
    Sums sums;
    Points building_points, mission_points, staff_points, rating_points, advertising_points, recipe_points, crime_points, finance_points;
};
static_assert(sizeof(Score) == 0x1a0);
} // namespace pc2::sim
