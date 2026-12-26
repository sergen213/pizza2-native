// The person who leads a company: saved games, and what happens to him every hour.
#include "sim/player.h"
#include "sim/settings.h"
#include <string>
#include "sim/animation.h"
#include "sim/city_work_ports.h"
#include "sim/employee.h"
#include "sim/game.h"
#include "sim/goals.h"
#include "sim/host.h"
#include "sim/messages.h"
#include "sim/player_ports.h"
#include "sim/random.h"
#include "sim/restaurant.h"
#include "sim/texts.h"

namespace pc2::sim {
namespace {
PlayerPorts* g_ports;
// Fields in the order of the file.
struct Part { uint16_t offset, bytes; };
constexpr Part kParts[] = {{0x84, 4}, {0x88, 4}, {0x08, 4}, {0x0c, 0x20}, {0x2c, 4}, {0x30, 4}, {0x3c, 24}, {0x54, 24}, {0x6c, 24}, {0x34, 4}, {0x38, 4}};
int32_t& unknown_84(Player& p) { return p.field<int32_t>(0x84); }
} // namespace
void set_player_ports(PlayerPorts& p) { g_ports = &p; }

void Player::create() {
    medals().create(0);
    vtable() = host().vtable(Class::Player);
    unknown_84(*this) = is_human() = 1;
    company() = -1;
    for (int t = 0; t < kTalents; ++t) born_talents()[t] = learned_talents()[t] = levels()[t] = 0;
    for (const size_t unknown : {0x2c, 0x34}) field<int32_t>(unknown) = 0;
    campaigns_won() = 0;
    crimes() = 0;
    missions() = nullptr;
    tasks() = nullptr;
}
namespace {
template <class T> T* make(auto&&... from) {
    T* const t = static_cast<T*>(host().allocate(T::kBytes));
    t->create(from...);
    return t;
}
} // namespace
void Player::create(Reader& in) {
    medals().create(0);
    vtable() = host().vtable(Class::Player);
    for (const Part& p : kParts) in.read(&field<uint8_t>(p.offset), p.bytes);
    Employee* const e = static_cast<Employee*>(host().allocate(Employee::kBytes));
    e->vtable() = host().vtable(Class::Employee);
    e->load(in);
    record() = e;
    const int32_t count = in.get<int32_t>();
    if (count < 0 || count > kMostSavedEntries) return in.fail();
    for (int32_t i = 0; i < count; ++i) medals().add(make<Medal>(in));
    missions() = in.get<int32_t>() ? make<Missions>(in) : nullptr;
    tasks() = in.get<int32_t>() ? make<Goals>(in) : nullptr;
}
void Player::save(Writer& out) {
    for (const Part& p : kParts) out.write(&field<uint8_t>(p.offset), p.bytes);
    record()->save(out);
    out.put(medals().count);
    for (int32_t i = 0; i < medals().count; ++i) medals().at<Medal>(i)->save(out);
    out.put(missions() ? 1 : 0);
    if (missions()) missions()->save(out);
    out.put(tasks() ? 1 : 0);
    if (tasks()) tasks()->save(out);
}
void* Player::destroy_and_release(int32_t release) {
    vtable() = host().vtable(Class::Player);
    for (int32_t i = 0, count = medals().count; i < count; ++i) if (Object* const m = medals().at<Object>(i)) host().destroy(m);
    host().destroy(missions().get());
    host().destroy(tasks().get());
    host().destroy(record().get());
    medals().destroy();
    if (release & 1) host().release(this);
    return this;
}
void Player::become_computer() {
    unknown_84(*this) = 1;
    is_human() = 0;
}
void Player::create_missions() {
    missions() = make<Missions>();
    tasks() = make<Goals>();
}
void Player::take_choice() {
    const PlayerChoice& c = g_ports->choice();
    for (int t = 0; t < kTalents; ++t) {
        born_talents()[t] = c.born_talents[t];
        learned_talents()[t] = c.learned_talents[t];
        levels()[t] = c.levels[t];
    }
    field<int32_t>(0x2c) = c.field_2c;
    campaigns_won() = c.campaigns_won;
    record()->hours() = c.hours;
}
int32_t Player::violence() {
    Company& c = *game().company(company());
    return c.bombs_set() + c.fights() + c.attacks();
}

namespace {
void run_missions(Player& p) {
    Missions& m = *p.missions();
    if (!m.offered()) {
        constexpr int32_t kTutorialIsOver = 9;
        Player::Tasks& t = *p.tasks();
        if (t.is_won() || city_work_ports().settings().has_missions != 1 || (!t.is_over() && t.tutorial_step() <= kTutorialIsOver)) return;
        if (m.hours_to_offer()) {
            if (--m.hours_to_offer() < 0) m.hours_to_offer() = 0;
            return;
        }
        m.offer(Missions::kChoose, Missions::kChoose, Mission::None, Missions::kChoose, Missions::kChoose, Reward::None, Punishment::None);
        m.letter() = game().messages().tell(33, MessageKind::Mission, -1, -1, nullptr, true, texts()[51], texts()[16]);
        m.offered() = true;
        return;
    }
    if (--m.hours_left()) return;
    if (m.mission() == Mission::LoseNoGuests) {             // the end of the time is what it asks for
        game().missions().note(Mission::LoseNoGuests);
        m.check(Mission::LoseNoGuests);
        return;
    }
    game().messages().remove(m.letter(), true);
    m.offered() = false;
    close_mission_letter();
    if (m.accepted()) {
        m.punish();
        tell_of_punishment(m.punishment());
    }
    m.forget();
    m.hours_to_offer() = int32_t(random().in_range(19, 29));
}
int32_t count_staff(Company& c) {
    int32_t all = 0;
    for (int32_t i = 0; i < c.restaurants().count; ++i) all += c.restaurants().at<Restaurant>(i)->count_staff(uint32_t(kAll));
    return all;
}
void tell_of_talent(Talent t, int32_t level) {
    using namespace phrases;
    constexpr struct { PhraseList levels; int32_t talent; } kTexts[] = {{kEmployeesReached, 767}, {kAttacksReached, 768}, {kMedalsReached, 769}, {kRestaurantsReached, 770}, {kSalesReached, 771}, {kDefencesReached, 772}};
    const auto& [levels, talent] = kTexts[int(t)];
    const std::string text = std::string(levels[level - 1]) + " \n " + texts()[talent];
    game().messages().tell(21, MessageKind::General, 1, 2, nullptr, false, texts()[742], text.c_str());
}
// A talent grows with every goal of its kind that is reached, four times.
void learn(Player& p, Company& c, Talent talent, const int32_t (&goals)[Player::kMostLevel], const auto& reached) {
    int32_t& level = p.levels()[int(talent)];
    if (level >= Player::kMostLevel || reached() < goals[level]) return;
    ++p.learned_talents()[int(talent)];
    ++level;
    if (game().is_own(&c)) tell_of_talent(talent, level);
}
} // namespace

void Player::pass_hour(int32_t hour) {
    if (tasks()) tasks()->pass_hour(hour);
    if (missions()) {
        missions()->work_hour(hour);
        run_missions(*this);
    }
    Company& c = *game().company(company());
    learn(*this, c, Talent::Purchaser, {25, 50, 100, 150}, [&] { return count_staff(c); });
    learn(*this, c, Talent::Gangster, {10, 50, 100, 150}, [&] { return violence(); });
    learn(*this, c, Talent::Expert, {1, 5, 10, 15}, [&] { return medals().count; });
    learn(*this, c, Talent::Politician, {2, 4, 6, 8}, [&] { return c.restaurants().count; });
    learn(*this, c, Talent::Salesperson, {100'000, 200'000, 300'000, 400'000}, [&] { return whole(c.income_with_restaurants(kAll, game().clock().days)); });
    learn(*this, c, Talent::Guard, {1, 10, 50, 100}, [&] { return crimes(); });
}
} // namespace pc2::sim
