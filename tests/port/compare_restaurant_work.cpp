// The restaurant at work: staff, ingredients, orders, furniture that changes, people, and the passing of time.
#include "compare_restaurant.h"
#include "game/internal.h"

using namespace pc2;
using namespace pc2::live;
using sim::Restaurant;
namespace {
class RestaurantWork : public RestaurantCompare {};
constexpr uint32_t kAll = uint32_t(-1), kRestaurantBytes = 0x1a3c;
COMPARE_IN_SAVES(RestaurantWork);

sim::Employee* employee(Restaurant& r, int i) { return r.staff().at<sim::Shift>(i)->employee.get(); }
void set_seed(uint32_t seed) { sim::host().random_state() = seed; }
} // namespace

TEST_P(RestaurantWork, StaffQueries) {
    ASSERT_NO_FATAL_FAILURE(load_save());
    if (IsSkipped()) return;
    on_guest([] {
        const auto all = restaurants();
        check("staff", 800, [&] {
            Dice dice{std::mt19937(11)};
            for (int round = 0; round < 20; ++round) {
                for (Restaurant* r : all) {
                    shake(*r, game_object(), dice);
                    game_object().clock().shown_step = uint8_t(dice(0, 11));
                    r->closed() = !dice(0, 5);
                    for (int i = 0; i < r->staff().count; ++i) if (dice(0, 1)) employee(*r, i)->person()->state() = sim::State::Baking;
                    for (const uint32_t job : {0u, 1u, 2u, 3u, kAll}) note(call(0x47e400, r, {job}), "present {}", job);
                    for (const uint32_t ahead : {0u, 5u, 60u, 200u, 3000u}) note(call(0x47e470, r, {ahead}) & 0xff, "open in {} minutes", ahead);
                    r->warnings() = dice(0, 255);
                    call(0x47ec70, r); note(uint32_t(r->warnings()), "staff warnings");
                    call(0x47ed20, r);
                    call(0x47edc0, r); note(uint32_t(r->warnings()), "menu warnings");
                    note(call(0x47f100, r), "equipment"); note(uint32_t(r->warnings()), "equipment warnings");
                    r->menu_rated() = 1;
                    call(0x47ee50, r);
                    for (const int change : {0, int(Restaurant::BlowUp)}) { r->pending_change() = change; call(0x47fb70, r); }
                    r->pending_change() = 0;
                    note(call(0x47c370, r, {0}), "shift of nobody");
                    for (int i = 0; i < r->staff().count; ++i) {
                        note(call(0x47c370, r, {at(employee(*r, i))}), "shift {}", i);
                        for (const uint32_t pizzas : {1u, 5u, 30u, 200u}) note(call(0x47d340, r, {at(employee(*r, i)), pizzas}), "baking time {} {}", i, pizzas);
                    }
                    for (const uint32_t kind : {0x11u, 0x12u, 0x13u, 0x14u, 7u}) note(call(0x480760, r, {kind}), "motivation loss {}", kind);
                    call(0x480740, r); note(uint32_t(r->report().pressure), "pressure");
                    call(0x480690, r);
                    call(0x4805d0, r);
                    for (int h = 0; h < 24; ++h) note(uint32_t(r->open_hours()[h]), "open at {}", h);
                    note(uint32_t(r->style_of_room()), "walls");
                }
            }
        });
    });
}

TEST_P(RestaurantWork, HireAndDismiss) {
    ASSERT_NO_FATAL_FAILURE(load_save());
    if (IsSkipped()) return;
    if (restaurants()[0]->staff().count == 0) GTEST_SKIP() << "nobody works here";
    on_guest([] {
        const auto all = restaurants();
        for (uint32_t seed = 1; seed < 9; ++seed) {
            check("dismiss and hire again", 1, [&] {
                Dice dice{std::mt19937(seed)};
                set_seed(seed);
                for (Restaurant* r : all) {
                    game_object().shown_person() = seed % 2 ? employee(*r, 0)->person() : nullptr;
                    for (int i = 0; i < 5; ++i) {
                        auto* const shift = r->staff().at<sim::Shift>(dice(0, r->staff().count - 1));
                        if (dice(0, 1)) shift->employee->profession() = sim::Profession(dice(0, 3));
                        if (!dice(0, 2)) shift->employee->person()->job() = sim::Job::FillStock;
                        if (!dice(0, 3)) shift->employee->person()->condition() = sim::Condition::Abducted;
                        if (!dice(0, 2)) r->manager() = shift->employee;
                        call(0x47a9d0, r, {at(shift), uint32_t(dice(0, 1))});
                        note(uint32_t(r->staff().count), "staff after dismissal {}", i);
                        note(call(0x47c3e0, r, {at(shift), uint32_t(dice(0, 4)), uint32_t(dice(0, 7))}), "hired {}", i);
                    }
                }
            });
        }
        check("own pizza", 1, [&] {
            for (Restaurant* r : all) {
                sim::Company& c = *game_object().company_or_none(r->company());
                const uint32_t pizza = guest::thiscall(0x4dde30, at(&c), {0});
                call(0x477bd0, r, {pizza}); note(r->own_pizza().value, "own pizza");
                note(uint32_t(r->warnings()), "warnings");
                call(0x477b80, r); note(r->own_pizza().value, "no own pizza");
            }
        });
    });
}

