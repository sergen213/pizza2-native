// How restaurants begin, grow and end, and how they are saved.
#include <cstdio>
#include <cstring>
#include <strings.h>
#include "sim/restaurant_internal.h"

namespace pc2::sim {
namespace {
constexpr int kLargest = 2;
constexpr const char* kSizes[] = {"KLEIN", "MITTEL", "GROSS"};     // in the names of files
constexpr const char* kFloors[] = {"EINF", "RUST", "MODE", "EDEL"};
constexpr const char* kEmptyRooms[] = {"Iso_Filiale_roh_klein.iso", "Iso_Filiale_roh_mittel.iso", "Iso_Filiale_roh_gross.iso"};

template <class Visit> void each_list(Restaurant& r, Visit visit) {
    for (List* const l : {&r.accounts(), &r.staff(), &r.furniture(), &r.orders(), &r.meals(), &r.replacements(), &r.stocks(), &r.served(), &r.litter()}) visit(*l);
}
List& maps() { return map_ports().library().maps(); }
Map* load_empty_room(Restaurant& r, int size) {
    Map* const map = static_cast<Map*>(host().allocate(Map::kBytes));
    map->vtable() = host().vtable(Class::Map);
    map->create(map_ports().library(), kEmptyRooms[size]);
    if (!map->footpath_count()) {
        map->mark_furniture(r);
        map->build_footpaths();
    }
    return map;
}

// The plain fields in the order of saved games.
struct Part { uint16_t offset, bytes; };
constexpr Part kParts[] = {
    {0x04, 0x20}, {0x2c, 4}, {0x24, 4}, {0x28, 4}, {0x30, 4}, {0x34, 4}, {0x3c, 4}, {0x40, 4}, {0x44, 0x144}, {0x188, 0x144}, {0x554, 0xe10}, {0x1364, 0x24},
    {0x2cc, 0x144}, {0x410, 0x144}, {0x1388, 0x48}, {0x13d0, 0x48}, {0x1418, 0x48}, {0x1460, 0x48}, {0x14a8, 4}, {0x14ac, 4}, {0x14c8, 4}, {0x14cc, 4}, {0x14d0, 4},
    {0x14d4, 4}, {0x14c0, 4}, {0x14d8, 4}, {0x16f5, 1}, {0x16f4, 1}, {0x14b0, 4}, {0x1714, 4}, {0x1718, 4}, {0x171c, 4}, {0x1720, 4}, {0x1724, 4}, {0x151c, 0x1a0},
    {0x16bc, 0x34}, {0x177c, 0x20}, {0x179c, 0x20}, {0x17bc, 0x20}, {0x17dc, 0x20}, {0x17fc, 0x20}, {0x181c, 0x20}, {0x183c, 0x14}, {0x1850, 4}, {0x1854, 4}, {0x1858, 4},
    {0x185c, 4}, {0x1860, 4}, {0x1864, 4}, {0x1868, 4}, {0x186c, 4}, {0x1870, 4}, {0x1874, 4}, {0x1878, 4}, {0x38, 4}, {0x1898, 0x40}, {0x18d8, 0xc0}, {0x187c, 4},
    {0x19fc, 4}, {0x1a00, 4}, {0x1a04, 4}, {0x1880, 4}, {0x19b4, 0x10}, {0x14b4, 4}, {0x1a20, 1}, {0x1a21, 1}, {0x1884, 0x10}, {0x1a2c, 4}, {0x1a30, 4}, {0x1a34, 4},
    {0x1a38, 4}, {0x1a24, 4}, {0x14b8, 4}, {0x14bc, 4}};
constexpr int kFirstVersionWithPlans = 0x2c;    // that saves computer_plans()

} // namespace

void Restaurant::construct(int size, int company, int city) {
    each_list(*this, [](List& l) { l.create(0); });
    vtable() = host().vtable(Class::Restaurant);
    this->company() = company;
    this->city() = city;
    this->size() = size;
    number() = -1;
    field<int32_t>(0x24) = 0;
    warnings() = 0;
    pending_change() = NoChange;
    std::fill_n(&field<int32_t>(0x44), 4 * 81, 0);                  // guests and sales of two days
    std::fill_n(&guests_by_day()[0][0], 9 * kChartDays, 0);
    std::fill_n(guests_lost(), 9, 0);
    std::fill_n(&statistics()[0][0][0], kStatistics * 2 * 9, 0);
    margin_percent() = 100;
    margin_fixed() = 10;
    rent() = stars() = 0;
    hours_with_vermin() = hours_with_victims() = 0;
    haggling() = least_freshness() = least_condition() = courtesy() = staff_pressure() = 0;
    manager() = nullptr;
    music() = -1;
    own_pizza() = nullptr;
    std::fill_n(reports(), kSlots, SlotReport{});
    report() = {};
    building() = nullptr;
    field<uint8_t>(0x16f4) = 1;
    closed() = 0;
    menu_rated() = room_rated() = 0;
    start_furnishing(0);
    std::fill_n(menu_ratings(), 3 * kGuestGroups, 0);                // of menu, prices and staff
    victims() = 0;
    std::fill_n(&field<int32_t>(0x1880), 5, 0);
    computer_plans() = 0;
    std::fill_n(&guests_by_sex()[0][0], kGuestGroups * 2, 0);
    std::fill_n(&guests_lost_to()[0][0], kGuestGroups * kCompanies, 0);
    std::fill_n(&field<int32_t>(0x19b4), 4, 0);
    flooring() = style_of_room() = kBare;
    wallpaper() = 0;
    dark() = field<uint8_t>(0x1a21) = 0;
    sold_out_told() = 0;
    rivals() = nullptr;
    furnish_style() = 1;
    furnish_money() = furnish_floor() = furnish_walls() = 0;

    map() = load_empty_room(*this, size);
    show_flooring(flooring(), wallpaper());
    show_style(style_of_room());
    maps().add(map().get());
    const Clock& now = game().clock();
    opened_on() = now.days;
    accounts().add(ports().create_account(now.days, now.year));
    create_stocks();
    staff_changed();
}
void Restaurant::destroy() {
    vtable() = host().vtable(Class::Restaurant);
    building()->destroyed() = 0;
    if (Advertising* const signs = building()->advertising().get()) {
        building()->advertising() = nullptr;
        ports().destroy(signs);
    }
    release_all(&staff());
    ports().destroy(map().get());
    for (List* const l : {&furniture(), &accounts()}) for (int i = 0; i < l->count; ++i) ports().destroy(l->at<Object>(i));
    for (List* const l : {&served(), &stocks()}) for (int i = 0; i < l->count; ++i) host().release(l->at<void>(i));
    ports().building_is_free(*building());
    forget_rivals();
    for (List* const l : {&litter(), &served(), &stocks(), &replacements(), &meals(), &orders(), &furniture(), &staff(), &accounts()}) l->destroy();
}
void* Restaurant::destroy_and_release(int release) {
    destroy();
    if (release & 1) host().release(this);
    return this;
}
void release_all(List* list) {
    for (int i = 0; i < list->count; ++i) if (void* const p = list->at<void>(i)) host().release(p);
    list->clear();
}

// A name that no other restaurant has, or after thirty attempts any.
void Restaurant::choose_name() {
    const auto taken = [](const char* wanted) {
        for (int c = 0; c < kCompanies; ++c) {
            Company* const other = game().company_or_none(c);
            if (!other) continue;
            for (int i = 0; i < other->restaurants().count; ++i) if (Restaurant* const r = other->restaurants().at<Restaurant>(i); r && !strcasecmp(r->name(), wanted)) return true;
        }
        return false;
    };
    const char* chosen = nullptr;
    for (int attempt = 0; attempt < 30; ++attempt) {
        constexpr uint32_t kLast = 69;
        chosen = ports().restaurant_name(int(random().in_range(0, kLast)));
        if (!taken(chosen)) break;
    }
    std::strcpy(name(), chosen);
}

void Restaurant::move_into(Building* house) {
    building() = house;
    house->destroyed() = 0;
    Advertising* signs = house->advertising().get();
    if (!signs) house->advertising() = signs = ports().construct_advertising(host().allocate(Advertising::kBytes), size(), company());
    else ports().renew_advertising(*signs, size(), company());
    signs->effect() = 0;
    signs->field<int32_t>(0x10) = 0;
    signs->field<int32_t>(0x14) = 0;
    forget_rivals();
}

void Restaurant::show_flooring(int kind, int pattern) {
    char file[128];
    if (kind == kBare) std::snprintf(file, sizeof file, "FILIALE_%s_BODENROH00.spr", kSizes[size()]);
    else std::snprintf(file, sizeof file, "FILIALE_%s_BODEN%s%02d.spr", kSizes[size()], kFloors[kind], pattern + 1);
    ports().load_floor(*map(), file);
}
void Restaurant::show_style(int kind) {
    map()->apply_style(Map::RoomSize(size()), Map::Style(kind));
    map()->changed() = 1;
    style_of_room() = kind;
}

// The next larger room, empty. Until the builders have finished the restaurant stays closed.
void Restaurant::enlarge() {
    if (size() == kLargest) return;
    clear_room(0);
    remove_all_stocks();
    const int workers = staff().count;
    for (int i = 0; i < workers; ++i) {
        Employee& e = employee_at(staff(), i);
        Person& p = *e.person();
        if (e.profession() != Profession::ErrandBoy || p.job() != Job::FillStock) continue;
        ports().set_job(p, Job::None);
        ports().go_to(p, Errand::GoHome, *p.home());
        ports().set_carrying(p, false);
    }
    closed() = 1;
    if (game().shown_map() == map()) {
        ports().show_map(nullptr);
        ports().show_background(size() == 0 ? "BAUHINTERGRUND_MITTEL.tga" : "BAUHINTERGRUND_GROSS.tga");
    }
    forget_reports();
    Map* const larger = load_empty_room(*this, size() + 1);
    maps().add(larger);
    ports().lock_views();
    ++size();
    maps().remove_item(address_of(map().get()));
    ports().destroy(map().get());
    map() = larger;
    constexpr int kInside = 4;
    if (game().view() == kInside && !game().shown_map() && game().shown_restaurant().get() == this) ports().show_map(larger);
    show_flooring(kBare, wallpaper());
    show_style(kBare);
    ports().resize_advertising(*building()->advertising(), size());
    ports().unlock_views();
    create_stocks();
    game().city(city())->start_work(*building(), Work::Restaurant, company(), BuildingType::Any, -1);
    check_menu();
    check_staff();
    check_stock();
    check_equipment();
    staff_changed();
    map()->changed() = 1;
}

void Restaurant::save(Writer& out) {
    City& c = *game().city(city());
    for (const Part& p : kParts) out.write(&field<uint8_t>(p.offset), p.bytes);
    out.put(computer_plans());
    out.put(own_pizza() ? 1 : 0);
    if (own_pizza()) out.put(company_of(*this).recipes().position_of(address_of(own_pizza().get())));
    out.put(maps().id_of(address_of(map().get())));
    out.put(accounts().count);
    for (int i = 0; i < accounts().count; ++i) ports().save_account(*accounts().at<Account>(i), out);
    out.put(c.buildings().position_of(address_of(building().get())));
    out.put(staff().count);
    for (int i = 0; i < staff().count; ++i) {
        const Shift& s = *staff().at<Shift>(i);
        out.put(s.slot);
        out.put(game().staff().id_of(address_of(s.employee.get())));
    }
    const auto save_furniture = [&out](List& list) {
        out.put(list.count);
        for (int i = 0; i < list.count; ++i) {
            int32_t id;
            Furniture& f = *entry<Furniture>(list, i, id);
            out.put(id);
            f.save(out);
        }
    };
    save_furniture(furniture());
    for (List* const guests : {&orders(), &meals(), &replacements()}) {
        out.put(guests->count);
        for (int i = 0; i < guests->count; ++i) out.put(int32_t(guests->find(i)));
    }
    out.put(stocks().count);
    for (int i = 0; i < stocks().count; ++i) {
        int32_t id;
        Stock* const s = entry<Stock>(stocks(), i, id);
        out.put(id);
        out.put(*s);
    }
    out.put(served().count);
    for (int i = 0; i < served().count; ++i) out.put(*served().at<Order>(i));
    save_furniture(litter());
}
void Restaurant::construct(Reader& in, Company& owner) {
    each_list(*this, [](List& l) { l.create(0); });
    vtable() = host().vtable(Class::Restaurant);
    rivals() = nullptr;
    load(in, owner);
}
void Restaurant::load(Reader& in, Company& owner) {
    for (const Part& p : kParts) in.read(&field<uint8_t>(p.offset), p.bytes);
    if (map_ports().save_version() < kFirstVersionWithPlans) computer_plans() = 0;
    else in.get(computer_plans());
    City& c = *game().city(city());
    own_pizza() = in.get<int32_t>() == 1 ? owner.recipes().at<Recipe>(in.get<int32_t>()) : nullptr;
    map() = maps().at<Map>(in.get<int32_t>());
    show_flooring(flooring(), wallpaper());
    show_style(style_of_room());
    for (int left = in.get<int32_t>(); left > 0; --left) accounts().add(ports().load_account(host().allocate(Account::kBytes), in));
    const int house = in.get<int32_t>();
    building() = house == -1 ? nullptr : c.buildings().at<Building>(house);
    for (int left = in.get<int32_t>(); left > 0; --left) {
        const int slot = in.get<int32_t>(), employee = in.get<int32_t>();
        Shift* const s = static_cast<Shift*>(host().allocate(sizeof(Shift)));
        s->employee = game().staff().at<Employee>(employee);
        s->slot = slot;
        staff().add(s);
    }
    const auto load_furniture = [&in](List& list) {
        for (int left = in.get<int32_t>(); left > 0; --left) {
            const int id = in.get<int32_t>();
            Furniture* const f = static_cast<Furniture*>(host().allocate(Furniture::kBytes));
            f->vtable() = host().vtable(Class::Furniture);
            f->load(in);
            list.add(address_of(f), id);
        }
    };
    load_furniture(furniture());
    for (List* const guests : {&orders(), &meals(), &replacements()})
        for (int left = in.get<int32_t>(); left > 0; --left) if (const int id = in.get<int32_t>(); id > 0 || guests != &orders()) guests->add(uint32_t(id));
    for (int left = in.get<int32_t>(); left > 0; --left) {
        const int id = in.get<int32_t>();
        Stock* const s = static_cast<Stock*>(host().allocate(sizeof(Stock)));
        in.get(*s);
        stocks().add(address_of(s), id);
    }
    for (int left = in.get<int32_t>(); left > 0; --left) {
        Order* const o = static_cast<Order*>(host().allocate(sizeof(Order)));
        in.get(*o);
        served().add(o);
    }
    load_furniture(litter());
    map()->mark_furniture(*this);
    if (dark()) switch_off(1);
    manager() = nullptr;
    for (int i = 0; i < staff().count; ++i) if (Employee& e = employee_at(staff(), i); e.profession() == Profession::Manager) { manager() = &e; break; }
}
} // namespace pc2::sim
