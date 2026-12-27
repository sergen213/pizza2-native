#include "app/frame_clock.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <numeric>
#include <utility>

namespace pc2::app {
void FrameClock::set_rate(double hz) {
    constexpr double kLeast = 1, kMost = 1000;
    if (!(hz > 0)) hz = kUsualRate;
    const Duration period(std::llround(1e9 / std::clamp(hz, kLeast, kMost)));
    if (period == period_) return;
    const Time town = last_town_, next = next_;
    *this = FrameClock(period);
    last_town_ = town;
    next_ = goal_ = next;
}

// ---- turns -------------------------------------------------------------------------------------------------------------
void FrameClock::turn(Time now) {
    const Duration late = now - next_;
    if (late >= 2 * period_) {                          // nothing was shown for a while
        next_ = goal_ = now + period_;
        return;
    }
    next_ += period_;
    if (late > period_ / 2) move_turns(period_);        // two pictures shortly after each other would be worse than one that is seen longer
}
void FrameClock::presented(Time done, Duration waited) {
    // Some waiting is usual: until the screen has the picture before, or until the card has drawn this one. When it becomes nearly a whole turn, the
    // screen is a little slower than this clock, or the pictures come just too late for it. It has just taken one: the next turn is best a period later.
    if (waited <= period_ * 3 / 4) return;
    if (const Time next = done + period_; next > next_) move_turns(next - next_);
}
void FrameClock::move_turns(Duration by) {
    next_ += by;
    goal_ += by;
}

// ---- towns -------------------------------------------------------------------------------------------------------------
bool FrameClock::ask(Time now) {
    // The first turn that a town drawn now can be ready for.
    if (const Duration behind = now + lead_ - goal_; behind > period_ / 2) goal_ += (behind + period_ / 2) / period_ * period_;
    goal_ += every_ * period_;
    if (unanswered_ >= kMostUnanswered) {
        refused_ = true;
        return false;
    }
    ++unanswered_;
    asked_.add(now);
    return true;
}
void FrameClock::town_arrived(Time began, Time ready) {
    if (!town_lives(ready)) {
        goal_ = next_;
        refused_ = false;                               // there was no town to draw, on a page for example
        overloads_ = 0;
    }
    last_town_ = ready;
    // It answers the last question before it. The game also draws one unasked, for example the first.
    unanswered_ = 0;
    while (size_t(unanswered_) < asked_.size() && asked_.back(size_t(unanswered_)) > began) ++unanswered_;
    const Time question = size_t(unanswered_) < asked_.size() ? asked_.back(size_t(unanswered_)) : began;
    ways_.add(ready - (began - question < period_ * every_ ? question : began));
    // A single long pause is no overload: after it the game catches up.
    overloads_ += std::exchange(refused_, false);
    if (!unanswered_) overloads_ = 0;
    if (overloads_ >= kMostOverloads) {
        others_need_time_ = true;
        set_turns(every_ + 1, ready);
    }
    choose_lead(ready);
}
void FrameClock::choose_lead(Time now) {
    if (ways_.size() < kFewest) return;
    std::array<Duration, kRemembered> sorted = ways_.values;
    const auto end = sorted.begin() + long(ways_.size()), late = sorted.begin() + long(kOutliers);
    std::nth_element(sorted.begin(), late, end, std::greater<>());
    const Duration wanted = std::min(*late + kMargin, kSlowest);
    // Later at once, earlier only when it stays so. A small gain is not worth the uneven step.
    if (wanted > lead_) { lead_ = wanted; early_since_.reset(); }
    else if (lead_ - wanted < kMargin / 2) early_since_.reset();
    else if (!early_since_) early_since_ = now;
    else if (now - *early_since_ >= kFirstTrial) { lead_ = wanted; early_since_.reset(); }
}
void FrameClock::town_took(Duration work) {
    work_.add(work);
    choose_turns(last_town_);
}
void FrameClock::choose_turns(Time now) {
    if (work_.size() < kFewest) return;
    const size_t n = std::min(work_.size(), kRecent);
    Duration sum{};
    for (size_t i = 0; i < n; ++i) sum += work_.back(i);
    const double work = double(sum.count()) / double(n) / double(period_.count());  // in turns
    const int good = others_need_time_ ? every_ : std::max(int(std::ceil(work / kGoodWork)), 1);
    if (work > kMostWork * every_) {
        others_need_time_ = false;
        set_turns(int(std::ceil(work / kGoodWork)), now);
        return;
    }
    if (every_ == 1 || work > kMostWork * (every_ - 1)) { calm_since_.reset(); return; }
    if (!calm_since_) calm_since_ = now;
    // The same work often takes less time when there is less of a pause before it, so a little too much is tried as well.
    if (now - *calm_since_ < (good < every_ ? kCalm : trial_)) return;
    set_turns(std::min(good, every_ - 1), now);
    more_often_since_ = now;
}
void FrameClock::set_turns(int every, Time now) {
    const int most = std::max(int(kSlowest / period_), 1);
    every = std::clamp(every, 1, most);
    // What went well for some seconds only is tried again later and later, or the rate would change all the time.
    if (every > every_ && more_often_since_ != Time{}) trial_ = now - more_often_since_ < trial_ * 8 ? std::min(trial_ * 2, kLastTrial) : kFirstTrial;
    every_ = every;
    overloads_ = 0;
    calm_since_.reset();
}
} // namespace pc2::app
