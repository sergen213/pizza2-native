// The clock for pictures, with a time that the test sets: a window, a game that needs some time for a town, and nothing real.
#include <gtest/gtest.h>
#include <deque>
#include <functional>
#include <vector>
#include "app/frame_clock.h"

using namespace pc2::app;
using namespace std::chrono_literals;
namespace {
using Time = FrameClock::Time;
using Duration = FrameClock::Duration;
double ms(Duration d) { return std::chrono::duration<double, std::milli>(d).count(); }
Duration of(double milliseconds) { return Duration(int64_t(milliseconds * 1e6)); }

// What Display and the game do together, on one line of time.
struct Window {
    struct Town { Time began, ready; };
    FrameClock clock;
    Time now = Time{} + 1h;
    std::function<double(int)> work = [](int) { return 3.0; }, rest = [](int) { return 1.5; }; // ms for the n-th town: drawing it, and what follows
    Time game_is_free{}, others_are_free{};
    std::deque<Town> comes, waits;
    std::vector<Town> shown;
    std::vector<Time> presents;
    int asked = 0;

    explicit Window(double hz) : clock(hz) {}
    void draw_town() {
        const Time began = std::max(now, game_is_free);
        game_is_free = began + of(work(asked));
        others_are_free = std::max(others_are_free, game_is_free) + of(rest(asked++));
        comes.push_back({began, others_are_free});
    }
    // The game draws the first ones unasked.
    void run(Duration time) {
        const Time end = now + time;
        while (now < end) {
            Time next = end;
            if (!comes.empty()) next = std::min(next, comes.front().ready);
            if (clock.town_lives(now)) next = std::min({next, clock.next_question(), clock.next_turn()});
            now = std::max(now, next);
            while (!comes.empty() && comes.front().ready <= now) {
                const Town t = comes.front();
                comes.pop_front();
                waits.push_back(t);
                clock.town_arrived(t.began, t.ready);
                clock.town_took(of(work(0)));
            }
            if (!clock.town_lives(now)) continue;
            if (now >= clock.next_question() && clock.ask(now)) draw_town();
            if (now < clock.next_turn()) continue;
            const Time newest = clock.newest_to_show();
            clock.turn(now);
            if (waits.empty() || waits.front().began > newest) continue;
            for (; !waits.empty() && waits.front().began <= newest; waits.pop_front()) if (shown.empty() || shown.back().began != waits.front().began) shown.push_back(waits.front());
            presents.push_back(now);
        }
    }
    void begin() { draw_town(); }
    void forget() { shown.clear(); presents.clear(); }
    std::vector<double> gaps() const {
        std::vector<double> out;
        for (size_t i = 1; i < presents.size(); ++i) out.push_back(ms(presents[i] - presents[i - 1]));
        return out;
    }
};
int uneven(const Window& w, double expected) {
    int n = 0;
    for (const double gap : w.gaps()) n += std::abs(gap - expected) > 0.5;
    return n;
}
} // namespace

