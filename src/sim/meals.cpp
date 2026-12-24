// Guests: hunger, choice of a pizza, patience and opinion.
#include "sim/meals.h"
#include <algorithm>
#include <vector>
#include "sim/host.h"
#include "sim/people_ports.h"

namespace pc2::sim {
namespace {
void remember_rating(Person& p, Restaurant& r, int rating) { p.last_rating(r.company()) = rating; }
bool is_own(Restaurant& r) { return r.company() == game().own_company(); }

// Steps that remain of a countdown when the whole of it has 1 / share steps.
int steps_left(Person& p, float share) {
    const float steps = float(p.countdown() / (p.countdown_start() * double(share)));
    return int(steps >= 0 ? steps + 0.5 : steps - 0.5);
}
constexpr float kSixteenth = 0.0625f, kNinth = 1.0f / 9;
// Wishes are shown with a clock of 16 pictures that ends with `last`.
void show_clock(Person& p, int last) { p.show_bubble_picture(std::min(last + 1 - steps_left(p, kSixteenth), last)); }

constexpr int kFirstEatingMotion = 0x14; // then one for each side of the table
// What the pictures of a table show on its sides: 0 = nothing, otherwise a pizza with 0..8 parts eaten.
constexpr uint8_t kPlates[4] = {0x28, 0x1e, 0x14, 0x0a};
} // namespace

// ---- the meal ----------------------------------------------------------------------------------------------------------
int rate_pizza(Person& p, Building& b, Order& o, bool by_quality) {
    auto& ports = people_ports();
    Restaurant& r = *game().restaurant_in(b);
    City& city = *game().cities().at<City>(p.city());
    Recipe& recipe = *o.recipe();
    const int liking = recipe.rating_at_price(r, o.price(), p.group());
    const int quality = ports.recipe_quality(recipe, r, p.group());
    constexpr int kDough = 0;
    int taste = 0, trend = 0, opinion = 0, toppings = 0;
    for (int i = 0; i < kIngredients; ++i) {
        if (recipe.amount(i) <= 0) continue;
        Ingredient& what = *game().ingredient(i);
        const auto l = ports.ingredient_liking(city, p.group(), what);
        if (i != kDough) {
            opinion += ports.group_opinion(city, p.group(), what);
            trend += l.trend;
            ++toppings;
        }
        taste += l.taste;
    }
    constexpr int kPlainPizza = -40;
    const int extra = toppings ? taste + trend / toppings + opinion / toppings : kPlainPizza;
    const int total = (by_quality ? (liking + quality) / 2 : liking) + extra;
    const int bonus = r.manager() ? r.manager_bonus() : 0;
    constexpr float kPercent = 0.01f;
    return std::clamp(int((bonus + 100.0) * total * double(kPercent)), 0, 100);
}

namespace {
// Pictures of the verdict that a guest shows after his meal.
int verdict_on(Person& p, Restaurant& r, Recipe& recipe, int rating) {
    auto& ports = people_ports();
    const int group = p.group();
    if (const int punks = r.building() ? r.building()->count_visitors(Role::Punk) : 0; punks > 0) {
        const int bearable = group == int(Role::Kid) ? 2 : group == int(Role::Student) ? 3 : group == int(Role::Lout) ? 4 : 0;
        if (group != int(Role::Teen) && punks > bearable) return 0x64;
    }
    if (ports.ambience(r, group) < 30) return 0x66;
    if (ports.service(r, group) < 20) return 0x68;
    if (recipe.rating_of(group) < 30) return 0x65;
    ports.rate_music(r, group, true);
    if (r.music_rating(group) < 20) return 0x67;
    ports.rate_music(r, group, false);
    if (ports.is_cold(r)) return 0x6a;
    return rating >= 85 ? 0x6d : rating >= 70 ? 0x6e : rating >= 55 ? 0x6f : rating >= 45 ? 0x70 : rating >= 30 ? 0x71 :
           rating >= 15 ? 0x6d : // the best picture for one of the worst meals, as in the original
           0x72;
}
// The competitors he passed on his way here have lost him.
void beat_competitors(Person& p, Restaurant& r) {
    auto& ports = people_ports();
    const int n = p.seen().count;
    for (int i = 0; i < n; ++i) {
        Building& b = *p.seen().at<Building>(i);
        if (b.type() != BuildingType::Restaurant) continue;
        Restaurant* const other = game().restaurant_in(b);
        if (!other || other == &r || other->company() == r.company()) continue;
        ++other->lost_to(p.group(), r.company());
        ++other->passed_by(p.group());
        if (!is_own(r)) continue;
        ports.task_note(TaskEvent::CompetitorBeaten, 1);
        ports.task_event(TaskEvent::CompetitorBeaten);
    }
    p.seen().clear();
}
void judge_meal(Person& p, Building& b, Restaurant& r, Order& o) {
    auto& ports = people_ports();
    const int group = p.group();
    ports.count_order(r, group, p.look() & 1);
    ++r.served(group, game().time_zone());
    beat_competitors(p, r);
    o.liking() = rate_pizza(p, b, o, true);
    const int sum = ports.ambience(r, group) + ports.service(r, group) + ports.food(r, group) + o.liking();
    const int rating = sum / 4 + ports.adjustment(r, group);
    constexpr int kPleaseTourists = 6;
    if (is_own(r) && rating > 79 && p.is(Role::Tourist)) ports.goal_progress(kPleaseTourists);
    if (!p.is_special_guest()) {
        ++p.visits(r.company());
        remember_rating(p, r, rating);
        if (is_own(r)) {
            ports.task_note(TaskEvent::PizzaRated, p.id());
            ports.task_event(TaskEvent::PizzaRated);
        }
    }
    rate_restaurant(p, r, rating);
    p.verdict() = verdict_on(p, r, *o.recipe(), rating);
    // Where something in the restaurant itself displeased him, the rating of the pizza is not noticed.
    if (p.verdict() > 0x6a && rating > 69 && is_own(r)) {
        ports.task_note(TaskEvent::GuestSatisfied, 1);
        ports.task_event(TaskEvent::GuestSatisfied);
    }
    o.recipe() = nullptr;
    ports.add_sale(r, o);
}
} // namespace

int order_pizza(Person& p, Building& b) {
    auto& ports = people_ports();
    Company& company = *game().company_or_none(b.company());
    Restaurant& r = *game().restaurant_in(b);

    struct Choice { Order* order; int rating; };
    std::vector<Choice> menu;
    for (int i = 0; i <= ports.recipes_offered(company); ++i) {
        const bool last = i == ports.recipes_offered(company);
        Recipe* const recipe = last ? r.daily_special().get() : ports.offered_recipe(company, i);
        if (last && !recipe) break;
        Order& o = *static_cast<Order*>(host().allocate(Order::kBytes));
        o.recipe() = recipe;
        o.price() = float(recipe->menu_price(r, Recipe::kOwnMargin));
        menu.push_back({&o, rate_pizza(p, b, o, false)});
    }
    std::ranges::stable_sort(menu, std::ranges::greater{}, &Choice::rating);
    if (menu.empty()) {
        ++r.nothing_to_order();
        return 0;
    }

    const auto any = [&] { return int(random().in_range(0, uint32_t(menu.size() - 1))); };
    int choice;
    if (menu.size() < 4) choice = any();
    else {
        const int dice = int(random().in_range(1, 100));
        choice = dice > 50 ? 0 : dice > 20 ? 1 : dice > 5 ? 2 : any();
    }
    Order& o = *menu[size_t(choice)].order;
    o.liking() = menu[size_t(choice)].rating;
    o.group() = p.group();
    o.guest() = p.id();
    const int amount = ports.sell(r, o);
    if (amount) judge_meal(p, b, r, o);
    else ++r.missing_ingredients();
    // The original forgets to free the chosen order when the ingredients are missing. The restaurant keeps it otherwise.
    for (const Choice& c : menu) if (c.order != &o) host().release(c.order);
    return amount;
}

void rate_restaurant(Person& p, Restaurant& r, int rating) {
    const int company = r.company();
    if (p.regular_of() == company) p.regular_of() = -1;
    if (rating >= 96) {
        p.regular_of() = company;
        for (int i = 0; i < Person::kCompanies; ++i) p.opinion(i) -= 10;
        p.opinion(company) = 100;
    } else
        p.opinion(company) += rating >= 85 ? 10 : rating >= 75 ? 8 : rating >= 65 ? 5 : rating >= 55 ? 3 : rating >= 45 ? 0 :
                              rating >= 35 ? -3 : rating >= 25 ? -5 : rating >= 15 ? -10 : -20;
    for (int i = 0; i < Person::kCompanies; ++i) p.opinion(i) = std::clamp(p.opinion(i), -100, 100);
}

// ---- at the table --------------------------------------------------------------------------------------------------------
Cell* clear_plate(Person& p) {
    if (!p.figure()) return nullptr;
    Cell* const table = p.map()->beside_seat(p.place(), p.figure()->sequence());
    if (!table || !table->state) return nullptr;
    if (const int side = p.motion() - kFirstEatingMotion; side >= 0 && side < 4) table->state->flags[side] = 0;
    return table;
}
namespace {
void leave_table(Person& p) {
    p.stop_motion();
    p.set_state(State::LeavingTable);
}
void lose_patience(Person& p, Restaurant& r, Bubble complaint) {
    auto& ports = people_ports();
    p.set_bubble(complaint);
    ++r.waited_too_long();
    ports.start_countdown(p, Countdown::ShowComplaint);
    leave_table(p);
    constexpr int kNeglected = 20;
    rate_restaurant(p, r, kNeglected);
    remember_rating(p, r, kNeglected);
    if (!is_own(r)) return;
    ports.task_note(TaskEvent::GuestLost, 1);
    ports.task_failed_below(TaskEvent::GuestLost, kNeglected);
}
void wait_at_table(Person& p, Restaurant& r, Bubble complaint, int last_picture, int minutes_needed) {
    if (!p.countdown()) return lose_patience(p, r, complaint);
    show_clock(p, last_picture);
    if (people_ports().is_open_in(r, minutes_needed)) return;
    leave_table(p);
    p.set_bubble(Bubble::None);
}
void eat(Person& p) {
    auto& ports = people_ports();
    Cell* table;
    if (p.countdown()) {
        const int eaten = std::min(9 - steps_left(p, kNinth), 8);
        table = p.map()->beside_seat(p.place(), p.figure()->sequence());
        if (const int side = p.motion() - kFirstEatingMotion; side >= 0 && side < 4) table->state->flags[side] = uint8_t(eaten + kPlates[side]);
    } else {
        table = clear_plate(p);
        // A fat man orders again and again. He was meant to stop after a day, but the hours are taken from a field of the clock
        // that is always 0.
        if (p.is(Role::FatMan) && game().hours_played() - p.counter() < 24) {
            p.set_state(State::WaitingForWaiter);
            p.stop_motion();
            p.set_bubble(Bubble::WantsWaiter);
            ports.start_countdown(p, Countdown::ForWaiter);
            return p.start_motion(p.facing() + 0x10);
        }
        leave_table(p);
        p.set_bubble(Bubble::Verdict);
        ports.start_countdown(p, Countdown::ShowVerdict);
    }
    if (table) ports.redraw_table(*p.map(), *table);
}
} // namespace
void guest_waits(Person& p, int phase) {
    Restaurant& r = *game().restaurant_in(*p.pizzeria());
    if (phase % 10 == 0 && p.countdown() > 0) --p.countdown();
    if (!p.is_guest() && !p.is_special_guest()) return;
    switch (p.bubble()) {
    case Bubble::WantsWaiter: return wait_at_table(p, r, Bubble::NoWaiterCame, 0x4e, 40);
    case Bubble::WantsPizza: return wait_at_table(p, r, Bubble::NoPizzaCame, 0x5f, 15);
    case Bubble::NoWaiterCame: case Bubble::Verdict: case Bubble::Fading:
        if (!p.countdown()) p.set_bubble(Bubble::None);
        return;
    case Bubble::Empty: return eat(p);
    default: return;
    }
}
void disgust_guests(Person& by, Restaurant& r) {
    if (!by.figure()) return;
    auto& ports = people_ports();
    const bool smell = by.is(Role::SmellBomb);
    Building& b = *by.pizzeria();
    bool any = false;
    for (int i = 0; i < b.visitors().count; ++i) {
        Person& p = *visitor(b, i);
        if (!p.is_guest() || !p.is_near(by, smell ? 240 : 70)) continue;
        if (p.bubble() == Bubble::Empty)
            if (Cell* const table = clear_plate(p)) ports.redraw_table(*by.map(), *table);
        p.sent_away() = true;
        p.set_bubble(Bubble::Disgusted);
        ports.start_countdown(p, Countdown::ShowComplaint);
        rate_restaurant(p, r, 0);
        any = true;
        remember_rating(by, r, 0); // the original notes it down for the animal, not for the guest
    }
    if (any) ports.play(r, smell ? Sound::Scream26 : Sound::Scream27);
}
void hand_back_orders(Person& waiter, Restaurant& r) {
    List& orders = waiter.orders();
    if (orders.count <= 0) return;
    for (int i = 0; i < orders.count; ++i) {
        Person& guest = *person(int32_t(orders.find(i)));
        if (guest.is(State::WaitingForPizza)) people_ports().order_to_cook(r, guest);
    }
    orders.clear();
}

// ---- in the street ----------------------------------------------------------------------------------------------------------
namespace {
void begin_search(Person& p) {
    p.set_bubble(Bubble::Hungry);
    people_ports().start_countdown(p, Countdown::Search);
    p.searching() = true;
    p.set_state(State::Strolling);
    p.seen().clear();
}
void get_hungry(Person& p) {
    auto& ports = people_ports();
    if (p.is(State::AtBuilding)) {
        Building* const b = p.building().get();
        if (b && (b->type() == BuildingType::Residence || b->type() == BuildingType::OtherResidence) && random().in_range(1, 100) > 50) {
            b->show_signs(*p.map(), Building::kPhone);
            p.set_state(State::WaitingForCourier);
            p.set_bubble(Bubble::OnThePhone);
            return ports.start_countdown(p, Countdown::OnThePhone);
        }
        p.come_out_of(b);
    }
    begin_search(p);
}
} // namespace
void guest_outside(Person& p, int time_zone) {
    auto& ports = people_ports();
    if (p.countdown() > 0) --p.countdown();
    if (p.is_special_guest()) return;
    const bool over = p.countdown() == 0;
    const auto forget_pizzerias = [&] {
        p.searching() = false;
        p.found() = false;
    };
    constexpr int kPhoneSteps = 16;
    switch (p.bubble()) {
    case Bubble::Hungry:
        if (!over) return show_clock(p, 0x28);
        ports.start_countdown(p, Countdown::GiveUp);
        p.set_bubble(Bubble::GaveUp);
        forget_pizzerias();
        if (!p.check_plan(time_zone)) p.follow_plan();
        return;
    case Bubble::GaveUp:
        if (!over) return;
        p.set_bubble(Bubble::None);
        return ports.start_countdown(p, Countdown::UntilHungry);
    case Bubble::OnThePhone:
        if (over) {
            ports.start_countdown(p, Countdown::PizzaIsComing);
            p.set_bubble(Bubble::PizzaIsComing);
            forget_pizzerias();
        }
        if (p.building())
            p.building()->set_phone_progress(*p.map(), uint8_t(over ? kPhoneSteps : std::min(kPhoneSteps - steps_left(p, kSixteenth), kPhoneSteps - 1)));
        return;
    case Bubble::PizzaIsComing:
        if (!over) return;
        p.set_bubble(Bubble::None);
        p.set_state(State::AtBuilding);
        ports.start_countdown(p, Countdown::UntilHungry);
        if (p.building()) p.building()->hide_signs(*p.map(), Building::kPhone);
        return;
    case Bubble::None:
        if (over) get_hungry(p);
        return;
    default: return;
    }
}

// ---- who has to leave the restaurant ------------------------------------------------------------------------------------------
bool Person::leave_if_told() {
    if (!off_duty() && !sent_away()) return false;
    auto& ports = people_ports();
    const auto head_for_exit = [&] {
        halt();
        set_state(State::GoingToExit);
    };
    const auto say_goodbye = [&] {
        if (!off_duty()) return;
        set_bubble(Bubble::OffDuty);
        ports.start_countdown(*this, Countdown::ShowComplaint);
    };
    if (is_guest() || is_special_guest()) {
        if (!sent_away()) return false;
        if (is(State::WaitingForPizza) || is(State::WaitingForWaiter) || is(State::Eating)) {
            if (bubble() == Bubble::Empty)
                if (Cell* const table = clear_plate(*this)) ports.redraw_table(*map(), *table);
            if (bubble() != Bubble::Fading) {
                set_bubble(Bubble::None);
                ports.start_countdown(*this, Countdown::UntilHungry);
                searching() = false;
                found() = false;
            }
            leave_table(*this);
        } else if (!is(State::GoingToExit) && !is(State::AtExit)) {
            head_for_exit();
            if (bubble() != Bubble::Fading) set_bubble(Bubble::None);
        }
        sent_away() = false;
        return true;
    }
    switch (role()) {
    case Role::Official: case Role::Cleaner: case Role::Punk: case Role::Mayor: case Role::Exterminator:
        if (!sent_away()) return false;
        set_job(Job::None);
        head_for_exit();
        return true;
    case Role::Guard: case Role::Gangster: case Role::Thug: case Role::Courier:
        if (!sent_away()) return false;
        give_up_job();
        head_for_exit();
        return true;
    case Role::Cook: case Role::Manager:
        head_for_exit();
        say_goodbye();
        return true;
    case Role::Waiter: {
        head_for_exit();
        constexpr int32_t kEmptyTray = 0x10;
        set_gait(kEmptyTray);
        if (pizzeria())
            if (Restaurant* const r = game().restaurant_in(*pizzeria())) hand_back_orders(*this, *r);
        say_goodbye();
        return true;
    }
    case Role::ErrandBoy:
        set_job(Job::None);
        head_for_exit();
        set_gait(0);
        say_goodbye();
        return true;
    default: return false;
    }
}
} // namespace pc2::sim
