// The furniture of a restaurant: how much there is, how full and how crowded the room is.
#include "sim/restaurant_internal.h"

namespace pc2::sim {
namespace {
constexpr int kHeat[] = {15, 12, 8};        // degrees that one heater gives, by size of the restaurant
constexpr int kComfortable = 16, kWarmest = 30, kColdest = 10;

template <class Visit> void each(List& list, Visit visit) {
    for (int i = 0; i < list.count; ++i) if (Furniture* const f = list.at<Furniture>(i)) visit(*f);
}
} // namespace

int Restaurant::temperature() {
    int degrees = game().city(city())->temperature();
    if (degrees < kWarmest) degrees += count_group(FurnitureType::Heater) * kHeat[size()];
    return std::clamp(degrees, kColdest, kWarmest);
}
bool Restaurant::is_cold() {
    const int quarter = game().clock().shown_quarter;
    int degrees = quarter < 4 ? game().city(city())->noon_temperature(quarter) : 0;
    if (degrees >= kComfortable) return false;
    const int heaters = count_group(FurnitureType::Heater);
    if (size() >= 0 && size() <= 2) degrees += kHeat[size()] * heaters;
    return degrees < kComfortable;
}
int Restaurant::heaters_needed() {
    constexpr int kWanted = 24;
    City& c = *game().city(city());
    int coldest = kWanted;
    for (int quarter = 0; quarter < 4; ++quarter) coldest = std::min(coldest, c.noon_temperature(quarter) - 6);
    return (kWanted - coldest) / kHeat[size()] + 1;
}

int Restaurant::count_furniture(uint32_t kind) {
    int count = 0;
    each(furniture(), [&](Furniture& f) { count += uint32_t(kind_of(f)) == kind; });
    return count;
}
int Restaurant::count_group(uint32_t group) {
    int count = 0;
    each(furniture(), [&](Furniture& f) { FurnitureType* const t = f.type_of(); count += (t ? uint8_t(t->group()) : 0u) == group; });
    return count;
}
int Restaurant::count_same(int type, int variant) {
    int count = 0;
    each(furniture(), [&](Furniture& f) { count += f.type() == type && f.variant() == variant; });
    return count;
}
void Restaurant::most_common(uint32_t kind, int32_t* type, int32_t* variant) {
    int most = -1;
    *type = *variant = -1;
    int best_type = -1, best_variant = -1;
    each(furniture(), [&](Furniture& f) {
        if (uint32_t(kind_of(f)) != kind || (f.type() == best_type && f.variant() == best_variant)) return;
        if (const int count = count_same(f.type(), f.variant()); count > most) { most = count; best_type = f.type(); best_variant = f.variant(); }
    });
    *type = best_type; *variant = best_variant;
}
Furniture* Restaurant::furniture_at(int column, int row) {
    for (int i = 0; i < furniture().count; ++i) if (Furniture* const f = furniture().at<Furniture>(i); f && f->column() == column && f->row() == row) return f;
    return nullptr;
}

int Restaurant::mean_grade() {
    float sum[5] = {};
    int count[5] = {}, all = 0;
    each(furniture(), [&](Furniture& f) {
        FurnitureType& t = *f.type_of();
        const int kind = t.kind();
        if (kind < 1 || kind > 4 || (kind == int(FurnitureKind::Extra) && !t.grade())) return;
        sum[kind] = float(double(t.grade()) + sum[kind]);
        ++count[kind]; ++all;
    });
    if (!all) return 0;
    double grades = 0;
    for (int kind = 4; kind >= 1; --kind) grades += count[kind] ? float(double(sum[kind]) / count[kind]) : 0.0f;
    return uint8_t(rounded(float(grades * 12.5)));
}

namespace {
// Both the sum and the mean are rounded to single precision.
struct Mean {
    float sum = 0;
    int count = 0;
    void add(double v) { sum = float(v + sum); ++count; }
    float value() const { return float(double(sum) / count); }
};
} // namespace
int Restaurant::mean_condition(uint8_t kind) {
    Mean mean;
    each(furniture(), [&](Furniture& f) { if (uint8_t(kind_of(f)) == kind) mean.add(f.condition()); });
    return mean.count ? uint8_t(rounded(std::clamp(mean.value(), 0.0f, 100.0f))) : 0;
}
int Restaurant::mean_grade_of(uint8_t kind) {
    Mean mean;
    each(furniture(), [&](Furniture& f) { if (uint8_t(kind_of(f)) == kind) { FurnitureType* const t = f.type_of(); mean.add(t ? t->grade() : -1); } });
    return mean.count ? uint8_t(rounded(std::clamp(mean.value(), 0.0f, 2.0f))) : 0;
}
int Restaurant::mean_oven_size(uint8_t kind) {
    Mean mean;
    each(furniture(), [&](Furniture& f) { if (uint8_t(kind_of(f)) == kind) mean.add(f.type_of()->oven_size()); });
    return mean.count ? rounded(mean.value()) : 0;
}
// How long an oven needs for a pizza. Missions make the ovens of the user faster or slower, small ones first.
int Restaurant::baking_steps(FurnitureType& oven) {
    constexpr struct { double size; int steps; } kOvens[4][3] = {
        {{1.0, 25}, {1.2, 20}, {1.6, 15}}, {{2.5, 30}, {2.9, 24}, {3.6, 18}}, {{6.5, 34}, {7.5, 27}, {8.6, 20}}, {{14.1, 38}, {15.5, 30}, {16.9, 22}}};
    for (int series = 0; series < 4; ++series) {
        for (const auto& o : kOvens[series]) {
            if (oven.oven_size() != o.size) continue;
            float change = 0;
            if (is_users(*this)) {
                Missions& m = *game().player(0)->missions();
                if (m.fast_ovens() > series) change = -0.5f;
                if (m.slow_ovens() > series) change += 0.25f;
            }
            return o.steps - truncate(double(change) * -o.steps);
        }
    }
    return 0;
}

void Restaurant::measure_styles() {
    int count[kNoStyle + 1] = {}, all = 0;
    each(furniture(), [&](Furniture& f) { if (const int style = f.type_of()->style(); style != kNoStyle) { ++count[style]; ++all; } });
    for (int s = 0; s < kStyles; ++s) style_shares()[s] = all ? truncate(double(count[s]) / all * 100) : 0;
}
// How many of the chairs and of the tables are of the most common kind.
void Restaurant::measure_uniformity() {
    const auto share = [this](FurnitureKind kind) {
        const int all = count_furniture(uint32_t(kind));
        if (all < 1) return 0;
        int32_t type, variant;
        most_common(uint32_t(kind), &type, &variant);
        return count_same(type, variant) * 100 / all;
    };
    uniformity() = clamp_percent((share(FurnitureKind::Table) + share(FurnitureKind::Chair)) / 2);
}
void Restaurant::measure_style_purity() {
    int count[kNoStyle + 1] = {};
    each(furniture(), [&](Furniture& f) { if (const int style = f.type_of()->style(); style != kNoStyle) ++count[style]; });
    const int* const most = std::max_element(count, count + kStyles);
    if (!*most) { style_purity() = 0; return; }
    float purity = 100;
    for (const int* c = count; c != count + kStyles; ++c) if (c != most && *c) purity = float(purity - double(*c) / *most * 100);
    style_purity() = clamp_percent(rounded(purity));
}
int Restaurant::measure_fullness(const FloorPlan& plan) {
    int cells = 0, free = 0;
    for (int i = 0; i < FloorPlan::kCells; ++i) if (const int use = plan.use(i); FloorPlan::in_room(use)) { ++cells; free += use == FloorPlan::Free; }
    fullness() = free ? clamp_percent(truncate(double(cells - free) / free * 100)) : 100;
    return cells;
}
// Compares three parts of the room with the same number of cells.
void Restaurant::measure_evenness(int cells, const FloorPlan& plan) {
    const int part_cells = cells / 3;
    int used[4] = {}, parts = 0, most = -1, fullest = 0;
    for (int i = 0, seen = 0, in_use = 0; i < FloorPlan::kCells; ++i) {
        const int use = plan.use(i);
        if (!FloorPlan::in_room(use)) continue;
        in_use += use != FloorPlan::Free;
        if (++seen < part_cells) continue;
        if (parts < 4) used[parts] = in_use;
        if (in_use > most) { most = in_use; fullest = parts; }
        ++parts;
        seen = in_use = 0;
    }
    int points = 0;
    if (most > 0) {
        points = 100;
        for (int i = 0; i < 3; ++i) if (i != fullest) points += (100 - truncate(double(used[i]) / most * 100)) / -5;
    }
    evenness() = clamp_percent(points);
}
// A seat is a chair that faces a table.
bool Restaurant::is_seat(int row, int column, Furniture& chair, const FloorPlan& plan) {
    const int graphic = map()->cell(chair.column(), chair.row())->state->object.sprite;
    const auto table = [&](int r, int c) { return plan.use(row + r, column + c) == FloorPlan::TableUse; };
    switch (direction_of(game(), graphic, chair.type(), chair.variant())) {
    case 0: return table(2, 0) && table(2, 1);
    case 1: return table(0, 2) && table(1, 2);
    case 2: return table(-1, 0) && table(-1, 1);
    case 3: return table(0, -1) && table(1, -1);
    }
    return false;
}
int Restaurant::count_seats(const FloorPlan& plan) {
    int seats = 0;
    for (int row = 0; row < FloorPlan::kSide; ++row) {
        for (int column = 0; column < FloorPlan::kSide; ++column) {
            if (!plan.chair_at(row, column)) continue;
            const MapPosition at = map_position(*map(), column, row);
            if (Furniture* const f = furniture_at(at.column, at.row)) seats += is_seat(row, column, *f, plan);
        }
    }
    return seats;
}
void Restaurant::measure_chairs(const FloorPlan& plan) {
    const int seats = count_seats(plan), tables = count_furniture(uint32_t(FurnitureKind::Table));
    chairs_per_table() = tables > 0 ? seats / tables : 0;
}
int count_free_sides(int row, int column, const FloorPlan& plan) {
    struct Offset { int8_t row, column; };
    constexpr Offset kSides[8][4] = {
        {{0, 2}, {0, 3}, {1, 2}, {1, 3}}, {{0, -1}, {0, -2}, {1, -1}, {1, -2}}, {{2, 0}, {2, 1}, {3, 0}, {3, 1}}, {{-1, 0}, {-1, 1}, {-2, 0}, {-2, 1}},
        {{-1, 2}, {-2, 2}, {-1, 3}, {-2, 3}}, {{2, 2}, {2, 3}, {3, 2}, {3, 3}},
        {{2, -1}, {3, -2}, {2, -1}, {3, -2}}, {{-1, -1}, {-2, -2}, {-1, -1}, {-2, -2}}}; // on the left the original looks at two cells twice
    int free = 0;
    for (const auto& side : kSides)
        free += std::ranges::all_of(side, [&](Offset o) {
            const int use = plan.use(row + o.row, column + o.column);
            return use == FloorPlan::Free || use == FloorPlan::TableUse;
        });
    return free;
}
void Restaurant::measure_free_sides(const FloorPlan& plan) {
    float sum = 0;
    int chairs = 0;
    for (int row = 0; row < FloorPlan::kSide; ++row)
        for (int column = 0; column < FloorPlan::kSide; ++column) if (plan.chair_at(row, column)) {
            sum += float(count_free_sides(row, column, plan));
            ++chairs;
        }
    free_sides() = chairs ? std::clamp(rounded(float(double(sum) / chairs)), 0, 8) : 0;
}
void Restaurant::measure_decoration() {
    using enum FurnitureKind;
    int all = 0;
    for (const FurnitureKind kind : {Chair, Table, Fourth, Extra}) all += count_furniture(uint32_t(kind));
    const int decorations = count_group(FurnitureType::Decoration);
    all += decorations;
    decoration() = all > 0 ? clamp_percent(decorations * 100 / all) : 0;
}
void Restaurant::measure_extras() { extras() = count_furniture(uint32_t(FurnitureKind::Extra)) - count_group(FurnitureType::Heater); }
void Restaurant::measure_ovens() { oven_grade() = mean_grade_of(uint8_t(FurnitureKind::Oven)); }

int count_crowding(const FloorPlan& plan) {
    int chairs_above[FloorPlan::kSide] = {}, tables_above[FloorPlan::kSide] = {}, crowding = 0;
    for (int row = 0; row < FloorPlan::kSide; ++row) {
        int chairs = 0, tables = 0;
        for (int column = 0; column < FloorPlan::kSide; ++column) {
            const int use = plan.use(row, column);
            const bool chair = use == FloorPlan::ChairUse, table = use == FloorPlan::TableUse;
            chairs = chair ? chairs + 1 : 0;
            chairs_above[column] = chair ? chairs_above[column] + 1 : 0;
            tables = table ? tables + 1 : 0;
            tables_above[column] = table ? tables_above[column] + 1 : 0;
            crowding += 4 * ((chairs > 2) + (chairs_above[column] > 2)) + 2 * ((tables > 4) + (tables_above[column] > 4));
        }
    }
    return crowding;
}
// Percent that everything below takes away from an otherwise good room.
void Restaurant::measure_faults(const FloorPlan& plan) {
    const int chairs = count_furniture(uint32_t(FurnitureKind::Chair)), tables = count_furniture(uint32_t(FurnitureKind::Table));
    double quality = 100;
    for (int spare = chairs - count_seats(plan); spare > 0; --spare) quality *= 0.9433962f;
    if (!chairs_per_table()) quality *= 0.7692308f;
    quality = float(quality);
    if (!chairs) quality = float(quality * 0.6666667f);
    if (!tables) quality = float(quality * 0.6666667f);
    if (is_cold()) quality *= 0.8695652f;
    if (flooring() == kBare) quality *= 0.7692308f;
    for (int i = 0; i < victims(); ++i) quality *= 0.9259259f;
    layout_faults() = std::max(truncate(100 - double(float(quality * 100)) / (count_crowding(plan) + 100)), 0);
}
} // namespace pc2::sim
