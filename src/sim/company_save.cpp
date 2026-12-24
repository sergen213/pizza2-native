#include <algorithm>
#include "sim/advertising.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/company_ports.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/items.h"
#include "sim/recipe.h"
#include "sim/restaurant.h"
#include "sim/score.h"
#include "sim/warehouse.h"

namespace pc2::sim {
namespace {
constexpr int32_t kFirstVersionWithMissionCounts = 45;

struct Part { uint32_t offset, bytes; };
// The fields in the order of the file. The fields without a name in company.h are kept as they are.
constexpr Part kHead[] = {{0x08, 64}, {0x48, 4}, {0x4c, 4}};
constexpr Part kBody[] = {{0x5c, 2}, {0x50, 4}, {0x54, 4}, {0x1dc, 4}, {0x108, 8}, {0x1e4, 4}, {0x1e0, 4}, {0x64, 4}, {0x68, 4}, {0x6c, 4}, {0x70, 36}, {0x94, 24}, {0xac, 6},
                          {0xcc, 24}, {0xb4, 24}, {0xf0, 4}, {0xf4, 4}, {0xf8, 4}, {0xe4, 10}, {0x60, 4}, {0x58, 4}, {0x1e8, 4}};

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
    CompanyPorts& ports = company_ports();
    for (const Part p : kHead) out.write(&field<uint8_t>(p.offset), p.bytes);
    out.put(uint8_t(0));
    for (const Part p : kBody) out.write(&field<uint8_t>(p.offset), p.bytes);
    out.put(missions_achieved());
    out.put(missions_failed());
    out.put(game().city().buildings().position_of(address_of(headquarters().get())));
    save_list<Advertising>(out, advertising(), false, [&](Advertising* a) { ports.save(a, out); });
    save_list<Recipe>(out, recipes(), true, [&](Recipe* r) { r->save(out, true); });
    out.put(int32_t(bool(contest_recipe())));
    if (contest_recipe()) contest_recipe()->save(out, true);
    save_list<Restaurant>(out, restaurants(), true, [&](Restaurant* r) { ports.save(r, out); });
    save_list<Statement>(out, statements(), false, [&](Statement* s) { s->write(out); });
    save_list<Warehouse>(out, warehouses(), true, [&](Warehouse* w) { w->save(out); });
    save_list<Henchman>(out, staff(), true, [&](Henchman* e) { out.put(*e); });
    save_list<Score>(out, scores(), false, [&](Score* s) { out.write(s, sizeof *s); });
}

void Company::read(Reader& in) {
    CompanyPorts& ports = company_ports();
    for (const Part p : kHead) in.read(&field<uint8_t>(p.offset), p.bytes);
    in.get<uint8_t>();
    for (const Part p : kBody) in.read(&field<uint8_t>(p.offset), p.bytes);
    if (ports.save_version() < kFirstVersionWithMissionCounts) missions_achieved() = missions_failed() = 0;
    else {
        in.read(&missions_achieved(), 4);
        in.read(&missions_failed(), 4);
    }
    const int32_t house = in.get<int32_t>();
    headquarters() = house == -1 ? nullptr : game().city().buildings().at<Building>(house);

    read_list(in, advertising(), [&] { auto* const a = allocate<Advertising>(Advertising::kBytes); ports.load(a, in); return a; });
    const auto recipe = [&] {
        auto* const r = allocate<Recipe>(Recipe::kBytes);
        r->toppings().create(0);
        r->vtable() = host().vtable(Class::Recipe);
        r->load(in, ports.save_version());
        return r;
    };
    const int32_t count = in.get<int32_t>();
    if (count < 0 || count > kMostSavedEntries) { in.fail(); return; }
    read_list_with_ids(in, recipes(), count, recipe);
    contest_recipe() = in.get<int32_t>() == 1 ? recipe() : nullptr;
    read_list_with_ids(in, restaurants(), in.get<int32_t>(), [&] { auto* const r = allocate<Restaurant>(Restaurant::kBytes); ports.load(r, in, this); return r; });
    read_list(in, statements(), [&] { return allocate<Statement>()->load(in); });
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
