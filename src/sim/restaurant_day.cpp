// A restaurant during the day: opening, closing, guests, reports and warnings.
#include <cstdio>
#include "sim/messages.h"
#include "sim/restaurant_internal.h"
#include "sim/text_numbers.h"

namespace pc2::sim {
namespace {
constexpr int next_hour(int hour) { return hour >= 23 ? 0 : hour + 1; }
constexpr int kAging[] = {35, 30, 23};              // of ingredients, by size of the restaurant
void tell_of_stars(Restaurant& r, bool more) {
    const char* const text = texts()[more ? text_id::kStarAwarded : text_id::kStarTakenAway];
    char full[256];
    std::snprintf(full, sizeof full, text, r.name());
    game().messages().tell(more ? statement::kStarAwarded : statement::kStarTakenAway, MessageKind::General, 4, 1, r.building().get(), false, text, full);
}
constexpr int8_t kLeastWarmth[kGuestGroups] = {14, 16, 20, 13, 20, 20, 24, 17};
} // namespace

void raise(Alarm a, Building& b) {
    struct Text { int32_t statement; MessageKind kind; int32_t page, title, text; };
    constexpr int32_t kInformationPage = 1, kSubjectPage = 10;
    const auto text = [a]() -> Text {
        switch (a) {
        case Alarm::Victims: return {statement::kNone, MessageKind::Warning, kSubjectPage, text_id::kVictimsTitle, text_id::kVictimsText};
        case Alarm::Vermin: return {statement::kNone, MessageKind::Warning, kSubjectPage, text_id::kVerminTitle, text_id::kVerminText};
        case Alarm::NoGuard: return {statement::kNone, MessageKind::Warning, kSubjectPage, text_id::kNoGuardTitle, text_id::kNoGuardText};
        case Alarm::Fright: return {statement::kAttack, MessageKind::Attack, kInformationPage, text_id::kAttack, text_id::kHireGuardsText};
        }
        return {};
    }();
    const auto number = int32_t(a);                 // one message of each kind; about fright one for each building
    Messages& all = game().messages();
    if (a == Alarm::Fright ? all.with_tag(number, &b) : all.with_tag(number)) return;
    all.set_tag(all.tell(text.statement, text.kind, 4, text.page, &b, false, texts()[text.title], texts()[text.text]), number);
}

void Restaurant::pass_hour(int hour) {
    if (hour % 3 == 0) pass_slot(hour);
    if (!closed()) {
        // The first open hour after a break starts the counters of the guests anew.
        const uint8_t* const open = open_hours();
        int opening = 23, left = 30;
        while (open[opening] && left > 0) { opening = next_hour(opening); --left; }
        while (!open[opening] && left > 0) { opening = next_hour(opening); --left; }
        if (open[opening] && left > 0 && opening == hour) {
            std::ranges::fill(reinterpret_cast<int32_t (&)[kGuestGroups * 2]>(guests_by_sex()), 0);
            std::ranges::fill(reinterpret_cast<int32_t (&)[kGuestGroups * kCompanies]>(guests_lost_to()), 0);
        }
        const int next = next_hour(hour);
        if (!open[hour] && !open[next] && !open[next_hour(next)]) game().rivals()->work_hour(*this);
        drop_litter();
        repair_by_manager();
        // A cleaner comes when nobody is at work.
        if (is_open(0)) {
            if (Person* const p = cleaner()) p->sent_away() = 1;
        } else if (!cleaner() && count_litter() > 0) game().city(game().current_city())->send_cleaner(*this);
        send_staff(hour);
    }
    hours_with_victims() = victims() ? hours_with_victims() + 1 : 0;
    hours_with_vermin() = count_vermin() ? hours_with_vermin() + 1 : 0;
    if (is_users(*this)) {
        constexpr int32_t kHoursUntilAlarm = 24;
        if (hours_with_victims() == kHoursUntilAlarm) raise(Alarm::Victims, *building());
        if (hours_with_vermin() == kHoursUntilAlarm) raise(Alarm::Vermin, *building());
    }
    staff_changed();
}

// Every three hours.
void Restaurant::pass_slot(int hour) {
    const int slot = hour / 3;
    SlotReport& r = report();
    r.steps = int16_t(game().ticks_of_slot());
    Statistics& s = statistics();
    s[Served][0][slot] = r.guests * 7;
    s[NoSeat][0][slot] = r.no_seat;
    // Meant as a share of the time in work, but the division of whole numbers leaves only all or nothing.
    const auto load = [&](Profession job) { return r.steps ? (1 - r.idle[int(job)] / r.steps) * r.guests : 0; };
    s[ServiceLoad][0][slot] = load(Profession::Waiter);
    s[KitchenLoad][0][slot] = load(Profession::Cook);

    const int least = manager() ? least_freshness() : -1;
    for (int i = 0; i < stocks().count; ++i) {
        Stock& stock = *stocks().at<Stock>(i);
        if (!stock.delivered) continue;
        const int freshness = std::max(stock.keeping / 10 - kAging[size()] - 10 + stock.freshness, 0);
        if (freshness > truncate(double(stock.fresh_when_bought) * least * 0.01f)) stock.freshness = freshness;
        else throw_away(i);
    }

    SlotReport& kept = reports()[(slot - 1) & 7];
    kept.complete = 0;
    kept = r;
    r = {};
    kept.complete = 1;
    if (building()->count_visitors(Role::Cockroach) > 0) breed_vermin();
}

void Restaurant::pass_day(int with_warnings) {
    const Clock& now = game().clock();
    accounts().add(new_account(now.days, now.year));
    if (with_warnings && is_users(*this)) {
        Company& c = company_of(*this);
        if (c.level() >= 2 && !c.guards_of(this, Role::Guard)) raise(Alarm::NoGuard, *building());
    }
    const int day = now.days;
    wear_out();
    for (int t = 0; t < kGuestGroups; ++t) { // the charts begin with the last value of the day before
        sales_yesterday()[t][kSlots] = sales_yesterday()[t][kSlots - 1];
        guests_yesterday()[t][kSlots] = guests_yesterday()[t][kSlots - 1];
    }
    // After a hundred days the chart is full. The original then goes on in the row of the next guest type, and so does this.
    int32_t* const chart = &guests_by_day()[0][0] + (day - 1);
    for (int t = 0; t < kGuestGroups; ++t) {
        for (int s = 0; s < kSlots; ++s) {
            chart[t * kChartDays] += guests_today()[t][s];
            guests_yesterday()[t][s] = guests_today()[t][s];
            sales_yesterday()[t][s] = sales_today()[t][s];
        }
    }
    for (auto& [today, yesterday] : statistics()) {
        yesterday[kSlots] = yesterday[kSlots - 1];
        for (int s = 0; s < kSlots; ++s) { yesterday[s] = today[s]; today[s] = 0; }
    }
    spend(int(Expense::Rent), float(rent()), false, kAll);
    std::fill_n(&guests_today()[0][0], sizeof(GuestTable) / sizeof(int32_t), 0);
    std::fill_n(guests_lost(), 9, 0);
    std::fill_n(&sales_today()[0][0], 81, 0.0f);
}

void Restaurant::forget_reports() { for (int s = 0; s < kSlots; ++s) reports()[s].complete = 0; }
void Restaurant::copy_reports(SlotReport* to) { std::copy_n(reports(), kSlots, to); }
void Restaurant::count_guest(int type, int woman) { ++guests_by_sex()[type][woman]; }
void Restaurant::guest_came(int type) {
    ++report().guests;
    if (type >= 0 && type < kGuestGroups) ++report().guests_by_type[type];
}

// The most demanding guests give the stars. One comes or goes at a time.
bool Restaurant::update_stars() {
    constexpr int kJudges = 5;
    const int quality = (staff_rating(kJudges) + room_rating(kJudges) + menu_rating(kJudges)) / 3;
    constexpr int32_t kUsualDemand = 75;
    const int first = (City::kUsualMayorFavour - game().city(city())->mayor_favour()[company()]) / 8 + kUsualDemand;
    int earned = 0;
    for (int star = 0; star < 5; ++star) earned += quality >= first + 3 * star;
    if (earned == stars()) return false;
    const bool more = earned > stars();
    if (more && stars() == 5) return false;
    stars() += more ? 1 : -1;
    // Compares the number of the restaurant, not that of the company: only one of the user's restaurants gets the message.
    if (number() == game().own_player_company()) tell_of_stars(*this, more);
    return more;
}
void Restaurant::add_victim() {
    game().rivals()->change_anger_of(company(), victims() ? 1 : 5);
    ++victims();
}

// The restaurant is given up: its last day goes to the company.
void Restaurant::close_books() {
    const int today = game().clock().days;
    Account& total = *company_of(*this).account(today);
    if (Account* const a = account(kAll)) for (int i = 0; i < kExpenses; ++i) total.expenses()[i] = float(double(a->expenses()[i]) + total.expenses()[i]);
    float& closed_restaurants = total.income()[kSales];
    closed_restaurants = float(income(kAll, kAll, today) + closed_restaurants);
    while (staff().count > 0) dismiss(staff().at<Shift>(0), 0);
}

int Restaurant::hygiene_problem() {
    if (count_vermin() > 0) return 2;
    constexpr int32_t kDirtyBelow = 40, kSpoiltBelow = 10;
    if (cleanliness() < kDirtyBelow) return 3;
    for (int i = 0; i < stocks().count; ++i) if (stocks().at<Stock>(i)->freshness < kSpoiltBelow) return 1;
    return 0;
}
int Restaurant::staff_problem() {
    for (int i = 0; i < staff().count; ++i) {
        Employee& e = employee_at(staff(), i);
        if (e.health() < Employee::kExhaustedBelow) return 5;
        if (e.motivation() < Employee::kUnmotivatedBelow) return 4;
    }
    return 0;
}
int Restaurant::crime_problem() {
    constexpr int kFromCrime = 0x19;
    return income(kFromCrime, game().clock().year, game().clock().days) > 0 ? 6 : 0;
}
int Restaurant::count_litter() { return litter().count; }
bool Restaurant::is_warm_enough(int type) { return kLeastWarmth[type] < temperature(); }
} // namespace pc2::sim
