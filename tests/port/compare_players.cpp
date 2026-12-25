#include "coverage.h"
#include "installed.h"
#include <random>
#include "game/internal.h"
#include "port/port.h"
#include "sim/ad_campaign.h"
#include "sim/host.h"
#include "sim/people_ports.h"
#include "sim/player_ports.h"

// Players with their hours, advertising, and people in saved games.
using namespace pc2;
using namespace pc2::live;
using namespace pc2::sim;
namespace {
using guest::addr, guest::ref, guest::thiscall;

// A file in guest memory: position, then bytes. Both copies have their own.
constexpr uint32_t kStream = 0x1000, kStreamBytes = 1u << 22;
addr g_stream, g_read, g_write;
void stream_write(guest::Call& c) {
    if (c.r.ecx != kStream) { c.r.eax = thiscall(g_write, c.r.ecx, {c.args[0], c.args[1]}); return; }
    uint32_t& position = ref<uint32_t>(g_stream);
    if (position + c.args[1] > kStreamBytes) std::abort();
    std::memcpy(guest::ptr(g_stream + 4 + position), guest::ptr(c.args[0]), c.args[1]);
    position += c.args[1];
    c.r.eax = c.r.ecx;
}
void stream_read(guest::Call& c) {
    if (c.r.ecx != kStream) { c.r.eax = thiscall(g_read, c.r.ecx, {c.args[0], c.args[1]}); return; }
    uint32_t& position = ref<uint32_t>(g_stream);
    std::memcpy(guest::ptr(c.args[0]), guest::ptr(g_stream + 4 + position), c.args[1]);
    position += c.args[1];
    c.r.eax = c.r.ecx;
}
uint32_t written() { // of the bytes in the file
    uint32_t hash = 2166136261u;
    for (uint32_t i = 0; i < ref<uint32_t>(g_stream); ++i) hash = (hash ^ ref<uint8_t>(g_stream + 4 + i)) * 16777619;
    return hash;
}
struct Answers {
    uint32_t value = 2166136261u;
    Answers& operator<<(uint32_t v) { value = (value ^ v) * 16777619; return *this; }
};
addr at(const void* p) { return guest::to_guest(p); }

class PlayersCompare : public Compare, public testing::WithParamInterface<const char*> {
protected:
    static inline const Installed* parts;
    void load_save() {
        ASSERT_NO_FATAL_FAILURE(load(GetParam()));
        if (IsSkipped()) return;
        g_stream = guest::alloc_pages(kStreamBytes + 4);
        g_write = guest::hook(0x54cc2b, "write", stream_write, 8, 5);
        g_read = guest::hook(0x54cbc1, "read", stream_read, 8, 5);
        read_blocks();
        parts = new Installed([] { port::install_map(); port::install_recipes(); port::install_restaurant(); port::install_city(); port::install_people(); port::install_players(); });
    }
    void TearDown() override {
        write_coverage();
        Compare::TearDown();
    }
    static Comparison both(uint32_t seed, const std::function<uint32_t()>& work) {
        CompareOptions o;
        o.timeout_ms = 60'000;
        o.ignore = {{0x57dfc0, 28}, // totals of the flavours, never read again
                    {0x579b04, 8}, {0x585798, 8}}; // how often the locks of lists and heap were taken: rating a menu, see compare_restaurant.h
        begin_coverage();
        const Comparison c = parts->compare([&] {
            constexpr uint8_t kJump = 0xe9;             // to a native function
            if (g_coverage && ref<uint8_t>(0x50efe0) != kJump) watch_original_code();
            for (const uint32_t flag : {0x24cu, 0x250u, 0x254u}) ref<int32_t>(live::Game::object() + flag) = 0; // nobody else works in a copy
            host().random_state() = seed;
            return work();
        }, o);
        if (c) count_as_proven();
        return c;
    }
};
} // namespace

