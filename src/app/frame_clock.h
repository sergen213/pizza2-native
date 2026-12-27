#pragma once
// When the window shows a picture, and when the game draws its town. Pictures are shown in turns, one for every refresh of the screen. The game is
// asked for a town so long before its turn as it takes until one is ready, so each is seen equally long and none is older than necessary.
// The clock has no source of time of its own and waits for nothing: whoever uses it says how late it is.
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace pc2::app {
class FrameClock {
public:
    using Time = std::chrono::steady_clock::time_point;
    using Duration = std::chrono::nanoseconds;
    static constexpr double kUsualRate = 60;            // of a screen that reports none

    explicit FrameClock(double hz = kUsualRate) { set_rate(hz); }
    void set_rate(double hz);                           // of the screen, or a limit; 0 = unknown. What was learned with another rate is forgotten
    Duration period() const { return period_; }

    Time next_turn() const { return next_; }
    void turn(Time now);                                // it has come
    void presented(Time done, Duration waited);         // waited: for the screen, until then
    // The game may have begun to draw a town before this if it is shown at the next turn. A younger one is for a later turn, even when it is ready.
    Time newest_to_show() const { return next_ - lead_ + period_ / 2; }

    bool town_lives(Time now) const { return last_town_ != Time{} && now - last_town_ < kPatience; } // the game draws one again and again
    void rest() { last_town_ = {}; }                    // the window is not seen
    Time next_question() const { return goal_ - lead_; } // while the town lives
    bool ask(Time now);                                 // the time for it has come. false: do not, the game has too much to do
    void town_arrived(Time began, Time ready);          // when the game began to draw it, and when it could be shown
    void town_took(Duration);                           // the game's thread to draw the last one

    int turns_for_a_town() const { return every_; }     // a new one comes with every turn, every second one, ...
    // Towns come with every second or third turn, and soon enough: what is new in the windows waits for them, so that the pictures stay even. Not when
    // the next one is late, for then a page may have opened that has none.
    bool windows_wait(Time now) const { return every_ > 1 && every_ * period_ <= kShortWait && last_town_ != Time{} && now - last_town_ < (every_ + 1) * period_; }
    Duration lead() const { return lead_; }             // from the question to the turn

private:
    static constexpr Duration kPatience = std::chrono::milliseconds(250);
    static constexpr Duration kSlowest = std::chrono::milliseconds(83); // the original's period; the game is not asked less often
    static constexpr Duration kShortWait = std::chrono::milliseconds(35);
    static constexpr Duration kMargin = std::chrono::milliseconds(1);   // for giving a new picture to the card before its turn
    // Part of the time between two towns that drawing one may take: when the time is chosen, and until another one is chosen.
    static constexpr double kGoodWork = 0.55, kMostWork = 0.65;
    static constexpr int kMostUnanswered = 3, kMostOverloads = 4;
    static constexpr size_t kRemembered = 64, kFewest = 8, kRecent = 32, kOutliers = 3; // so many of the remembered ones may come late
    static constexpr Duration kCalm = std::chrono::milliseconds(500), kFirstTrial = std::chrono::seconds(2), kLastTrial = std::chrono::seconds(64);

    template <class T> struct Last {                    // the newest values
        std::array<T, kRemembered> values{};
        size_t count = 0;
        void add(T v) { values[count++ % kRemembered] = v; }
        size_t size() const { return count < kRemembered ? count : kRemembered; }
        T back(size_t i) const { return values[(count - 1 - i) % kRemembered]; } // 0 = the newest
    };
    explicit FrameClock(Duration period) : period_(period) {}
    void move_turns(Duration);
    void choose_turns(Time now);
    void choose_lead(Time now);
    void set_turns(int, Time now);

    Duration period_{};
    Time next_{}, goal_{};                              // goal: the turn that the next question is for
    int every_ = 1;
    Duration lead_{};
    Time last_town_{};
    Last<Time> asked_;
    Last<Duration> work_, ways_;                        // of a town: drawing it; from the question until it could be shown
    int unanswered_ = 0;                                // questions without a town since
    bool refused_ = false;                              // a question was not asked because of that, since the last town
    int overloads_ = 0;                                 // towns before which that happened, since the game had answered all questions
    bool others_need_time_ = false;                     // drawing is fast enough, but what other threads do with a town is not
    std::optional<Time> calm_since_, early_since_;      // towns could come more often, or be asked for later, since then
    Duration trial_ = kFirstTrial;                      // so long it must be calm before they come more often than is surely good
    Time more_often_since_{};
};
} // namespace pc2::app
