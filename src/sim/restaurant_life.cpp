// How restaurants begin, grow and end, and how they are saved.
#include <array>
#include <cstdio>
#include <cstring>
#include <strings.h>
#include "sim/influence.h"
#include "sim/restaurant_internal.h"

namespace pc2::sim {
namespace {
constexpr int kLargest = 2;
constexpr const char* kSizes[] = {"KLEIN", "MITTEL", "GROSS"};     // in the names of files
constexpr const char* kFloors[] = {"EINF", "RUST", "MODE", "EDEL"};
constexpr const char* kEmptyRooms[] = {"Iso_Filiale_roh_klein.iso", "Iso_Filiale_roh_mittel.iso", "Iso_Filiale_roh_gross.iso"};

template <class Visit> void each_list(Restaurant& r, Visit visit) {
    for (List* const l : {&r.accounts(), &r.staff(), &r.furniture(), &r.orders(), &r.meals(), &r.deliveries(), &r.stocks(), &r.served(), &r.litter()})
        visit(*l);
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

constexpr int kStyleShares = kStyles + 1;
auto fields_in_file(Restaurant& r) {
    return std::to_array<SavedField>({
        saved(r.name(), Restaurant::kNameBytes), saved(r.pending_change()), saved(r.style()), saved(r.warnings()), saved(r.company()), saved(r.city()),
        saved(r.number()), saved(r.opened_on()), saved(r.guests_today()), saved(r.guests_yesterday()), saved(r.guests_by_day()),
        saved(r.guests_lost(), Restaurant::kGuestRows), saved(r.sales_today()), saved(r.sales_yesterday()), saved(r.statistics()), saved(r.margin_percent()),
        saved(r.margin_fixed()), saved(r.least_freshness()), saved(r.least_condition()), saved(r.courtesy()), saved(r.staff_pressure()), saved(r.haggling()),
        saved(r.music()), saved(r.closed()), saved(r.bought()), saved(r.rent()), saved(r.menu_rated()), saved(r.room_rated()), saved(r.furniture_money()),
        saved(r.furniture_moves(), 2), saved(r.reports(), kSlots), saved(r.report()), saved(r.menu_ratings(), kGuestGroups),
        saved(r.price_ratings(), kGuestGroups), saved(r.staff_ratings(), kGuestGroups), saved(r.style_ratings(), kGuestGroups),
        saved(r.layout_ratings(), kGuestGroups), saved(r.comfort_ratings(), kGuestGroups), saved(r.style_shares(), kStyleShares), saved(r.uniformity()),
        saved(r.style_purity()), saved(r.fullness()), saved(r.evenness()), saved(r.free_sides()), saved(r.chairs_per_table()), saved(r.decoration()),
        saved(r.extras()), saved(r.oven_grade()), saved(r.unused_1874()), saved(r.layout_faults()), saved(r.size()), saved(r.guests_by_sex()),
        saved(r.guests_lost_to()), saved(r.victims()), saved(r.flooring()), saved(r.wallpaper()), saved(r.style_of_room()), saved(r.official_expected()),
        saved(r.unused_19b4()), saved(r.stars()), saved(r.dark()), saved(r.unused_1a21()), saved(r.visits_by_punks()), saved(r.visits_by_thugs()),
        saved(r.visits_by_couriers()), saved(r.visits_by_gangsters()), saved(r.furnish_style()), saved(r.furnish_money()), saved(r.furnish_floor()),
        saved(r.furnish_walls()), saved(r.sold_out_told()), saved(r.hours_with_vermin()), saved(r.hours_with_victims()),
    });
}
constexpr int kFirstVersionWithPlans = 0x2c;    // that saves computer_plans()

} // namespace

void Restaurant::construct(int size, int company, int city) {
    each_list(*this, [](List& l) { l.create(0); });
    vtable() = host().vtable(Class::Restaurant);
    this->company() = company;
    this->city() = city;
    this->size() = size;
    number() = -1;
    style() = 0;
    warnings() = 0;
    pending_change() = NoChange;
    std::memset(&guests_today(), 0, 2 * (sizeof guests_today() + sizeof sales_today()));   // and those of yesterday
    std::fill_n(&guests_by_day()[0][0], kGuestRows * kChartDays, 0);
    std::fill_n(guests_lost(), kGuestRows, 0);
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
    bought() = 1;
    closed() = 0;
    menu_rated() = room_rated() = 0;
    start_furnishing(0);
    std::fill_n(menu_ratings(), 3 * kGuestGroups, 0);                // of menu, prices and staff
    victims() = 0;
    std::ranges::fill(official_expected(), uint8_t(0));
    visits_by_punks() = visits_by_thugs() = visits_by_couriers() = visits_by_gangsters() = 0;
    computer_plans() = 0;
    std::fill_n(&guests_by_sex()[0][0], kGuestGroups * 2, 0);
    std::fill_n(&guests_lost_to()[0][0], kGuestGroups * kCompanies, 0);
    std::ranges::fill(unused_19b4(), 0);
    flooring() = style_of_room() = kBare;
    wallpaper() = 0;
    dark() = unused_1a21() = 0;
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
    accounts().add(new_account(now.days, now.year));
    create_stocks();
    staff_changed();
}
void Restaurant::destroy() {
    vtable() = host().vtable(Class::Restaurant);
    building()->destroyed() = 0;
    if (Influence* const influence = building()->influence().get()) {
        building()->influence() = nullptr;
        host().release(influence);
    }
    release_all(&staff());
    host().destroy(map().get());
    for (List* const l : {&furniture(), &accounts()}) for (int i = 0; i < l->count; ++i) host().destroy(l->at<Object>(i));
    for (List* const l : {&served(), &stocks()}) for (int i = 0; i < l->count; ++i) host().release(l->at<void>(i));
    building()->remove_from_small_map();
    forget_rivals();
    for (List* const l : {&litter(), &served(), &stocks(), &deliveries(), &meals(), &orders(), &furniture(), &staff(), &accounts()}) l->destroy();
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
            for (int i = 0; i < other->restaurants().count; ++i)
                if (Restaurant* const r = other->restaurants().at<Restaurant>(i); r && !strcasecmp(r->name(), wanted)) return true;
        }
        return false;
    };
    const char* chosen = nullptr;
    constexpr int kAttempts = 30;
    for (int attempt = 0; attempt < kAttempts; ++attempt) {
        constexpr uint32_t kLast = 69;
        chosen = phrases::kRestaurantNames[random().in_range(0, kLast)];
        if (!taken(chosen)) break;
    }
    std::strcpy(name(), chosen);
}

