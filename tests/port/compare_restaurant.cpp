#include "compare_restaurant.h"
#include <algorithm>
#include <random>

using namespace pc2;
using namespace pc2::live;
using sim::Restaurant;
namespace {
constexpr uint32_t kAll = uint32_t(-1);
const auto kSaves = testing::Values("one-restaurant.piz", "staff-and-chair.piz", "third-quarter.piz", "campaign-london.piz");
const auto name_of = [](const auto& info) { std::string s = info.param; s.resize(s.find('.')); std::ranges::replace(s, '-', '_'); return s; };
INSTANTIATE_TEST_SUITE_P(Saves, RestaurantCompare, kSaves, name_of);

struct Dice {
    std::mt19937 engine;
    int operator()(int low, int high) { return low + int(engine() % uint32_t(high - low + 1)); }
    float amount() { return float((*this)(-2'000'000, 9'000'000)) / 128.0f / 3.0f; }
};
// Every state is as possible in a game, though more extreme than usual.
void shake(Restaurant& r, sim::Game& g, Dice& dice) {
    using namespace sim;
    Company& c = *g.company(r.company());
    Player& p = *g.player(c.player());
    g.clock().hour = uint8_t(dice(0, 23));
    g.clock().shown_quarter = uint8_t(dice(0, 3));
    g.clock().days = uint16_t(dice(0, 130));
    p.rating_malus() = dice(0, 4); p.extra_rating_malus() = dice(0, 3);
    Player& first = *g.player(0);
    Player::Missions& m = *first.missions();
    for (int32_t* v : {&m.fast_ovens(), &m.slow_ovens()}) *v = std::max(dice(-6, 5), 0);
    m.layout_bonus() = dice(0, 1); m.layout_malus() = dice(0, 1);
    first.tasks()->kind(dice(0, 2)) = dice(0, 3) ? 1 : Player::Tasks::kCustomWalls;
    c.guard_weight() = dice(0, 3);

    r.stars() = dice(0, 5); r.music() = dice(-1, 8); r.victims() = std::max(dice(-5, 3), 0);
    r.walls() = dice(0, 4); r.flooring() = dice(0, 4); r.size() = dice(0, 2);
    r.haggling() = dice(-100, 100); r.courtesy() = dice(-100, 100); r.staff_pressure() = dice(-100, 100);
    for (int h = 0; h < 24; ++h) r.open_hours()[h] = uint8_t(dice(0, 3) != 0);
    r.menu_rated() = r.room_rated() = 0;

    const bool other_types = dice(0, 1);
    for (int i = 0; i < r.furniture().count; ++i) {
        Furniture& f = *r.furniture().at<Furniture>(i);
        f.condition() = dice(0, 100);
        f.taken_by() = dice(0, 2) ? 0 : 1;
        if (other_types && !dice(0, 4)) { f.type() = dice(0, g.furniture_types().count - 1); f.variant() = dice(0, 1); }
    }
    r.manager() = nullptr;
    for (int i = 0; i < r.staff().count; ++i) {
        Shift& s = *r.staff().at<Shift>(i);
        s.slot = dice(-1, 7);
        Employee& e = *s.employee;
        e.base_skill() = dice(0, 100); e.base_speed() = dice(0, 100); e.motivation() = dice(0, 100); e.base_health() = dice(0, 100);
        e.age() = dice(17, 70); e.job() = Job(dice(0, 3)); e.wage() = dice(10, 500);
        if (dice(0, 3)) r.manager() = &e;
    }
    for (int i = 0; i < r.stocks().count; ++i) {
        Stock& s = *r.stocks().at<Stock>(i);
        s.grams = dice(0, 200'000); s.freshness = dice(-30, 150); s.fresh_when_bought = dice(0, 1000); s.unknown_c = dice(0, 1000);
        s.price = float(dice(1, 300)) / 100; s.delivered = dice(0, 2) != 0;
    }
    if (Building* const b = r.building().get()) {
        if (b->room()) b->room()->advertising() = dice(0, 600);
        for (int i = 0; i < b->people().count; ++i) {
            Person* const person = g.people().at<Person>(int32_t(b->people().find(i)));
            constexpr int kKinds[] = {0x0d, 0x0f, 0x11, 0x13, 0x14, 0x16, 0x17, 0x1a, 0x1b, 0x1c, 0x1d, 0x21, 7};
            if (person) person->kind() = kKinds[dice(0, 12)];
        }
    }
    for (int s = 0; s < kSlots; ++s) {
        SlotReport& report = r.reports()[s];
        report.steps = int16_t(dice(0, 3) ? dice(1, 144) : 0);
        report.guests = int16_t(dice(0, 90));
        report.pressure = dice(-3000, 3000);
        for (int j = 0; j < 4; ++j) { report.present[j] = int16_t(dice(0, 3) ? dice(1, 144) : 0); report.idle[j] = int16_t(dice(0, 150)); }
    }
}

void add_campaign(Restaurant& r) {
    auto* const c = guest::ptr<int32_t>(guest::alloc(0x80));
    c[1] = 1; c[2] = 2; c[3] = r.number(); c[4] = 2; c[5] = 5; c[9] = 10; c[10] = 100;
    RestaurantCompare::game_object().company(r.company())->campaigns().add(c);
}
constexpr uint32_t kTypes[] = {kAll, 0, 1, 2, 3, 4, 5, 6, 7};
} // namespace

TEST_P(RestaurantCompare, Books) {
    ASSERT_NO_FATAL_FAILURE(load_save());
    if (IsSkipped()) return;
    on_guest([] {
        const auto all = restaurants();
        const uint32_t year = game_object().clock().year;
        for (Restaurant* r : all) { // more days than the saves have
            for (uint32_t day = 0; day < 5; ++day) {
                const guest::addr account = guest::call(0x54e221, {sim::Account::kBytes});
                guest::thiscall(0x4010f0, account, {day + 3, year + day / 3});
                r->accounts().add(account);
            }
        }
        const auto fill = [&](Restaurant& r, Dice& dice) {
            for (int a = 0; a < r.accounts().count; ++a) {
                sim::Account& account = *r.accounts().at<sim::Account>(a);
                for (int i = 0; i < sim::kIncomes; ++i) account.income()[i] = dice.amount();
                for (int i = 0; i < sim::kExpenses; ++i) account.expenses()[i] = dice.amount();
            }
            for (int t = 0; t < 9; ++t) {
                for (int s = 0; s < 9; ++s) {
                    r.guests_today()[t][s] = dice(0, 900); r.guests_yesterday()[t][s] = dice(0, 900);
                    r.sales_today()[t][s] = dice.amount(); r.sales_yesterday()[t][s] = dice.amount();
                }
                for (int& n : r.guests_by_day()[t]) n = dice(0, 900);
                r.guests_lost()[t] = dice(0, 900);
            }
            for (auto& which : r.statistics()) for (auto& day : which) for (int& n : day) n = dice(0, 900);
        };
        check("queries", 5000, [&] {
            Dice dice{std::mt19937(1)};
            for (const uint16_t today : {0, 1, 7, 100, 130}) {
                game_object().clock().days = today;
                for (Restaurant* r : all) {
                    fill(*r, dice);
                    note(call(0x47a4a0, r), "most guests of a day {}", today);
                    note(call(0x47a8e0, r), "highest statistic");
                    note(call_float(0x47a620, r), "best sales");
                    note(call_float(0x47a7b0, r), "highest expense group {}", today);
                    for (uint32_t day = kAll; day != 9; ++day) {
                        const uint32_t account = call(0x477c20, r, {day});
                        note(account, "account {}", day);
                        for (const uint32_t y : {kAll, year, year + 1, year + 9}) {
                            note(call_float(0x477f50, r, {y, day}), "sales {} {}", y, day);
                            for (uint32_t kind = kAll; kind != 25; ++kind) {
                                note(call_float(0x477fe0, r, {kind, y, day}), "income {} {} {}", int(kind), y, day);
                                note(call_float(0x478090, r, {kind, y, day}), "expenses {} {} {}", int(kind), y, day);
                            }
                        }
                        for (uint32_t group = 0; group < 8; ++group) note(call_float(0x47a670, r, {group, day}), "expense group {} {}", group, day);
                        note(call(0x47a590, r, {day}), "most guests of yesterday {}", day);
                    }
                    for (const uint32_t type : kTypes) {
                        note(call(0x47a820, r, {type}), "lost guests {}", type);
                        for (const uint32_t day : {kAll, 0u, 5u, 99u, 100u}) note(call(0x47a430, r, {type, day}), "guests {} {}", type, day);
                        for (uint32_t slot = kAll; slot != 9; ++slot) {
                            note(call(0x47a4f0, r, {type, slot}), "guests of yesterday {} {}", type, slot);
                            note(call(0x47a540, r, {type, slot}), "guests of today {} {}", type, slot);
                            note(call_float(0x47a5d0, r, {type, slot}), "sales of yesterday {} {}", type, slot);
                        }
                    }
                    for (uint32_t which = 0; which < 5; ++which)
                        for (uint32_t slot = 0; slot < 9; ++slot) for (uint32_t day = 0; day < 2; ++day) note(call(0x47a850, r, {which, slot, day}), "statistic {} {} {}", which, slot, day);
                }
            }
        });
        for (const bool loading : {false, true}) {
            check(loading ? "money while loading" : "money", 200, [&] {
                Dice dice{std::mt19937(2)};
                game_object().loading() = loading;
                for (int round = 0; round < 40; ++round) {
                    for (Restaurant* r : all) {
                        sim::Company& c = *game_object().company(r->company());
                        c.money() = round % 5 == 0 ? 999'999'000.0 : round % 5 == 1 ? -5'000.25 : dice.amount();
                        c.hours_in_debt() = 7;
                        game_object().clock().hour = uint8_t(dice(0, 23));
                        const uint32_t kind = uint32_t(dice(0, 25)), day = dice(0, 1) ? kAll : uint32_t(dice(0, 9));
                        const float amount = dice.amount() / (round % 3 ? 100 : 1);
                        call(0x477c80, r, {kind, port::bits(amount), day});
                        note(uint32_t(c.hours_in_debt()), "earn {} {} {}", kind, amount, day);
                        note(c.money(), "money after earning");
                        for (const uint32_t check_first : {0u, 1u}) note(call(0x477e40, r, {kind % 25, port::bits(dice.amount() / 7), check_first, day}) & 0xff, "spend {} {}", kind, check_first);
                        note(c.money(), "money after spending");
                    }
                }
            });
        }
    });
}

TEST_P(RestaurantCompare, Ratings) {
    ASSERT_NO_FATAL_FAILURE(load_save());
    if (IsSkipped()) return;
    on_guest([] {
        const auto all = restaurants();
        for (Restaurant* r : all) add_campaign(*r);
        const guest::addr out = guest::alloc(64);
        // How often two locks were taken, the one of the lists and the one of the heap: the original rates every pizza twice.
        const CompareOptions options{.ignore = {{0x579b04, 8}, {0x585798, 8}}};
        for (uint32_t seed = 0; seed < 4; ++seed) {
            check("ratings", 4000, [&] {
                Dice dice{std::mt19937(seed)};
                for (int round = 0; round < 25; ++round) {
                    for (Restaurant* r : all) {
                        shake(*r, game_object(), dice);
                        call(0x478880, r); // staff
                        note(uint32_t(r->manager().value), "manager");
                        for (const uint32_t type : kTypes) {
                            note(call(0x478320, r, {type}), "menu rating {}", type);
                            note(call(0x4783c0, r, {type}), "price rating {}", type);
                            note(call(0x4787f0, r, {type}), "staff rating {}", type);
                            note(call(0x478be0, r, {type}), "room rating {}", type);
                            note(call(0x478420, r, {type, out}), "advertising rating {}", type);
                            note(guest::ref<uint32_t>(out), "advertising exists");
                            note(call(0x47a000, r, {type}), "people bonus {}", type);
                            for (const uint32_t with_advertising : {0u, 1u}) note(call(0x47a3b0, r, {type, with_advertising}), "rating {} {}", type, with_advertising);
                            if (type != kAll) {
                                note(call(0x47d910, r, {uint32_t(dice(0, 9)), type}), "baking rating {}", type);
                                for (const uint32_t only_music : {1u, 0u}) { call(0x479ef0, r, {type, only_music}); note(uint32_t(r->comfort_ratings()[type]), "comfort {}", type); }
                            }
                        }
                        for (int t = 0; t < sim::kGuestTypes; ++t) {
                            note(uint32_t(r->menu_ratings()[t]), "menu {}", t); note(uint32_t(r->price_ratings()[t]), "price {}", t);
                            note(uint32_t(r->staff_ratings()[t]), "staff {}", t);
                            note(uint32_t(r->style_ratings()[t]), "style {}", t); note(uint32_t(r->layout_ratings()[t]), "layout {}", t);
                        }
                        note(call(0x4781e0, r), "stock level");
                        note(call(0x478250, r), "motivation");
                        for (uint32_t job = 0; job < 4; ++job) {
                            note(call(0x4782a0, r, {job}), "job load {}", job);
                            note(call(0x47aac0, r, {job}), "staff of job {}", job);
                        }
                        note(call(0x47aac0, r, {kAll}), "staff");
                        note(call(0x479db0, r), "condition");
                        note(call(0x478140, r), "temperature"); note(call(0x479c20, r), "cold"); note(call(0x47c830, r), "heaters needed");
                        note(call_float(0x47ab20, r), "purchase factor"); note(call(0x47aba0, r), "courtesy bonus");
                        note(call_float(0x47ac10, r), "speed factor"); note(call(0x47aca0, r), "pressure effect");
                        const int32_t litter = r->litter().count;
                        r->litter().count = r->litter().live = dice(0, 40);
                        note(call(0x4781b0, r), "cleanliness");
                        r->litter().count = r->litter().live = litter;
                        for (int i = 0; i < r->staff().count; ++i) {
                            sim::Employee* const e = r->staff().at<sim::Shift>(i)->employee.get();
                            call(0x478ae0, r, {at(e), out});
                            for (uint32_t t = 0; t < 8; ++t) { note(guest::ref<uint32_t>(out + t * 4), "employee {} {}", i, t); note(call(0x477120, r, {at(e), t}), "on shift {} {}", i, t); }
                        }
                        note(call(0x477120, r, {0, 3}), "nobody on shift");
                    }
                }
            }, options);
        }
    });
}

TEST_P(RestaurantCompare, FurnitureMeasures) {
    ASSERT_NO_FATAL_FAILURE(load_save());
    if (IsSkipped()) return;
    on_guest([] {
        const auto all = restaurants();
        const guest::addr out = guest::alloc(8), plan = guest::alloc(sizeof(sim::FloorPlan));
        check("measures", 5000, [&] {
            Dice dice{std::mt19937(5)};
            for (int round = 0; round < 30; ++round) {
                for (Restaurant* r : all) {
                    shake(*r, game_object(), dice);
                    std::memset(guest::ptr(plan), 0, sizeof(sim::FloorPlan));
                    guest::thiscall(0x4fbae0, game_object().field<uint32_t>(0x90), {at(r->map().get()), plan});
                    auto& cells = guest::ref<sim::FloorPlan>(plan).cells;
                    if (round % 3 == 2) for (auto& cell : cells) if (cell.use >= 0 && !dice(0, 3)) cell.use = int16_t(dice(0, 3));
                    for (uint32_t kind = 0; kind < 12; ++kind) {
                        note(call(0x47cc10, r, {kind}), "furniture {}", kind); note(call(0x47ccd0, r, {kind}), "group {}", kind);
                        note(call(0x47c9a0, r, {kind}) & 0xff, "mean condition {}", kind); note(call(0x47ca80, r, {kind}) & 0xff, "mean grade {}", kind);
                        note(call(0x47cb70, r, {kind}), "oven size {}", kind);
                        call(0x47cd80, r, {kind, out, out + 4});
                        note(guest::ref<uint32_t>(out), "most common type {}", kind); note(guest::ref<uint32_t>(out + 4), "most common variant {}", kind);
                        note(call(0x47cc70, r, {guest::ref<uint32_t>(out), guest::ref<uint32_t>(out + 4)}), "same {}", kind);
                    }
                    note(call(0x47c8a0, r) & 0xff, "mean grade");
                    for (int i = 0; i < game_object().furniture_types().count; ++i)
                        note(call(0x47acf0, r, {game_object().furniture_types().find(i)}), "baking steps {}", i);
                    call(0x479120, r); call(0x4791e0, r); call(0x479290, r);
                    for (int s = 0; s < sim::kStyles; ++s) note(uint32_t(r->style_shares()[s]), "style share {}", s);
                    note(uint32_t(r->uniformity()), "uniformity"); note(uint32_t(r->style_purity()), "purity");
                    const uint32_t room = call(0x4793b0, r, {plan});
                    note(room, "cells"); note(uint32_t(r->fullness()), "fullness");
                    note(call(0x479530, r, {plan}), "seats");
                    call(0x4795e0, r, {plan}); note(uint32_t(r->chairs_per_table()), "chairs per table");
                    call(0x479620, r, {room, plan}); note(uint32_t(r->evenness()), "evenness");
                    call(0x479960, r, {plan}); note(uint32_t(r->free_sides()), "free sides");
                    call(0x479a40, r); note(uint32_t(r->decoration()), "decoration");
                    call(0x479ab0, r); note(uint32_t(r->extras()), "extras");
                    call(0x479ae0, r); note(uint32_t(r->oven_grade()), "oven grade");
                    note(call(0x479b00, r, {plan}), "crowding");
                    for (const int chairs : {r->chairs_per_table(), 0, 3}) { r->chairs_per_table() = chairs; call(0x479ca0, r, {plan}); note(uint32_t(r->layout_faults()), "faults"); }
                    for (uint32_t i = 0; i < 60; ++i) {
                        const uint32_t row = uint32_t(dice(2, 76)), column = uint32_t(dice(2, 76));
                        note(call(0x479750, r, {row, column, plan}), "free sides {} {}", row, column);
                    }
                    for (int i = 0; i < r->furniture().count; ++i) {
                        sim::Furniture* const f = r->furniture().at<sim::Furniture>(i);
                        note(call(0x47cd30, r, {uint32_t(f->column()), uint32_t(f->row())}), "furniture at {}", i);
                        for (int k = 0; k < 6; ++k) {
                            const uint32_t row = uint32_t(dice(1, 77)), column = uint32_t(dice(1, 77));
                            note(call(0x479460, r, {row, column, at(f), plan}), "seat {} {} {}", i, row, column);
                        }
                    }
                    note(call(0x47cd30, r, {kAll, kAll}), "nothing there");
                    for (int32_t* v : {&r->uniformity(), &r->style_purity(), &r->evenness(), &r->decoration(), &r->fullness()}) *v = dice(0, 100);
                    r->free_sides() = dice(0, 8); r->chairs_per_table() = dice(0, 8);
                    for (int s = 0; s < sim::kStyles; ++s) r->style_shares()[s] = dice(0, 100);
                    call(0x478eb0, r); call(0x478f60, r);
                    for (int t = 0; t < sim::kGuestTypes; ++t) { note(uint32_t(r->style_ratings()[t]), "style {}", t); note(uint32_t(r->layout_ratings()[t]), "layout {}", t); }
                }
            }
        });
    });
}