TEST(FrameClock, ShowsATownWithEveryRefreshAtTheUsualRates) {
    for (const double hz : {60.0, 75.0, 120.0, 144.0, 164.96, 200.0}) {
        SCOPED_TRACE(hz);
        Window w(hz);
        w.work = [](int) { return 2.5; };
        w.begin();
        w.run(2s);
        w.forget();
        w.run(4s);
        EXPECT_NEAR(double(w.presents.size()), 4 * hz, 3);
        EXPECT_EQ(uneven(w, 1000 / hz), 0);
        EXPECT_EQ(w.clock.turns_for_a_town(), 1);
    }
}
TEST(FrameClock, AScreenThatReportsNoRateHasSixtyHertz) {
    for (const double hz : {0.0, -1.0}) EXPECT_NEAR(ms(FrameClock(hz).period()), 1000 / 60.0, 1e-3);
}
TEST(FrameClock, TimesThatVaryAreNotSeen) {
    Window w(165);
    w.work = [](int i) { return 2 + i * 7 % 5 * 0.3; };
    w.rest = [](int i) { return 1 + i * 3 % 7 * 0.4; };   // together 3 to 6.6 ms, around the 6.06 ms of a turn
    w.begin();
    w.run(3s);
    w.forget();
    w.run(5s);
    EXPECT_EQ(uneven(w, 1000 / 165.0), 0);
    for (size_t i = 1; i < w.shown.size(); ++i) EXPECT_NEAR(ms(w.shown[i].began - w.shown[i - 1].began), 1000 / 165.0, 0.7);
}
TEST(FrameClock, ATownIsAsNewAsItCanBe) {
    Window w(60);
    w.begin();
    w.run(3s);
    ASSERT_FALSE(w.presents.empty());
    EXPECT_LT(ms(w.presents.back() - w.shown.back().began), 3 + 1.5 + 1.6); // not a whole turn of 16.7 ms
}
TEST(FrameClock, SlowTownsComeWithEverySecondOrThirdRefresh) {
    for (const auto& [work, turns] : {std::pair{3.4, 1}, {5.0, 2}, {8.0, 3}, {19.8, 6}}) {
        SCOPED_TRACE(work);
        Window w(165);
        w.work = [work](int) { return work; };
        w.begin();
        w.run(8s);
        w.forget();
        w.run(3s);
        EXPECT_EQ(w.clock.turns_for_a_town(), turns);
        EXPECT_EQ(uneven(w, turns * 1000 / 165.0), 0);
    }
}
TEST(FrameClock, TownsComeMoreOftenOnlyAfterACalmTime) {
    Window w(165);
    double work = 6;
    w.work = [&](int) { return work; };
    w.begin();
    w.run(1s);
    ASSERT_EQ(w.clock.turns_for_a_town(), 2);
    work = 2;
    w.run(400ms);
    EXPECT_EQ(w.clock.turns_for_a_town(), 2);
    w.run(600ms);
    EXPECT_EQ(w.clock.turns_for_a_town(), 1);
}
TEST(FrameClock, AfterASlowViewTownsComeWithEveryRefreshAgainSoon) {
    Window w(165);
    double work = 22;
    w.work = [&](int) { return work; };
    w.begin();
    w.run(3s);
    ASSERT_GT(w.clock.turns_for_a_town(), 5);
    work = 2;
    w.run(1200ms);
    EXPECT_EQ(w.clock.turns_for_a_town(), 1);
}
TEST(FrameClock, WorkThatIsFasterWhenItIsDoneMoreOftenDoesNotStaySlow) {
    Window w(165);
    bool slow = true;
    w.work = [&](int) { return slow ? 4.5 : w.clock.turns_for_a_town() > 1 ? 3.9 : 2.5; };
    w.begin();
    w.run(1s);
    ASSERT_EQ(w.clock.turns_for_a_town(), 2);
    slow = false;
    w.run(4s);
    EXPECT_EQ(w.clock.turns_for_a_town(), 1);
}
TEST(FrameClock, WorkThatIsTooMuchIsTriedLessAndLessOften) {
    Window w(165);
    w.work = [&](int) { return w.clock.turns_for_a_town() > 1 ? 3.9 : 4.2; };
    w.begin();
    w.run(20s);
    int trials = 0;
    for (int i = 0; i < 300; ++i) {                         // 30 s
        const int before = w.clock.turns_for_a_town();
        w.run(100ms);
        trials += w.clock.turns_for_a_town() < before;
    }
    EXPECT_LE(trials, 2);
}
TEST(FrameClock, WorkThatIsTooMuchNowAndThenDoesNotChangeTheRateAllTheTime) {
    Window w(165);
    const Time start = w.now;
    w.work = [&](int) { return (w.now - start) % 10s < 500ms ? 5.0 : 3.6; };
    w.begin();
    int changes = 0;
    for (int i = 0; i < 3000; ++i) {                        // five minutes
        const int before = w.clock.turns_for_a_town();
        w.run(100ms);
        changes += w.clock.turns_for_a_town() != before;
    }
    EXPECT_GT(changes, 1);
    EXPECT_LE(changes, 20);
}
TEST(FrameClock, ALateTownMovesNoOther) {
    Window w(100);
    w.begin();
    w.run(2s);
    w.forget();
    const int slow = w.asked + 20;
    w.rest = [slow](int i) { return i == slow ? 9.0 : 1.5; };
    w.run(1s);
    EXPECT_LE(uneven(w, 10), 1);
    for (const double gap : w.gaps()) EXPECT_GT(gap, 9) << "two pictures shortly after each other";
}
TEST(FrameClock, AGameThatCannotFollowIsAskedLessOften) {
    Window w(165);
    w.rest = [](int) { return 10.0; };                  // some other thread needs longer than a turn
    w.begin();
    w.run(3s);
    EXPECT_GT(w.clock.turns_for_a_town(), 1);
    EXPECT_LE(w.comes.size(), 3u);
}
// Opening a page from the far view took a quarter of a second longer.
TEST(FrameClock, WindowsDoNotWaitForATownThatDoesNotCome) {
    Window w(165);
    w.work = [](int) { return 5.0; };
    w.begin();
    w.run(3s);
    ASSERT_EQ(w.clock.turns_for_a_town(), 2);
    for (int i = 0; i < 40; ++i) {
        EXPECT_TRUE(w.clock.windows_wait(w.now)) << "between two towns";
        w.run(1ms);
    }
    const Duration three_turns = 3 * w.clock.period();
    EXPECT_FALSE(w.clock.windows_wait(w.now + three_turns));
    EXPECT_TRUE(w.clock.town_lives(w.now + three_turns));
}
TEST(FrameClock, SinglePausesOfTheGameAreNoOverload) {
    for (const double pause : {30.0, 45.0, 80.0}) for (const bool in_drawing : {true, false}) {
        SCOPED_TRACE(testing::Message() << pause << " ms " << (in_drawing ? "in the game" : "after it"));
        Window w(165);
        const auto now_and_then = [pause](int i) { return i > 300 && i % 400 == 0 ? pause : 1.5; };
        (in_drawing ? w.work : w.rest) = now_and_then;
        w.begin();
        w.run(2s);
        for (int i = 0; i < 300; ++i) {                     // 30 s
            w.run(100ms);
            ASSERT_EQ(w.clock.turns_for_a_town(), 1) << i;
        }
    }
}
TEST(FrameClock, FivePicturesASecondAreFive) {
    Window w(5);
    w.begin();
    w.run(2s);
    w.forget();
    w.run(10s);
    EXPECT_NEAR(double(w.presents.size()), 50, 1);
}
TEST(FrameClock, APageWithoutATownDoesNotMakeTheNextOneSlower) {
    Window w(165);
    w.begin();
    w.run(1s);
    const auto questions = [&](Duration time) {         // nobody answers them
        for (const Time end = w.now + time; w.now < end && w.clock.town_lives(w.now); w.now += 1ms) if (w.now >= w.clock.next_question()) w.clock.ask(w.now);
    };
    w.comes.clear();
    questions(1s);
    EXPECT_FALSE(w.clock.town_lives(w.now));
    w.begin();
    w.run(100ms);
    EXPECT_EQ(w.clock.turns_for_a_town(), 1);
}
TEST(FrameClock, NothingIsAskedWhileTheWindowRests) {
    Window w(60);
    w.begin();
    w.run(1s);
    ASSERT_TRUE(w.clock.town_lives(w.now));
    w.clock.rest();
    EXPECT_FALSE(w.clock.town_lives(w.now));
    const int asked = w.asked;
    w.comes.clear();
    w.run(1s);
    EXPECT_EQ(w.asked, asked);
}
TEST(FrameClock, AfterAPauseTheNextPictureIsShownAtOnce) {
    FrameClock c(60);
    const Time now = Time{} + 1h;
    c.turn(now);
    EXPECT_EQ(c.next_turn(), now + c.period());
    c.turn(now + 10s);
    EXPECT_EQ(c.next_turn(), now + 10s + c.period());
}
TEST(FrameClock, ALateTurnIsNotFollowedByAnotherOneAtOnce) {
    FrameClock c(100);
    const Time now = Time{} + 1h;
    c.turn(now);
    c.turn(now + 12ms);
    EXPECT_EQ(c.next_turn(), now + 20ms) << "a little late: the next one keeps its time";
    c.turn(now + 29ms);
    EXPECT_EQ(c.next_turn(), now + 40ms) << "very late: the next one would come 1 ms later";
}
TEST(FrameClock, FollowsAScreenThatIsALittleSlower) {
    // The clock has 100 Hz, the screen 95. A present waits until the screen has shown the one before.
    FrameClock c(100);
    const Duration refresh = of(1000 / 95.0);
    Time now = Time{} + 1h, screen = now;
    std::vector<Time> done;
    for (int i = 0; i < 1000; ++i) {
        now = std::max(now, c.next_turn());
        c.turn(now);
        const Time before = now;
        while (screen < now) screen += refresh;             // too late for this one
        now = screen;
        screen += refresh;
        c.presented(now, now - before);
        EXPECT_LT(now - before, c.period()) << i;
        done.push_back(now);
    }
    EXPECT_NEAR(ms(done.back() - done.front()) / double(done.size() - 1), 1000 / 95.0, 0.05) << "refreshes were missed";
}
TEST(FrameClock, AWaitForTheCardChangesNothing) {
    FrameClock c(100);
    Time now = Time{} + 1h;
    c.turn(now);
    for (int i = 1; i < 100; ++i) {
        const Time next = c.next_turn();
        EXPECT_EQ(next, now + i * 10ms);
        c.turn(next);
        c.presented(next + 5ms, 5ms);                       // it draws so long
    }
}
TEST(FrameClock, AnotherScreenStartsAnew) {
    Window w(165);
    w.work = [](int) { return 5.0; };
    w.begin();
    w.run(2s);
    ASSERT_EQ(w.clock.turns_for_a_town(), 2);
    w.clock.set_rate(60);
    w.run(1s);
    w.forget();
    w.run(1s);
    EXPECT_EQ(w.clock.turns_for_a_town(), 1);
    EXPECT_NEAR(double(w.presents.size()), 60, 1);
    EXPECT_EQ(uneven(w, 1000 / 60.0), 0);
}