TEST_P(PlayersCompare, PeopleInFiles) {
    ASSERT_NO_FATAL_FAILURE(load_save());
    if (IsSkipped()) return;
    on_guest([] {
        const Comparison c = both(1, [] {
            Answers a;
            sim::Game& g = sim::game();
            const int32_t count = g.people().count;
            uint32_t& position = ref<uint32_t>(g_stream);
            for (int32_t i = 0; i < count; ++i) {
                Person& p = *g.people().at<Person>(i);
                if (!p.map()) continue;
                p.orders().add(uint32_t(i));
                p.seen().add(g.played_city().buildings().find(i % g.played_city().buildings().count));
                if (i % 3 == 0) p.destination() = p.node();
                position = 0;
                thiscall(0x5053d0, at(&p), {kStream});
                a << position << written();
                position = 0;
                a << thiscall(0x5049a0, guest::call(0x54e221, {Person::kBytes}), {kStream}) << position;
            }
            return a.value ^ uint32_t(count);
        });
        EXPECT_TRUE(c) << c;
    });
}
TEST_P(PlayersCompare, PlayersInFiles) {
    ASSERT_NO_FATAL_FAILURE(load_save());
    if (IsSkipped()) return;
    on_guest([] {
        const Comparison c = both(1, [] {
            Answers a;
            uint32_t& position = ref<uint32_t>(g_stream);
            for (int i = 0; i < kCompanies; ++i) {
                Player* const p = sim::game().player(i).get();
                if (!p) continue;
                const addr medal = thiscall(0x5019d0, guest::call(0x54e221, {sizeof(Medal)}), {0});
                ref<Medal>(medal).kind = MedalKind::BestRoom;
                ref<Medal>(medal).year = 2003;
                p->medals().add(medal);
                if (!p->missions() && i % 2 == 0) thiscall(0x50f4c0, at(p));
                for (uint32_t offset = 0x08; offset < 0x8c; offset += 4) p->field<uint32_t>(offset) = offset * 0x01010101u; // every field another value
                p->company() = i;
                position = 0;
                thiscall(0x50ea90, at(p), {kStream});
                a << position << written();
                position = 0;
                const addr copy = thiscall(0x50e8e0, guest::call(0x54e221, {Player::kBytes}), {kStream});
                a << position;
                thiscall(0x50f590, copy);
                thiscall(0x50efc0, copy);
                thiscall(0x50efb0, copy, {3});
                if (i % 2) a << thiscall(0x50e9c0, copy, {1});
            }
            const addr fresh = guest::call(0x54e221, {Player::kBytes});
            std::memset(guest::ptr(fresh), 0x5a, Player::kBytes);
            a << thiscall(0x50e8e0, fresh, {0});
            thiscall(0x50f4c0, fresh);
            return a.value;
        });
        EXPECT_TRUE(c) << c;
    });
}
TEST_P(PlayersCompare, Hours) {
    ASSERT_NO_FATAL_FAILURE(load_save());
    if (IsSkipped()) return;
    on_guest([] {
        for (uint32_t seed = 1; seed <= 12; ++seed) {
            const Comparison c = both(seed, [&] {
                Answers a;
                std::mt19937 dice(seed);
                const auto roll = [&](int low, int high) { return low + int(dice() % uint32_t(high - low + 1)); };
                sim::Game& g = sim::game();
                ref<uint8_t>(0x57bb3e) = seed % 4 != 0;
                if (Player* const p = g.player(0).get(); p && !p->missions()) thiscall(0x50f4c0, at(p));
                for (int i = 0; i < kCompanies; ++i) { // large companies: the same restaurant many times, and money today
                    Company* const c = g.company_or_none(i);
                    if (!c || !c->restaurants().count) continue;
                    if (c->player() >= 0 && g.player(c->player())) g.player(c->player())->company() = i;
                    for (int n = roll(0, 40); n; --n) c->restaurants().add(c->restaurants().find(0));
                    List& days = c->field<List>(0x164);
                    if (!days.count) continue;
                    const addr today = days.find(days.count - 1);
                    ref<int32_t>(today + 4) = g.clock().days;
                    ref<float>(today + 0x10) = float(roll(0, 500'000));
                }
                for (int hour = 0; hour < 60; ++hour) for (int i = 0; i < kCompanies; ++i) {
                    Player* const p = g.player(i).get();
                    if (!p || !g.company_or_none(p->company())) continue;
                    g.own_company() = roll(0, 1) ? p->company() : g.own_company();
                    if (p->tasks()) p->tasks()->tutorial_step() = roll(8, 12);
                    if (p->missions()) {
                        Missions& m = *p->missions();
                        if (m.is_running()) {
                            if (!roll(0, 2)) m.offered_hours() = 1;
                            if (!roll(0, 5)) m.offered_reward() = 0x23;
                            m.must_be_accepted() = uint8_t(roll(0, 1));
                        } else if (!roll(0, 2)) m.hours_to_next() = roll(-1, 1);
                    }
                    p->crimes() += roll(0, 3);
                    g.company(p->company())->attacks() += roll(0, 6);
                    if (!roll(0, 9)) p->levels()[roll(0, 5)] = roll(0, 4);
                    thiscall(0x50efe0, at(p), {uint32_t(hour % 24), 1, 2000});
                    if (Missions* const m = p->missions().get()) a << uint32_t(m->hours_to_next()) << uint32_t(m->offered_hours()) << uint32_t(m->offer_letter()) << m->is_running();
                }
                return (a << host().random_state()).value;
            });
            if (c.outcome == Comparison::Outcome::OriginalFailed) { ADD_FAILURE() << "the original does not survive seed " << seed; continue; }
            EXPECT_TRUE(c) << "seed " << seed << ": " << c;
        }
    });
}
TEST_P(PlayersCompare, Campaigns) {
    ASSERT_NO_FATAL_FAILURE(load_save());
    if (IsSkipped()) return;
    on_guest([] {
        const Comparison c = both(1, [] {
            Answers a;
            std::mt19937 dice(7);
            const auto roll = [&](int low, int high) { return low + int(dice() % uint32_t(high - low + 1)); };
            uint32_t& position = ref<uint32_t>(g_stream);
            for (int rating = 0; rating <= 100; ++rating) a << guest::call(0x50fbe0, {uint32_t(rating)});
            for (int i = 0; i < kCompanies; ++i) {
                Company* const own = sim::game().company_or_none(i);
                if (!own || !sim::game().player(own->player())) continue;
                for (int n = 0; n < 60; ++n) {
                    const addr made = guest::call(0x54e221, {AdCampaign::kBytes});
                    a << thiscall(0x50f630, made);
                    AdCampaign& ad = ref<AdCampaign>(made);
                    thiscall(0x50fb40, made, {uint32_t(roll(1, 3))});
                    if (own->restaurants().count) ad.restaurant() = roll(0, own->restaurants().count - 1);
                    ad.slogan() = roll(0, 12);
                    ad.praises() = roll(0, 15);
                    if (const int other = roll(0, kCompanies - 1); sim::game().company_or_none(other)) ad.against() = other;
                    if (roll(0, 1)) ad.daily_cost() = roll(0, 20'000);
                    for (int group = 0; group < kGuestGroups; ++group) a << thiscall(0x50f870, made, {uint32_t(i), uint32_t(group)});
                    a << thiscall(0x50f840, made, {uint32_t(i)}) << thiscall(0x50f7f0, made, {uint32_t(roll(0, 1) ? -1 : roll(0, 9000))}) << thiscall(0x50fba0, made, {uint32_t(i)});
                    thiscall(0x50fb70, made, {uint32_t(roll(0, 2)), uint32_t(i)});
                    position = 0;
                    thiscall(0x50f6b0, made, {kStream});
                    a << written();
                    position = 0;
                    const addr loaded = thiscall(0x50f690, guest::call(0x54e221, {AdCampaign::kBytes}), {kStream});
                    a << position;
                    if (n % 2) thiscall(0x50f670, loaded, {1});
                }
            }
            return a.value;
        });
        EXPECT_TRUE(c) << c;
    });
}
INSTANTIATE_TEST_SUITE_P(Saves, PlayersCompare, testing::Values("third-quarter.piz", "campaign-london.piz", "one-restaurant.piz", "autosave-1.piz"),
    [](const auto& p) { std::string s = p.param; std::erase_if(s, [](char c) { return !std::isalnum(uint8_t(c)); }); return s; });
