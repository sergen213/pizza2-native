#pragma once
// What several pages of recipes have in common: sorted lists, files, and the question before a recipe is deleted.
#include <span>
#include "sim/branch_views.h"
#include "sim/host.h"
#include "sim/original_sort.h"
#include "sim/view_tools.h"
#include "sim/window_ports.h"

namespace pc2::sim {
inline void forget_order(RecipeOrder& o) {
    if (o.positions) host().release(o.positions.get());
    o.positions = nullptr;
}
// New positions 0 to count - 1. compare: as for qsort().
template <class Compare> void sort_positions(RecipeOrder& o, int32_t count, Compare compare) {
    forget_order(o);
    if (count <= 0) return;
    o.positions = static_cast<int32_t*>(host().allocate(uint32_t(count) * sizeof(int32_t)));
    const std::span<int32_t> all(o.positions.get(), size_t(count));
    for (int32_t i = 0; i < count; ++i) all[size_t(i)] = i;
    original_sort(all, compare);
}
// The original rounds only one of two numbers that it compares. So nearly equal ones may stay in another order.
inline int32_t larger_first(double a, double b) {
    const float x = float(a);
    return x == b ? 0 : b < x ? -1 : 1;
}
template <class Value> void sort_recipes(RecipeOrder& o, int32_t count, Value value) {
    sort_positions(o, count, [&](int32_t a, int32_t b) {
        const double x = value(a);
        return larger_first(x, value(b));
    });
}
// Where a position has gone to; -1: nowhere.
inline int32_t line_of(const RecipeOrder& o, int32_t count, int32_t position) {
    for (int32_t line = 0; line < count; ++line) if (o.positions[line] == position) return line;
    return -1;
}
inline int32_t line_of(const RecipeOrder& o, int32_t count) { return line_of(o, count, o.marked); }

constexpr int32_t kRecipeFileVersion = 46, kOldestRecipeFile = 42;   // the one that is written; the oldest that can be read
Recipe* new_recipe(Reader*, int32_t version);               // null: an empty one
bool save_recipe(Recipe&);
// The names of files without their extension
List* choices_of_files(SavedKind);
// Asks first when the recipe is on the menu, or special in a restaurant. Waits for the answer, which comes to the page.
bool may_delete(Game&, Recipe&, bool is_special, Deletion& answer);
bool has_name(Recipe&, const char* name);
void remove_from_restaurants(Company&, Recipe*);            // where it is special
void show_recipe_moods(gui::Window&, int32_t id, Recipe*);  // null: none
} // namespace pc2::sim
