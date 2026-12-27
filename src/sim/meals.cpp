// Guests: hunger, choice of a pizza, patience and opinion.
#include "sim/meals.h"
#include <algorithm>
#include <vector>
#include "sim/company.h"
#include "sim/goals.h"
#include "sim/host.h"
#include "sim/missions.h"
#include "sim/people_internal.h"

namespace pc2::sim {
namespace {
void remember_rating(Person& p, Restaurant& r, int rating) { p.last_rating(r.company()) = rating; }
bool is_own(Restaurant& r) { return r.company() == game().own_player_company(); }

// Steps that remain of a countdown when the whole of it has 1 / share steps.
int steps_left(Person& p, float share) {
    const float steps = float(p.countdown() / (p.countdown_start() * double(share)));
    return int(steps >= 0 ? steps + 0.5 : steps - 0.5);
}
constexpr float kSixteenth = 0.0625f, kNinth = 1.0f / 9;
// Wishes are shown with a clock of 16 pictures that ends with `last`.
void show_clock(Person& p, Sign last) { p.show_bubble_picture(std::min(int(last) + 1 - steps_left(p, kSixteenth), int(last))); }
// What the pictures of a table show on its sides: 0 = nothing, otherwise a pizza with 0..8 parts eaten.
constexpr uint8_t kPlates[4] = {0x28, 0x1e, 0x14, 0x0a};
} // namespace

// ---- the meal ----------------------------------------------------------------------------------------------------------
int rate_pizza(Person& p, Building& b, Order& o, bool by_quality) {
    Restaurant& r = *game().restaurant_in(b);
    City& city = *game().cities().at<City>(p.city());
    Recipe& recipe = *o.recipe;
    const int liking = recipe.rating_at_price(r, o.price, p.guest_group());
    const int quality = r.baking_rating(0, p.guest_group());
    constexpr int kDough = 0;
    int taste = 0, trend = 0, opinion = 0, toppings = 0;
    for (int i = 0; i < kIngredients; ++i) {
        if (recipe.amount(i) <= 0) continue;
        Ingredient& what = *game().ingredient(i);
        int32_t trend_here = 0, taste_here = 0;
        city.appeal(false, uint8_t(p.guest_group()), what, trend_here, taste_here);
        if (i != kDough) {
            opinion += city.kind_appeal(p.guest_group(), what.kind());
            trend += trend_here;
            ++toppings;
        }
        taste += taste_here;
    }
    constexpr int kPlainPizza = -40;
    const int extra = toppings ? taste + trend / toppings + opinion / toppings : kPlainPizza;
    const int total = (by_quality ? (liking + quality) / 2 : liking) + extra;
    const int bonus = r.manager() ? r.haggling() : 0;
    constexpr float kPercent = 0.01f;
    return std::clamp(int((bonus + 100.0) * total * double(kPercent)), 0, 100);
}

namespace {
// Pictures of the verdict that a guest shows after his meal.
Sign verdict_on(Person& p, Restaurant& r, Recipe& recipe, int rating) {
    constexpr int kPoorRoom = 30, kPoorStaff = 20, kPoorPizza = 30, kPoorMusic = 20;   // ratings below them are what he complains about
    const int group = p.guest_group();
    if (const int punks = r.building() ? r.building()->count_visitors(Role::Punk) : 0; punks > 0) {
        const int bearable = group == int(Role::Kid) ? 2 : group == int(Role::Student) ? 3 : group == int(Role::Lout) ? 4 : 0;
        if (group != int(Role::Teen) && punks > bearable) return Sign::DislikesPunks;
    }
    if (r.room_rating(group) < kPoorRoom) return Sign::DislikesFurniture;
    if (r.staff_rating(group) < kPoorStaff) return Sign::DislikesStaff;
    if (recipe.rating_of(group) < kPoorPizza) return Sign::DislikesPizza;
    r.rate_comfort(group, true);
    if (r.comfort_ratings()[group] < kPoorMusic) return Sign::DislikesMusic;
    r.rate_comfort(group, false);
    if (r.is_cold()) return Sign::TooCold;
    struct Step { int least; Sign sign; };
    constexpr Step kSteps[] = {{85, Sign::Best}, {70, Sign::VeryGood}, {55, Sign::Good}, {45, Sign::Fair}, {30, Sign::Poor},
                               {15, Sign::Best}};  // the best picture for one of the worst meals, as in the original
    for (const Step& s : kSteps) if (rating >= s.least) return s.sign;
    return Sign::Worst;
}
// The competitors he passed on his way here have lost him.
void beat_competitors(Person& p, Restaurant& r) {
    const int n = p.seen().count;
    for (int i = 0; i < n; ++i) {
        Building& b = *p.seen().at<Building>(i);
        if (b.type() != BuildingType::Restaurant) continue;
        Restaurant* const other = game().restaurant_in(b);
        if (!other || other == &r || other->company() == r.company()) continue;
        ++other->guests_lost_to()[p.guest_group()][r.company()];
        ++other->guests_lost()[p.guest_group()];
        if (!is_own(r)) continue;
        game().missions().note(Mission::TakeGuestsAway, 1);
        game().missions().check(Mission::TakeGuestsAway);
    }
    p.seen().clear();
}
void judge_meal(Person& p, Building& b, Restaurant& r, Order& o) {
    const int group = p.guest_group();
    r.count_guest(group, p.look() & 1);
    ++r.guests_today()[group][game().three_hours()];
    beat_competitors(p, r);
    o.rating = rate_pizza(p, b, o, true);
    const int sum = r.room_rating(group) + r.staff_rating(group) + r.menu_rating(group) + o.rating;
    const int rating = sum / 4 + r.people_bonus(group);
    constexpr int kPleaseTourists = 6, kPleased = 80, kHappy = 70;
    if (is_own(r) && rating >= kPleased && p.is(Role::Tourist)) users_goals().add_progress(kPleaseTourists);
    if (!p.is_special_guest()) {
        ++p.visits(r.company());
        remember_rating(p, r, rating);
        if (is_own(r)) {
            game().missions().note(Mission::EveryGuest, p.id());
            game().missions().check(Mission::EveryGuest);
        }
    }
    rate_restaurant(p, r, rating);
    p.verdict() = int32_t(verdict_on(p, r, *o.recipe, rating));
    // Where something in the restaurant itself displeased him, the rating of the pizza is not noticed.
    if (p.verdict() > int32_t(Sign::TooCold) && rating >= kHappy && is_own(r)) {
        game().missions().note(Mission::HappyGuests, 1);
        game().missions().check(Mission::HappyGuests);
    }
    o.recipe = nullptr;
    r.add_served(&o);
}
} // namespace

int order_pizza(Person& p, Building& b) {
    Company& company = *game().company_or_none(b.company());
    Restaurant& r = *game().restaurant_in(b);

    struct Choice { Order* order; int rating; };
    std::vector<Choice> menu;
    for (int i = 0; i <= company.recipes_on_menu(); ++i) {
        const bool last = i == company.recipes_on_menu();
        Recipe* const recipe = last ? r.own_pizza().get() : company.recipe_on_menu(i);
        if (last && !recipe) break;
        Order& o = *static_cast<Order*>(host().allocate(sizeof(Order)));
        o.recipe = recipe;
        o.price = float(recipe->menu_price(r, Recipe::kOwnMargin));
        menu.push_back({&o, rate_pizza(p, b, o, false)});
    }
    std::ranges::stable_sort(menu, std::ranges::greater{}, &Choice::rating);
    if (menu.empty()) {
        ++r.report().no_menu;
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
    o.rating = menu[size_t(choice)].rating;
    o.guest_group = p.guest_group();
    o.guest = p.id();
    const int amount = r.bake(&o, true);
    if (amount) judge_meal(p, b, r, o);
    else ++r.report().sold_out;
    for (const Choice& c : menu) if (c.order != &o) host().release(c.order);
    if (!amount) host().release_forgotten(&o);              // the restaurant keeps it only when there were enough ingredients
    return amount;
}

void rate_restaurant(Person& p, Restaurant& r, int rating) {
    const int company = r.company();
    if (p.regular_of() == company) p.regular_of() = -1;
    constexpr int kEnthusiastic = 96;                           // comes again and thinks less of all others
    if (rating >= kEnthusiastic) {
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
    Cell* const table = p.map()->beside_seat(p.goal(), p.figure()->sequence());
    if (!table || !table->state) return nullptr;
    if (const int side = p.motion() - motion::kGuestEats; side >= 0 && side < 4) table->state->flags[side] = 0;
    return table;
}
namespace {
void leave_table(Person& p) {
    p.stop_motion();
    p.set_state(State::LeavingTable);
}
void lose_patience(Person& p, Restaurant& r, Bubble complaint) {
    p.set_bubble(complaint);
    ++r.report().waited_too_long;
    p.start_countdown(Countdown::ShowComplaint);
    leave_table(p);
    constexpr int kNeglected = 20;
    rate_restaurant(p, r, kNeglected);
    remember_rating(p, r, kNeglected);
    if (!is_own(r)) return;
    game().missions().note(Mission::LoseNoGuests, 1);
    game().missions().check_limit(Mission::LoseNoGuests, kNeglected);
}
void wait_at_table(Person& p, Restaurant& r, Bubble complaint, Sign last_picture, int minutes_needed) {
    if (!p.countdown()) return lose_patience(p, r, complaint);
    show_clock(p, last_picture);
    if (r.is_open(minutes_needed)) return;
    leave_table(p);
    p.set_bubble(Bubble::None);
}
void eat(Person& p) {
    Cell* table;
    if (p.countdown()) {
        const int eaten = std::min(9 - steps_left(p, kNinth), 8);
        table = p.map()->beside_seat(p.goal(), p.figure()->sequence());
        if (const int side = p.motion() - motion::kGuestEats; side >= 0 && side < 4) table->state->flags[side] = uint8_t(eaten + kPlates[side]);
    } else {
        table = clear_plate(p);
        // A fat man orders again and again. He was meant to stop after a day, but the hours are taken from a field of the clock
        // that is always 0.
        constexpr int32_t kDay = 24;
        if (p.is(Role::FatMan) && int32_t(game().clock().total_hours) - p.counter() < kDay) {
            p.set_state(State::WaitingForWaiter);
            p.stop_motion();
            p.set_bubble(Bubble::WantsWaiter);
            p.start_countdown(Countdown::ForWaiter);
            return p.start_motion(p.facing() + motion::kGuestSits);
        }
        leave_table(p);
        p.set_bubble(Bubble::Verdict);
        p.start_countdown(Countdown::ShowVerdict);
    }
    if (table) p.map()->redraw_table(*table);
}
} // namespace
void guest_waits(Person& p, int phase) {
    constexpr int kMinutesToOrder = 40, kMinutesToEat = 15; // before the restaurant closes
    Restaurant& r = *game().restaurant_in(*p.pizzeria());
    constexpr int kStepsPerCount = 10;
    if (phase % kStepsPerCount == 0 && p.countdown() > 0) --p.countdown();
    if (!p.is_guest() && !p.is_special_guest()) return;
    switch (p.bubble()) {
    case Bubble::WantsWaiter: return wait_at_table(p, r, Bubble::NoWaiterCame, Sign::WaiterClockEnds, kMinutesToOrder);
    case Bubble::WantsPizza: return wait_at_table(p, r, Bubble::NoPizzaCame, Sign::PizzaClockEnds, kMinutesToEat);
    case Bubble::NoWaiterCame: case Bubble::Verdict: case Bubble::Fading:
        if (!p.countdown()) p.set_bubble(Bubble::None);
        return;
    case Bubble::Empty: return eat(p);
    default: return;
    }
}
void disgust_guests(Person& by, Restaurant& r) {
    if (!by.figure()) return;
    constexpr int kSmellReaches = 240, kSightReaches = 70;
    const bool smell = by.is(Role::StinkBomb);
    Building& b = *by.pizzeria();
    bool any = false;
    for (int i = 0; i < b.visitors().count; ++i) {
        Person& p = *visitor(b, i);
        if (!p.is_guest() || !p.is_near(by, smell ? kSmellReaches : kSightReaches)) continue;
        if (p.bubble() == Bubble::Empty)
            if (Cell* const table = clear_plate(p)) by.map()->redraw_table(*table);
        p.sent_away() = true;
        p.set_bubble(Bubble::Disgusted);
        p.start_countdown(Countdown::ShowComplaint);
        rate_restaurant(p, r, 0);
        any = true;
        remember_rating(by, r, 0); // the original notes it down for the animal, not for the guest
    }
    if (any) play(r, smell ? Noise::Scream26 : Noise::Scream27);
}
void hand_back_orders(Person& waiter, Restaurant& r) {
    List& orders = waiter.orders();
    if (orders.count <= 0) return;
    for (int i = 0; i < orders.count; ++i) {
        Person& guest = *person(int32_t(orders.find(i)));
        if (guest.is(State::WaitingForPizza)) r.add_order(guest);
    }
    orders.clear();
}

// ---- in the street ----------------------------------------------------------------------------------------------------------
namespace {
void begin_search(Person& p) {
    p.set_bubble(Bubble::Hungry);
    p.start_countdown(Countdown::Search);
    p.searching() = true;
    p.set_state(State::Strolling);
    p.seen().clear();
}
void get_hungry(Person& p) {
    if (p.is(State::AtBuilding)) {
        Building* const b = p.building().get();
        if (b && (b->type() == BuildingType::Residence || b->type() == BuildingType::OtherResidence) && random().in_range(1, 100) > 50) {
            b->show_signs(*p.map(), Building::kPhone);
            p.set_state(State::WaitingForCourier);
            p.set_bubble(Bubble::OnThePhone);
            return p.start_countdown(Countdown::OnThePhone);
        }
        p.come_out_of(b);
    }
    begin_search(p);
}
} // namespace
void guest_outside(Person& p, int time_zone) {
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
        if (!over) return show_clock(p, Sign::HungryClockEnds);
        p.start_countdown(Countdown::GiveUp);
        p.set_bubble(Bubble::GaveUp);
        forget_pizzerias();
        if (!p.check_plan(time_zone)) p.follow_plan();
        return;
    case Bubble::GaveUp:
        if (!over) return;
        p.set_bubble(Bubble::None);
        return p.start_countdown(Countdown::UntilHungry);
    case Bubble::OnThePhone:
        if (over) {
            p.start_countdown(Countdown::PizzaIsComing);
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
        p.start_countdown(Countdown::UntilHungry);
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
    const auto head_for_exit = [&] {
        halt();
        set_state(State::GoingToExit);
    };
    const auto say_goodbye = [&] {
        if (!off_duty()) return;
        set_bubble(Bubble::OffDuty);
        this->start_countdown(Countdown::ShowComplaint);
    };
    if (is_guest() || is_special_guest()) {
        if (!sent_away()) return false;
        if (is(State::WaitingForPizza) || is(State::WaitingForWaiter) || is(State::Eating)) {
            if (bubble() == Bubble::Empty)
                if (Cell* const table = clear_plate(*this)) map()->redraw_table(*table);
            if (bubble() != Bubble::Fading) {
                set_bubble(Bubble::None);
                this->start_countdown(Countdown::UntilHungry);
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
