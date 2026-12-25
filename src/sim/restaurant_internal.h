#pragma once
// Helpers of the restaurant_*.cpp files.
#include <algorithm>
#include "sim/furnishing.h"
#include "sim/game_queries.h"
#include "sim/host.h"
#include "sim/map_ports.h"
#include "sim/map_view.h"
#include "sim/meals.h"
#include "sim/messages.h"
#include "sim/new_list.h"
#include "sim/number_display.h"
#include "sim/people_internal.h"
#include "sim/restaurant.h"
#include "sim/rivals.h"
#include "sim/rounding.h"
#include "sim/sound.h"
#include "sim/sprite.h"
#include "sim/texts.h"
#include "sim/window_events.h"
#include "sim/window_ports.h"

namespace pc2::sim {
inline Company& company_of(Restaurant& r) { return *game().company_or_none(r.company()); }
inline Player& player_of(Company& c) { return *game().player(c.player()); }
inline bool is_users(Restaurant& r) { return r.company() == game().own_player_company(); }
inline FurnitureKind kind_of(Furniture& f) { return FurnitureKind(f.kind()); }
// Warnings for the user.
enum class Alarm { Victims = 3, Vermin = 4, NoGuard = 5, Fright = 7 };
void raise(Alarm, Building&);                       // unless that message is still open
// The number of days that have a place in the chart.
inline int charted_days() { return std::min<int>(game().clock().days, Restaurant::kChartDays); }
constexpr int kObjects = 1;                         // layer of a cell: furniture, litter, boxes
inline Furniture* new_furniture(int type, int variant) {
    Furniture* const f = static_cast<Furniture*>(host().allocate(Furniture::kBytes));
    f->vtable() = host().vtable(Class::Furniture);
    f->create(type, variant);
    return f;
}
// The entry at a position, together with its id.
template <class T> T* entry(List& list, int position, int32_t& id) { return from_address<T>(list.find(position, &id)); }
inline Employee& employee_at(List& staff, int i) { return *staff.at<Shift>(i)->employee; }
inline bool matches(int wanted, int i) { return wanted == i || wanted == kAll; }
} // namespace pc2::sim
