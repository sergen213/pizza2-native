// A company in saved games.
#include <algorithm>
#include <array>
#include "sim/ad_campaign.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/game_ports.h"
#include "sim/host.h"
#include "sim/items.h"
#include "sim/recipe.h"
#include "sim/restaurant.h"
#include "sim/score.h"
#include "sim/warehouse.h"

namespace pc2::sim {
namespace {
constexpr int32_t kFirstVersionWithMissionCounts = 45;

auto first_fields_in_file(Company& c) {
    return std::to_array<SavedField>({saved(c.name(), Company::kNameBytes), saved(c.number()), saved(c.player())});
}
auto other_fields_in_file(Company& c) {
    return std::to_array<SavedField>({
        saved(c.automatic()), saved(c.contest_entry()), saved(c.contests_won()), saved(c.colour()), saved(c.money()), saved(c.shows_ranges()), saved(c.logo()),
        saved(c.guard_level()), saved(c.thug_level()), saved(c.gangster_level()), saved(&c.annoyances(), Company::kCrimeCounters),
        saved(c.protection_price(), kCompanies), saved(c.protects(), kCompanies), saved(c.protection_hours(), kCompanies),
        saved(c.protection_income(), kCompanies), saved(c.reputations()), saved(c.medal_counts()), saved(c.headquarters_level_since()),
        saved(c.contests_started()), saved(c.hours_in_debt()),
    });
}

template <class T> T* allocate(uint32_t bytes = sizeof(T)) { return static_cast<T*>(host().allocate(bytes)); }
// A list of objects, each after its id where it has one that others know.
template <class T, class Write> void save_list(Writer& out, const List& l, bool with_ids, Write write) {
    out.put(l.count);
    for (int32_t i = 0; i < l.count; ++i) {
        int32_t id = 0;
        T* const o = from_address<T>(l.find(i, &id));
        if (with_ids) out.put(id);
        write(o);
    }
}
template <class Read> void read_list(Reader& in, List& l, Read read) {
    for (int32_t left = in.get<int32_t>(); left > 0; --left) l.add(read());
}
template <class Read> void read_list_with_ids(Reader& in, List& l, int32_t count, Read read) {
    for (; count > 0; --count) {
        const int32_t id = in.get<int32_t>();
        l.add(address_of(read()), id);
    }
}
} // namespace

void Company::save(Writer& out) {
    for (const SavedField& f : first_fields_in_file(*this)) out.write(f.at, f.bytes);
    out.put(uint8_t(0));
    for (const SavedField& f : other_fields_in_file(*this)) out.write(f.at, f.bytes);
    out.put(missions_achieved());
    out.put(missions_failed());
    out.put(game().played_city().buildings().position_of(address_of(headquarters().get())));
    save_list<AdCampaign>(out, campaigns(), false, [&](AdCampaign* a) { a->save(out); });
    save_list<Recipe>(out, recipes(), true, [&](Recipe* r) { r->save(out, true); });
    out.put(int32_t(bool(contest_recipe())));
    if (contest_recipe()) contest_recipe()->save(out, true);
    save_list<Restaurant>(out, restaurants(), true, [&](Restaurant* r) { r->save(out); });
    save_list<Account>(out, accounts(), false, [&](Account* s) { s->save(out); });
    save_list<Warehouse>(out, warehouses(), true, [&](Warehouse* w) { w->save(out); });
    save_list<Henchman>(out, staff(), true, [&](Henchman* e) { out.put(*e); });
    save_list<Score>(out, scores(), false, [&](Score* s) { out.write(s, sizeof *s); });
}

void Company::read(Reader& in) {
    for (const SavedField& f : first_fields_in_file(*this)) in.read(f.at, f.bytes);
    in.get<uint8_t>();
    for (const SavedField& f : other_fields_in_file(*this)) in.read(f.at, f.bytes);
    if (game_ports().save_version() < kFirstVersionWithMissionCounts) missions_achieved() = missions_failed() = 0;
    else {
        in.read(&missions_achieved(), 4);
        in.read(&missions_failed(), 4);
    }
    const int32_t house = in.get<int32_t>();
    headquarters() = house == -1 ? nullptr : game().played_city().buildings().at<Building>(house);

    read_list(in, campaigns(), [&] { auto* const a = allocate<AdCampaign>(AdCampaign::kBytes); a->load(in); return a; });
    const auto recipe = [&] {
        auto* const r = allocate<Recipe>(Recipe::kBytes);
        r->toppings().create(0);
        r->vtable() = host().vtable(Class::Recipe);
        r->load(in, game_ports().save_version());
        return r;
    };
    const int32_t count = in.get<int32_t>();
    if (count < 0 || count > kMostSavedEntries) { in.fail(); return; }
    read_list_with_ids(in, recipes(), count, recipe);
    contest_recipe() = in.get<int32_t>() == 1 ? recipe() : nullptr;
    read_list_with_ids(in, restaurants(), in.get<int32_t>(), [&] {
        auto* const r = allocate<Restaurant>(Restaurant::kBytes);
        r->construct(in, *this);
        return r;
    });
    read_list(in, accounts(), [&] { return allocate<Account>(Account::kBytes)->load(in); });
    read_list_with_ids(in, warehouses(), in.get<int32_t>(), [&] {
        auto* const w = allocate<Warehouse>(Warehouse::kBytes);
        w->stock().create(0);
        w->vtable() = host().vtable(Class::Warehouse);
        w->load(in);
        return w;
    });
    for (int32_t left = in.get<int32_t>(); left > 0; --left) {
        auto* const e = allocate<Henchman>();
        const int32_t id = in.get<int32_t>();
        in.read(e, sizeof *e);
        staff().add(address_of(e), id);
    }
    read_list(in, scores(), [&] { auto* const s = allocate<Score>(); in.read(s, sizeof *s); return s; });
    menu_changed();
}
} // namespace pc2::sim