TEST_P(RestaurantWork, Ingredients) {
    ASSERT_NO_FATAL_FAILURE(load_save());
    if (IsSkipped()) return;
    on_guest([] {
        const auto all = restaurants();
        for (uint32_t seed = 1; seed < 7; ++seed) {
            check("ingredients", 50, [&] {
                Dice dice{std::mt19937(seed)};
                set_seed(seed);
                for (int round = 0; round < 5; ++round) {
                    for (Restaurant* r : all) {
                        shake(*r, game_object(), dice);
                        if (dice(0, 1)) game_object().shown_restaurant() = r;
                        if (!dice(0, 3)) for (int i = 0; i < r->stocks().count; ++i) r->stocks().at<sim::Stock>(i)->delivered = round % 2;
                        note(call(0x47ee60, r), "mean freshness");
                        note(call_float(0x47fd90, r), "ingredient factor");
                        for (int i = 0; i < 6; ++i) { note(call(0x47e750, r), "empty stock"); note(call(0x480c40, r), "full stock"); }
                        for (int i = 0; i < r->stocks().count; ++i) {
                            int32_t id;
                            const uint32_t stock = r->stocks().find(i, &id);
                            note(call(0x47e860, r, {stock}), "beside {}", i);
                            note(call(0x47f400, r, {uint32_t(id)}), "stock {}", i);
                        }
                        for (int i = 0; i < 5; ++i) {
                            int32_t id;
                            r->stocks().find(dice(0, r->stocks().count - 1), &id);
                            const uint32_t which = dice(0, 1) ? uint32_t(id) : uint32_t(dice(0, r->stocks().count));
                            sim::Stock* const s = r->stock(int(which));
                            switch (dice(0, 3)) {
                            case 0: if (s && !s->delivered) { s->grams = dice(0, 200'000); call(0x47e930, r, {which}); note(uint32_t(r->furniture().count), "delivered"); } break;
                            case 1: call(0x47eb30, r, {which}); note(uint32_t(r->furniture().count), "thrown away {}", which); break;
                            case 2: if (s && s->delivered) { call(0x47e8c0, r, {at(s)}); note(uint32_t(r->furniture().count), "cleared"); } break;
                            case 3: r->sold_out_told() = 1; call(0x47ea30, r); note(uint32_t(r->sold_out_told()), "stocks changed"); break;
                            }
                        }
                        call(0x47eed0, r, {uint32_t(dice(-1, 8))});
                        note(uint32_t(r->furniture().count), "after throwing the old away");
                        note(game_object().company_or_none(r->company())->money(), "money");
                    }
                }
            });
        }
        check("removing all", 2, [&] {
            for (Restaurant* r : all) {
                note(call(0x47eab0, r, {77}), "nothing to remove");
                note(call(0x47eab0, r, {3}), "removed one");
                call(0x47fd20, r);
                note(uint32_t(r->stocks().count), "stocks");
                call(0x47e6e0, r);
                note(uint32_t(r->stocks().count), "new stocks");
            }
        });
    });
}

TEST_P(RestaurantWork, Orders) {
    ASSERT_NO_FATAL_FAILURE(load_save());
    if (IsSkipped()) return;
    on_guest([] {
        const auto all = restaurants();
        for (uint32_t seed = 1; seed < 9; ++seed) {
            check("orders", 20, [&] {
                Dice dice{std::mt19937(seed)};
                set_seed(seed);
                for (int round = 0; round < 4; ++round) {
                    for (Restaurant* r : all) {
                        shake(*r, game_object(), dice);
                        sim::Company& c = *game_object().company_or_none(r->company());
                        const uint32_t pizzas = guest::thiscall(0x4ddde0, at(&c));
                        for (int i = 0; i < 6 && pizzas; ++i) {
                            sim::Person* person = nullptr;
                            while (!person) person = game_object().people().at<sim::Person>(dice(0, game_object().people().count - 1));
                            person->guest_group() = dice(0, 7);
                            person->expected_rating() = dice(0, 100);
                            person->role() = dice(0, 2) ? sim::Role(person->guest_group()) : sim::Role::FatMan;
                            person->state() = dice(0, 2) ? sim::State(0x0b) : sim::State::WaitingForCourier;
                            const guest::addr memory = guest::call(0x54e221, {sizeof(sim::Order)});
                            auto& order = guest::ref<sim::Order>(memory);
                            order = {};
                            order.recipe.value = guest::thiscall(0x4dde30, at(&c), {uint32_t(dice(0, int(pizzas) - 1))});
                            order.price = float(dice(100, 3000)) / 100;
                            order.guest_group = person->guest_group();
                            order.rating = dice(0, 100);
                            order.guest = person->id();
                            if (!dice(0, 3)) for (int k = 0; k < r->stocks().count; ++k) r->stocks().at<sim::Stock>(k)->grams = dice(0, 9000);
                            note(call(0x47d4a0, r, {memory, 1}), "baked {}", i);
                            note(double(order.sale.revenue), "revenue"); note(double(order.sale.profit), "profit"); note(c.money(), "money");
                            call(0x47eba0, r, {memory});
                            call(0x47d210, r, {at(person)}); call(0x47d230, r, {at(person)}); call(0x47d250, r, {at(person)});
                            note(call(0x47ebc0, r, {uint32_t(person->id())}), "order of guest"); note(call(0x47ebc0, r, {0}), "order of nobody");
                            if (dice(0, 1)) { call(0x47ec00, r, {at(person)}); note(call(0x47ebc0, r, {uint32_t(person->id())}), "removed order"); }
                        }
                        note(call(0x47d4a0, r, {0, 1}), "no order");
                    }
                }
            }, kRatesMenu);
        }
    });
}

TEST_P(RestaurantWork, Room) {
    ASSERT_NO_FATAL_FAILURE(load_save());
    if (IsSkipped()) return;
    on_guest([] {
        const auto all = restaurants();
        const guest::addr out = guest::alloc(16);
        const auto piece = [](Restaurant* r, Dice& dice) { return r->furniture().at<sim::Furniture>(dice(0, r->furniture().count - 1)); };
        check("chairs and prices", 500, [&] {
            Dice dice{std::mt19937(3)};
            set_seed(3);
            for (int round = 0; round < 10; ++round) {
                for (Restaurant* r : all) {
                    shake(*r, game_object(), dice);
                    note(call(0x47d010, r), "usable chairs");
                    for (const uint32_t reserve : {0u, 1u, 1u, 1u}) {
                        sim::Person* const person = game_object().people().at<sim::Person>(0);
                        note(call(0x47d080, r, {at(person), reserve, out}), "free chair");
                        note(guest::ref<uint32_t>(out), "free chairs");
                    }
                    for (int i = 0; i < r->furniture().count; ++i) {
                        sim::Furniture* const f = r->furniture().at<sim::Furniture>(i);
                        note(call(0x47ce50, r, {at(f)}), "stands at table {}", i);
                        note(call(0x47e130, r, {uint32_t(f->column()), uint32_t(f->row())}), "at {}", i);
                        note(call(0x47e180, r, {uint32_t(f->tile())}), "on {}", i);
                        note(call(0x480bf0, r, {at(f)}) & 0xff, "owns {}", i);
                        note(call_float(0x47f230, r, {at(f), 0}), "repair price {}", i);
                        note(call_float(0x47f230, r, {at(f), out}), "repair price and value {}", i);
                        note(guest::ref<uint32_t>(out), "value {}", i);
                    }
                    note(call(0x47e180, r, {kAll}), "on no tile"); note(call(0x480bf0, r, {out}) & 0xff, "owns something else");
                    for (const uint32_t below : {0u, 1u, 50u, 100u}) { note(call(0x47f2e0, r, {0, below, out}), "to repair below {}", below); note(guest::ref<uint32_t>(out), "price below {}", below); }
                    for (uint32_t kind = 1; kind < 8; ++kind) {
                        const uint32_t list = call(0x47d270, r, {kind});
                        note(list, "furniture of {}", kind); note(uint32_t(guest::ref<sim::List>(list).count), "number of {}", kind);
                    }
                }
            }
        });
        for (uint32_t seed = 1; seed < 6; ++seed) {
            check("repairs", 5, [&] {
                Dice dice{std::mt19937(seed)};
                set_seed(seed);
                for (Restaurant* r : all) {
                    shake(*r, game_object(), dice);
                    for (int i = 0; i < 3; ++i) { sim::Furniture* const f = piece(r, dice); f->condition() = dice(0, 1) * 40; note(call(0x480a70, r, {at(f)}) & 0xff, "repaired"); }
                    for (int i = 0; i < 4; ++i) piece(r, dice)->condition() = 0;
                    if (seed % 2) note(call(0x47f2e0, r, {1, uint32_t(dice(0, 90)), out}), "repaired all");
                    r->least_condition() = dice(20, 80);
                    call(0x47f210, r);
                    note(game_object().company_or_none(r->company())->money(), "money");
                }
            });
            check("a day of wear", 1, [&] {
                Dice dice{std::mt19937(seed)};
                set_seed(seed);
                for (Restaurant* r : all) {
                    for (int i = 0; i < r->furniture().count; ++i) r->furniture().at<sim::Furniture>(i)->condition() = dice(0, 1) ? dice(0, 15) : dice(0, 100);
                    call(0x47f180, r);
                    for (int i = 0; i < r->furniture().count; ++i) note(uint32_t(r->furniture().at<sim::Furniture>(i)->condition()), "condition {}", i);
                }
            });
            check("sales", 1, [&] {
                Dice dice{std::mt19937(seed)};
                for (Restaurant* r : all) {
                    for (int i = 0; i < 6; ++i) {
                        sim::Furniture* const f = piece(r, dice);
                        f->condition() = dice(0, 2) * 50;
                        call(dice(0, 1) ? 0x480ab0 : 0x481050, r, {at(f)});
                        note(uint32_t(r->furniture().count), "furniture after sale {}", i);
                    }
                    sim::Furniture* const f = piece(r, dice);
                    call(0x47c5b0, r, {at(f)});
                    note(uint32_t(r->furniture().count), "removed");
                    call(0x47e0e0, r, {at(f), uint32_t(f->column()), uint32_t(f->row())});
                    note(uint32_t(f->tile()), "added again");
                    for (const float money : {-120.5f, 0.0f, 77.25f}) { call(0x47c7b0, r, {port::bits(money)}); note(double(r->furniture_money()), "money for furniture"); call(0x47c7d0, r); }
                    note(game_object().company_or_none(r->company())->money(), "money");
                }
            });
            check("litter", 5, [&] {
                Dice dice{std::mt19937(seed)};
                set_seed(seed);
                for (Restaurant* r : all) {
                    std::memset(r->open_hours(), 1, 24);
                    for (int i = 0; i < 7; ++i) call(0x477190, r);
                    note(call(0x480050, r), "litter");
                    for (int i = 0; i < 10; ++i) {
                        sim::Node* const from = r->map()->node(sim::Graph::Footpaths, dice(0, 200));
                        guest::ref<uint32_t>(out) = guest::ref<uint32_t>(out + 4) = 99;
                        note(call(0x480460, r, {at(from), out, out + 4}), "nearest litter");
                        note(guest::ref<uint32_t>(out), "its tile"); note(guest::ref<uint32_t>(out + 4), "its direction");
                    }
                    if (r->litter().count) {
                        sim::Furniture* const f = r->litter().at<sim::Furniture>(0);
                        note(call(0x47e1d0, r, {uint32_t(f->tile())}), "litter on tile"); note(call(0x47e1d0, r, {kAll}), "none there");
                        call(0x4803c0, r, {at(f)}); note(uint32_t(r->litter().count), "litter after cleaning");
                    }
                    call(0x47c730, r); note(uint32_t(r->litter().count), "all clean");
                }
            });
        }
        for (const uint32_t keep_money : {0u, 1u}) {
            check("clearing the room", 2, [&] {
                for (Restaurant* r : all) {
                    if (!keep_money) game_object().shown_map() = r->map();
                    call(0x47c5e0, r, {keep_money});
                    note(uint32_t(r->furniture().count), "furniture"); note(uint32_t(r->warnings()), "warnings");
                    note(game_object().company_or_none(r->company())->money(), "money");
                }
            });
        }
    });
}

namespace {
// Vermin, killers and police come in, through the original's own function.
void invite(Restaurant& r, sim::Game& g, std::initializer_list<uint32_t> kinds) {
    int node = 20;
    for (const uint32_t kind : kinds) {
        const guest::addr person = guest::thiscall(0x4d50a0, guest::to_guest(g.city(g.current_city())), {kind, guest::to_guest(&r)});
        guest::thiscall(0x505e60, person, {1, guest::to_guest(r.map()->node(sim::Graph::Footpaths, node += 15))});
    }
}
} // namespace

TEST_P(RestaurantWork, PeopleQueries) {
    ASSERT_NO_FATAL_FAILURE(load_save());
    if (IsSkipped()) return;
    on_guest([] {
        const auto all = restaurants();
        check("people", 400, [&] {
            Dice dice{std::mt19937(21)};
            set_seed(21);
            for (Restaurant* r : all) invite(*r, game_object(), {0x1a, 0x1b, 0x1b, 0x1c, 0x1a});
            for (int round = 0; round < 40; ++round) {
                for (Restaurant* r : all) {
                    note(call(0x477360, r), "cleaner");
                    sim::List& people = r->building()->visitors();
                    note(uint32_t(people.count), "people");
                    for (int i = 0; i < people.count; ++i) {
                        sim::Person& p = *r->person(i);
                        constexpr int kRoles[] = {0x0d, 0x0e, 0x16, 0x17, 0x1a, 0x1b, 0x1c, 0x1d, 0x1d, 0x1e, 0x1f, 3}, kJobs[] = {-1, 0x0e, 0x19, 0x1a, 4};
                        constexpr int kActivities[] = {0x0d, 0x0d, 0x1f, 0x38, 0x39, 6, 0x2d};
                        p.role() = sim::Role(kRoles[dice(0, 11)]);
                        p.job() = sim::Job(kJobs[dice(0, 4)]);
                        p.state() = sim::State(kActivities[dice(0, 6)]);
                        p.condition() = dice(0, 4) ? sim::Condition{} : sim::Condition::Arrested;
                        p.has_plan() = dice(0, 1);
                        p.target() = r->furniture().at<sim::Furniture>(dice(0, r->furniture().count - 1))->tile();
                    }
                    note(call(0x477360, r), "cleaner now");
                    note(call(0x47fed0, r), "vermin"); note(call(0x480060, r), "guards"); note(call(0x480070, r), "harmless gangsters");
                    note(call(0x4800c0, r), "police"); note(call(0x4800d0, r), "gangsters"); note(call(0x480ba0, r), "armed");
                    for (const uint32_t kind : {0x16u, 0x17u, 0x1bu, 0x1du}) note(call(0x480130, r, {kind}), "enemies of {}", kind);
                    for (int i = 0; i < people.count; ++i) {
                        sim::Person* const p = r->person(i);
                        if (p->figure()) note(call(0x480e80, r, {at(p)}), "nearest vermin of {}", i);
                        bool nodes = p->node() != nullptr;
                        for (int k = 0; k < people.count; ++k) nodes &= r->person(k)->map() != p->map() || r->person(k)->node();
                        if (nodes) note(call(0x47d150, r, {at(p)}), "nearest eater of {}", i);
                    }
                    for (int i = 0; i < r->furniture().count; ++i) {
                        sim::Furniture* const f = r->furniture().at<sim::Furniture>(i);
                        note(call(0x480d20, r, {at(f), 0}), "seat taken {}", i);
                        if (people.count) note(call(0x480d20, r, {at(f), at(r->person(0))}), "seat taken by another {}", i);
                    }
                    note(call(0x480880, r), "locked"); call(0x4808a0, r, {uint32_t(round & 1)});
                    note(call(0x47fd70, r) & 0xff, "belongs to the user");
                    game_object().clock().shown_quarter = uint8_t(dice(0, 3)); game_object().clock().hour = uint8_t(dice(0, 23));
                    for (uint32_t type = 0; type < 8; ++type) note(call(0x480b40, r, {type}) & 0xff, "warm enough {}", type);
                    note(call(0x481140, r), "rivals"); note(call(0x481140, r), "rivals again");
                    if (round % 4 == 3) { call(0x4810e0, r); note(r->rivals().value, "forgotten rivals"); }
                }
            }
        });
    });
}

TEST_P(RestaurantWork, PeopleLeave) {
    ASSERT_NO_FATAL_FAILURE(load_save());
    if (IsSkipped()) return;
    on_guest([] {
        const auto all = restaurants();
        for (uint32_t seed = 1; seed < 5; ++seed) {
            const auto prepared = [&](const char* what, uint32_t at_least, const std::function<void(Restaurant&, Dice&)>& work) {
                check(what, at_least, [&] {
                    Dice dice{std::mt19937(seed)};
                    set_seed(seed);
                    for (Restaurant* r : all) {
                        invite(*r, game_object(), {0x1b, 0x1a, 0x1b, 0x1c});
                        for (int i = 0; i < 4; ++i) { // people of the city who came as guests
                            sim::Person* p = nullptr;
                            for (int tries = 0; tries < 200 && !(p && p->role() >= sim::Role(0) && p->role() <= sim::Role::Tourist && !p->inside()); ++tries)
                                p = game_object().people().at<sim::Person>(dice(0, game_object().people().count - 1));
                            if (!p || p->inside()) continue;
                            guest::thiscall(0x50e720, at(p), {at(r->building().get())});
                            r->building()->visitors().add(uint32_t(p->id()));
                            p->goal() = r->furniture().at<sim::Furniture>(0)->tile();
                            p->sent_away() = 0;
                        }
                        note(uint32_t(r->building()->visitors().count), "people");
                        work(*r, dice);
                        for (int i = 0; i < r->building()->visitors().count; ++i) note(uint32_t(r->person(i)->sent_away()), "leaves {}", i);
                        note(uint32_t(r->building()->visitors().count), "people left");
                        note(uint32_t(r->pending_change()), "pending change"); note(uint32_t(r->building()->destroyed()), "locked");
                    }
                });
            };
            prepared("light", 5, [](Restaurant& r, Dice&) {
                call(0x47fe10, &r, {0}); call(0x47fe10, &r, {1}); note(uint32_t(r.dark()), "dark");
                for (int i = 0; i < r.building()->visitors().count; ++i) if (r.person(i)->figure()) note(uint32_t(r.person(i)->figure()->field<uint16_t>(8)), "shade {}", i);
                call(0x47fe70, &r, {1}); note(uint32_t(r.dark()), "lit");
            });
            prepared("vermin", 5, [](Restaurant& r, Dice&) { for (int i = 0; i < 6; ++i) call(0x480900, &r); });
            prepared("one expelled", 5, [](Restaurant& r, Dice& dice) { call(0x47f5c0, &r, {at(r.person(dice(0, r.building()->visitors().count - 1)))}); });
            prepared("intruders expelled", 5, [](Restaurant& r, Dice&) { call(0x47f5f0, &r); });
            prepared("killers expelled", 5, [](Restaurant& r, Dice& dice) {
                sim::Person& killer = *r.person(0);
                killer.role() = dice(0, 1) ? sim::Role::StinkBomb2 : sim::Role::StinkBomb;
                killer.partner() = r.person(r.building()->visitors().count - 1)->id();
                r.person(r.building()->visitors().count - 1)->pizzeria() = r.building();
                note(call(0x47f670, &r), "expelled"); note(call(0x47f670, &r), "nobody left to expel");
            });
            prepared("fright", 5, [](Restaurant& r, Dice& dice) { call(0x480200, &r, {uint32_t(dice(0, 8))}); });
            prepared("lost chair", 5, [](Restaurant& r, Dice&) { call(0x480d80, &r, {at(r.furniture().at<sim::Furniture>(0))}); });
            prepared("victims", 5, [](Restaurant& r, Dice&) { call(0x480fb0, &r); call(0x480fb0, &r); note(uint32_t(r.victims()), "victims"); });
            prepared("requested change", 5, [](Restaurant& r, Dice& dice) {
                for (int i = 0; i < 5; ++i) note(call(0x47f420, &r, {uint32_t(dice(0, 7))}), "requested {}", i);
                note(call(0x4810a0, &r, {0}), "nothing pending");
                call(0x4808c0, &r, {1, 2, 3, 4});
                for (const int32_t v : {r.furnish_style(), r.furnish_floor(), r.furnish_walls(), r.furnish_money()}) note(uint32_t(v), "furnish as");
            });
            prepared("company sign", 5, [](Restaurant& r, Dice&) { call(0x480e30, &r); });
            // Leaves only vermin behind, so that the change can happen.
            prepared("changes when empty", 5, [seed](Restaurant& r, Dice&) {
                note(call(0x47fa40, &r), "nothing to wait for");
                r.pending_change() = Restaurant::Clear;
                note(call(0x47fa40, &r), "waits for people");
                for (int i = r.building()->visitors().count - 1; i >= 0; --i) if (sim::Person* const p = r.person(i); !p->is_vermin()) guest::thiscall(0x4d29d0, at(r.building().get()), {at(p)});
                r.pending_change() = seed % 2 ? Restaurant::Clear : Restaurant::Hold;
                note(call(0x47fa40, &r), "empty");
                note(uint32_t(r.furniture().count), "furniture");
                r.closed() = 1;
                call(0x47fb40, &r); note(uint32_t(r.closed()), "open again");
            });
            prepared("name", 5, [](Restaurant& r, Dice&) {
                const guest::addr name = guest::strdup("Zum goldenen Ofen");
                call(0x481010, &r, {name});
            });
        }
    });
}

TEST_P(RestaurantWork, Time) {
    ASSERT_NO_FATAL_FAILURE(load_save());
    if (IsSkipped()) return;
    on_guest([] {
        const auto all = restaurants();
        const guest::addr out = guest::alloc(sizeof(sim::SlotReport) * 8);
        for (uint32_t seed = 1; seed < 9; ++seed) {
            check("hours", 24, [&] {
                Dice dice{std::mt19937(seed)};
                set_seed(seed);
                for (Restaurant* r : all) {
                    invite(*r, game_object(), {0x1b, 0x1b});
                    if (seed % 3 == 0) r->victims() = 2;
                    r->hours_with_victims() = dice(20, 23); r->hours_with_vermin() = dice(20, 23);
                }
                const int first = dice(0, 23);
                for (int i = 0; i < 6; ++i) {
                    const int hour = (first + i) % 24;
                    game_object().clock().hour = uint8_t(hour);
                    game_object().ticks_of_slot() = dice(0, 3) ? dice(1, 144) : 0;
                    for (Restaurant* r : all) {
                        sim::SlotReport& report = r->report();
                        report.guests = int16_t(dice(0, 200)); report.no_seat = int16_t(dice(0, 200));
                        for (int j = 0; j < 4; ++j) { report.idle[j] = int16_t(dice(0, 300)); report.present[j] = int16_t(dice(0, 300)); }
                        for (int k = 0; k < r->stocks().count; ++k) r->stocks().at<sim::Stock>(k)->keeping = dice(300, 900);
                        call(0x4773a0, r, {uint32_t(hour)});
                        note(uint32_t(r->hours_with_vermin()), "hours with vermin"); note(uint32_t(r->litter().count), "litter");
                        for (int k = 0; k < r->staff().count; ++k) note(uint32_t(employee(*r, k)->person()->until_slot()), "shift of {} at {}", k, hour);
                        note(game_object().company_or_none(r->company())->money(), "money at {}", hour);
                    }
                }
            }, kRatesMenu);
            check("three hours", 24, [&] {
                Dice dice{std::mt19937(seed)};
                set_seed(seed);
                for (int hour = 0; hour < 24; hour += 3) {
                    for (Restaurant* r : all) {
                        shake(*r, game_object(), dice);
                        game_object().ticks_of_slot() = dice(0, 3) ? dice(1, 144) : 0;
                        r->report() = r->reports()[0];
                        r->report().idle[0] = 0; r->report().idle[2] = int16_t(dice(0, 50)); r->report().no_seat = 9;
                        r->least_freshness() = dice(0, 60);
                        call(0x47ef30, r, {uint32_t(hour)});
                        for (int k = 0; k < Restaurant::kStatistics; ++k) note(uint32_t(r->statistics()[k][0][hour / 3]), "statistic {}", k);
                        note(uint32_t(r->furniture().count), "furniture");
                        note(call(0x47ffb0, r), "staff problem"); note(call(0x47ff10, r), "hygiene problem");
                        r->account(-1)->income()[0x19] = float(dice(0, 1)); game_object().clock().days = uint16_t(r->account(-1)->day()); game_object().clock().year = uint16_t(r->account(-1)->year());
                        note(call(0x480010, r), "crime problem");
                        call(0x47c3c0, r, {out});
                        for (uint32_t k = 0; k < sizeof(sim::SlotReport) * 8; k += 4) note(guest::ref<uint32_t>(out + k), "copied report {}", k);
                        call(0x47c590, r);
                        call(0x47fd50, r, {uint32_t(dice(-1, 8))}); note(uint32_t(r->report().guests), "guests");
                        call(0x47db10, r, {uint32_t(dice(0, 7)), uint32_t(dice(0, 1))});
                    }
                }
            });
            check("days", 10, [&] {
                Dice dice{std::mt19937(seed)};
                set_seed(seed);
                for (Restaurant* r : all) {
                    if (seed % 2) game_object().player(game_object().user())->company() = r->company();
                    r->rent() = dice(0, 5000);
                    for (int t = 0; t < 9; ++t) for (int s = 0; s < 9; ++s) { r->guests_today()[t][s] = dice(0, 99); r->guests_yesterday()[t][s] = dice(0, 99); r->sales_today()[t][s] = dice.amount(); r->sales_yesterday()[t][s] = dice.amount(); }
                    for (auto& which : r->statistics()) for (auto& day : which) for (int& n : day) n = dice(0, 900);
                    for (const uint16_t day : {uint16_t(1), uint16_t(2), uint16_t(100), uint16_t(101), uint16_t(180)}) {
                        game_object().clock().days = day;
                        call(0x477850, r, {uint32_t(dice(0, 1))});
                        for (int s = 0; s < 9; ++s) r->guests_today()[s % 8][s] = dice(0, 99);
                        note(uint32_t(r->accounts().count), "accounts"); note(game_object().company_or_none(r->company())->money(), "money");
                    }
                }
            });
            check("stars", 10, [&] {
                Dice dice{std::mt19937(seed)};
                for (int round = 0; round < 12; ++round) {
                    for (Restaurant* r : all) {
                        shake(*r, game_object(), dice);
                        r->room_rated() = r->menu_rated() = 1;
                        const int level = dice(30, 100);
                        for (int32_t* ratings : {r->menu_ratings(), r->staff_ratings(), r->style_ratings(), r->layout_ratings()}) ratings[5] = level;
                        r->victims() = 0;
                        note(call(0x47fbd0, r) & 0xff, "a star more");
                        note(uint32_t(r->stars()), "stars");
                    }
                }
            });
            check("closing the books", 3, [&] {
                for (Restaurant* r : all) {
                    game_object().clock().days = uint16_t(r->account(-1)->day());
                    call(0x47a920, r);
                    note(uint32_t(r->staff().count), "staff");
                    note(game_object().company_or_none(r->company())->money(), "money");
                }
            });
        }
    });
}

namespace {
// A stream in guest memory: position, then bytes. Both copies have their own.
guest::addr g_stream;
constexpr uint32_t kStreamBytes = 1u << 20, kStream = 0x1000;
void stream_write(guest::Call& c) {
    uint32_t& position = guest::ref<uint32_t>(g_stream);
    if (position + c.args[1] > kStreamBytes) std::abort();
    std::memcpy(guest::ptr(g_stream + 4 + position), guest::ptr(c.args[0]), c.args[1]);
    position += c.args[1];
    c.r.eax = c.r.ecx;
}
guest::addr g_read; // the original function, for the files that are opened meanwhile
void stream_read(guest::Call& c) {
    if (c.r.ecx != kStream) { c.r.eax = guest::thiscall(g_read, c.r.ecx, {c.args[0], c.args[1]}); return; }
    uint32_t& position = guest::ref<uint32_t>(g_stream);
    std::memcpy(guest::ptr(c.args[0]), guest::ptr(g_stream + 4 + position), c.args[1]);
    position += c.args[1];
    c.r.eax = c.r.ecx;
}
} // namespace

TEST_P(RestaurantWork, Life) {
    ASSERT_NO_FATAL_FAILURE(load_save());
    if (IsSkipped()) return;
    on_guest([] {
        const auto all = restaurants();
        for (uint32_t size = 0; size < 3; ++size) {
            check("a new restaurant", 3, [&] {
                set_seed(size + 1);
                const guest::addr memory = guest::call(0x54e221, {kRestaurantBytes});
                auto& r = guest::ref<Restaurant>(memory);
                note(guest::thiscall(0x476b60, memory, {size, 0, uint32_t(game_object().current_city())}), "created");
                call(0x477aa0, &r);
                note(uint32_t(r.stocks().count), "stocks");
                sim::Building* const house = all[0]->building().get();
                call(0x47c2b0, &r, {at(house)});
                note(uint32_t(house->destroyed()), "house");
                note(call(0x476fe0, &r, {1}), "destroyed");
            });
        }
        check("names", 100, [&] {
            for (uint32_t seed = 0; seed < 100; ++seed) {
                set_seed(seed * 7919);
                call(0x477aa0, all[0]);
                if (all.size() > 1 && seed % 2) std::strcpy(all[1]->name(), all[0]->name());
                note(uint32_t(all[0]->name()[0]) << 8 | uint8_t(all[0]->name()[2]), "name {}", seed);
            }
        });
        check("floors and walls", 1, [&] {
            for (Restaurant* r : all) {
                for (uint32_t kind = 0; kind < 5; ++kind) {
                    call(0x47e5e0, r, {kind, kind % 3});
                    call(0x47e6a0, r, {kind});
                    note(uint32_t(r->style_of_room()), "walls {}", kind);
                }
            }
        });
        for (const bool shown : {false, true}) {
            check("larger", 4, [&] {
                for (Restaurant* r : all) {
                    if (r->staff().count) { employee(*r, 0)->person()->job() = sim::Job::FillStock; employee(*r, 0)->profession() = sim::Profession::ErrandBoy; }
                    if (shown) { game_object().shown_map() = r->map(); game_object().shown_restaurant() = r; game_object().view() = 4; }
                    for (int i = 0; i < 3; ++i) { // the third time nothing happens
                        call(0x47f780, r);
                        note(uint32_t(r->size()), "size {}", i); note(uint32_t(r->closed()), "closed"); note(uint32_t(r->stocks().count), "stocks");
                    }
                }
            });
        }
        // This also runs changes of a restaurant that waits for them.
        for (const int change : {int(Restaurant::Clear), int(Restaurant::FurnishBySize), int(Restaurant::Furnish), int(Restaurant::FurnishAs), int(Restaurant::Enlarge)}) {
            check("a change", 2, [&] {
                set_seed(uint32_t(change));
                Restaurant* const r = all[0];
                r->furnish_style() = 1; r->furnish_floor() = 2; r->furnish_walls() = 1; r->furnish_money() = 20'000;
                r->pending_change() = change;
                game_object().shown_restaurant() = r;
                call(0x47f470, r);
                note(uint32_t(r->furniture().count), "furniture after change {}", change); note(uint32_t(r->pending_change()), "pending");
            });
        }

        g_stream = guest::alloc_pages(kStreamBytes + 4);
        replace(0x54cc2b, stream_write, 8);
        g_read = guest::hook(0x54cbc1, "read", stream_read, 8, 5);
        for (const int version : {0x2b, 0x2e}) {
            check("saved and loaded", 5, [&] {
                Dice dice{std::mt19937(uint32_t(version))};
                guest::ref<int32_t>(0x57c668) = version;
                for (Restaurant* r : all) {
                    sim::Company& c = *game_object().company_or_none(r->company());
                    shake(*r, game_object(), dice);
                    for (const uint32_t id : {5u, 9u}) { r->orders().add(id); r->meals().add(id + 1); r->deliveries().add(id + 2); }
                    if (dice(0, 1)) r->own_pizza().value = c.recipes().find(0);
                    const guest::addr order = guest::call(0x54e221, {sizeof(sim::Order)});
                    guest::ref<sim::Order>(order) = {.recipe = {}, .price = 3, .guest_group = 1, .rating = 2, .guest = 3, .sale = {.count = 4, .profit = 5, .revenue = 6, .wanted = 7, .day = 8, .restaurant = 9, .group = 10}};
                    r->served().add(order);
                    std::memset(r->open_hours(), 1, 24);
                    call(0x477190, r); call(0x477190, r); // litter
                    uint32_t& position = guest::ref<uint32_t>(g_stream);
                    position = 0;
                    call(0x47b9e0, r, {kStream});
                    note(position, "saved bytes");
                    if (version < 0x2c) { // files of the first versions have no plans behind the plain fields
                        constexpr uint32_t kPlans = 0x1908;
                        std::memmove(guest::ptr(g_stream + 4 + kPlans), guest::ptr(g_stream + 8 + kPlans), position - kPlans - 4);
                    }
                    position = 0;
                    const guest::addr memory = guest::call(0x54e221, {kRestaurantBytes});
                    note(guest::thiscall(0x477000, memory, {kStream, at(&c)}), "loaded");
                    note(position, "loaded bytes");
                    note(uint32_t(guest::ref<Restaurant>(memory).furniture().count), "furniture");
                    note(uint32_t(guest::ref<Restaurant>(memory).manager().value), "manager");
                }
            }, kRatesMenu);
        }
        check("the end", 1, [&] { for (Restaurant* r : all) { note(call(0x476fe0, r, {0}), "destroyed"); } });
    });
}

TEST_P(RestaurantWork, UnderTheMouse) {
    ASSERT_NO_FATAL_FAILURE(load_save());
    if (IsSkipped()) return;
    on_guest([] {
        const auto all = restaurants();
        check("under the mouse", 2000, [&] {
            Dice dice{std::mt19937(8)};
            set_seed(8);
            for (Restaurant* r : all) {
                std::vector<int32_t> people;
                for (int i = 0; i < 12; ++i) {
                    const guest::addr p = guest::thiscall(0x4d50a0, at(game_object().city(game_object().current_city())), {0x1b, at(r)});
                    guest::thiscall(0x505e60, p, {1, at(r->map()->node(sim::Graph::Footpaths, dice(20, 250)))});
                    guest::ref<sim::Person>(p).role() = sim::Role(i < 6 ? 3 : dice(0x0d, 0x30));
                    guest::ref<sim::Person>(p).hired_by() = dice(-1, 0);
                    guest::ref<sim::Person>(p).employee() = 0;
                }
                sim::Map& map = *r->map();
                for (int32_t* const scroll : {&map.view_x(), &map.view_y()}) *scroll = 0;
                int found = 0;
                for (int i = 0; i < 1200; ++i) {
                    // Around the furniture, which is where something can be found.
                    const sim::Cell& tile = *map.cell(r->furniture().at<sim::Furniture>(dice(0, r->furniture().count - 1))->tile());
                    const uint32_t hit = call(0x47de40, r, {uint32_t(tile.x + dice(-60, 60)), uint32_t(tile.y + dice(-80, 40))});
                    note(uint32_t(guest::ref<uint8_t>(hit)), "kind at {}", i); note(guest::ref<uint32_t>(hit + 4), "found at {}", i);
                    found |= 1 << guest::ref<uint8_t>(hit);
                    if (i % 40) continue;
                    const uint32_t list = call(0x47d270, r, {99});      // an empty one
                    for (const guest::addr function : {0x47db30u, 0x47dd00u}) { call(function, r, {list, uint32_t(tile.x), uint32_t(tile.y)}); note(uint32_t(guest::ref<sim::List>(list).count), "candidates at {}", i); }
                }
                note(uint32_t(found), "kinds found");
                if (found != 0b1011) std::abort(); // nothing, people and furniture
            }
        });
    });
}

namespace {
uint32_t g_milliseconds = 100'000'000;
uint32_t moving_time() { return g_milliseconds; }
} // namespace

// Everything together: the original's own steps and hours of the whole game, three days long.
TEST_P(RestaurantWork, ThreeDaysOfTheGame) {
    ASSERT_NO_FATAL_FAILURE(load_save());
    if (IsSkipped()) return;
    on_guest([] {
        const auto all = restaurants();
        CompareOptions options = kRatesMenu;
        options.timeout_ms = 1'200'000;      // the first tries get a twentieth
        check("three days", 72, [&] {
            constexpr guest::addr kTimeGetTime = 0x55c294;      // nobody walks while the time stands still
            constexpr int kSteps = 192, kMilliseconds = 200;    // of an hour, and of a step
            guest::ref<guest::addr>(kTimeGetTime) = guest::stdcall_thunk<moving_time>("timeGetTime");
            set_seed(4711);
            sim::Clock& clock = game_object().clock();
            for (int i = 0; i < 72; ++i) {
                for (int step = 0; step < kSteps; ++step) {
                    g_milliseconds += kMilliseconds;
                    game::stop_game_time(int64_t(g_milliseconds) * 1'000'000); // for native people
                    clock.step = step / (kSteps / 12);
                    clock.shown_step = uint8_t(clock.step);
                    guest::thiscall(0x4ead00, guest::ref<guest::addr>(0x57c5cc)); // everybody walks
                    call(0x488c00, &game_object());
                }
                clock.hour = uint8_t((clock.hour + 1) % 24);
                if (!clock.hour) {
                    ++clock.days;
                    clock.quarter = clock.shown_quarter = uint8_t((clock.quarter + 1) % 4);
                    if (!clock.quarter) ++clock.year;
                }
                call(0x486590, &game_object());
                for (Restaurant* r : all) {
                    int guests = 0;
                    for (const auto& row : r->guests_today()) for (const int n : row) guests += n;
                    note(uint32_t(guests), "guests after {} hours", i);
                    note(game_object().company_or_none(r->company())->money(), "money after {} hours", i);
                }
            }
        }, options);
    });
}