void Restaurant::move_into(Building* house) {
    building() = house;
    house->destroyed() = 0;
    Influence* influence = house->influence().get();
    if (!influence) house->influence() = influence = static_cast<Influence*>(host().allocate(Influence::kBytes))->create(size(), company());
    else {
        influence->set_size(size());
        influence->set_company(company());
    }
    influence->medals() = 0;
    influence->advertising() = 0;
    forget_rivals();
}

void Restaurant::show_flooring(int kind, int pattern) {
    char file[128];
    if (kind == kBare) std::snprintf(file, sizeof file, "FILIALE_%s_BODENROH00.spr", kSizes[size()]);
    else std::snprintf(file, sizeof file, "FILIALE_%s_BODEN%s%02d.spr", kSizes[size()], kFloors[kind], pattern + 1);
    map()->load_floor(file);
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
        p.set_job(Job::None);
        p.go_to(p.need_home(), Errand::GoHome);
        p.set_gait(false);
    }
    closed() = 1;
    if (game().shown_map() == map()) {
        set_shown_map(game(), nullptr);
        set_background(game(), size() == 0 ? "BAUHINTERGRUND_MITTEL.tga" : "BAUHINTERGRUND_GROSS.tga");
    }
    forget_reports();
    Map* const larger = load_empty_room(*this, size() + 1);
    maps().add(larger);
    game().lock(false);
    ++size();
    maps().remove_item(address_of(map().get()));
    host().destroy(map().get());
    map() = larger;
    constexpr int kInside = 4;
    if (game().view() == kInside && !game().shown_map() && game().shown_restaurant().get() == this) set_shown_map(game(), larger);
    show_flooring(kBare, wallpaper());
    show_style(kBare);
    building()->influence()->set_size(size());
    game().unlock();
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
    for (const SavedField& f : fields_in_file(*this)) out.write(f.at, f.bytes);
    out.put(computer_plans());
    out.put(own_pizza() ? 1 : 0);
    if (own_pizza()) out.put(company_of(*this).recipes().position_of(address_of(own_pizza().get())));
    out.put(maps().id_of(address_of(map().get())));
    out.put(accounts().count);
    for (int i = 0; i < accounts().count; ++i) accounts().at<Account>(i)->save(out);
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
    for (List* const guests : {&orders(), &meals(), &deliveries()}) {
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
    for (const SavedField& f : fields_in_file(*this)) in.read(f.at, f.bytes);
    if (map_ports().save_version() < kFirstVersionWithPlans) computer_plans() = 0;
    else in.get(computer_plans());
    City& c = *game().city(city());
    own_pizza() = in.get<int32_t>() == 1 ? owner.recipes().at<Recipe>(in.get<int32_t>()) : nullptr;
    map() = maps().at<Map>(in.get<int32_t>());
    show_flooring(flooring(), wallpaper());
    show_style(style_of_room());
    for (int left = in.get<int32_t>(); left > 0; --left) accounts().add(static_cast<Account*>(host().allocate(Account::kBytes))->load(in));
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
    for (List* const guests : {&orders(), &meals(), &deliveries()})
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
