#pragma once
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "llm/config.h"
#include "llm/talk.h"
#include "sim/rival_mind.h"

namespace pc2::llm {
struct Status {                                 // for people
    bool answers = false;                       // the last request brought moves
    bool thinking = false;
    double seconds = 0;                         // of the running request, else of the last one
    int requests = 0;
    std::string player, last_move;              // the boss who is thinking, or did last; what he decided
    std::string error;                          // of the last request
    int rest = 0;                               // seconds until the next try after a failure
};

// Language models as bosses of computer players. All requests run on threads of this object; the functions of RivalMind return at once.
class LlmMind final : public sim::RivalMind {
public:
    // A remark of a computer player to the user; without a player: something that he has to know. Called on a thread of this object.
    using Say = std::function<void(const std::string& player, const std::string& text)>;
    explicit LlmMind(Config, Say = {});
    ~LlmMind() { stop(); }

    State state(int32_t player) override;
    void look(sim::MindView&&) override;
    sim::Move take(int32_t player) override;
    void tell(int32_t player, sim::MoveResult&&) override;
    void forget_everything() override;
    std::string memory(int32_t player) override;
    void remember(int32_t player, const std::string&) override;

    void stop();                                // ends a running request and the threads; afterwards every player is Absent
    Status status() const;                      // any thread

private:
    using clock = std::chrono::steady_clock;
    struct Failures { int count = 0; clock::time_point until{}; };
    struct Next { sim::Move move; std::string text; int call; };
    struct Rival {
        bool thinking = false;
        std::deque<Next> moves;
        int taken_call = -1;
        std::string taken, when;                // the move that tell() will be about; the time of the game when it was chosen
        std::deque<std::string> memory;
        std::map<std::string, int> refused;     // moves that did not work, and how often since the last one that did
        std::string note;
        Talk talk;                              // from the beginning of the game on
        bool asked = false;                     // a request is on its way, so nobody knows what the session of a program has
        int day = -1, turn = 0;                 // the day is divided into as many turns as requests are allowed
        clock::time_point next_look{};
        Failures failures;
    };
    struct Job {
        sim::MindView view;
        clock::time_point began{};
        std::atomic<bool> cancelled = false;
    };
    struct Outcome;

    void work(bool first);
    Outcome think(class Partner&, Job&, std::unique_lock<std::mutex>&);
    bool may_ask(const Job&, std::unique_lock<std::mutex>&);
    void fail(Failures&);
    bool used_up() const { return config_.requests && requests_ >= config_.requests; }

    const Config config_;
    const Say say_;
    mutable std::mutex mutex_;                  // for everything below
    std::condition_variable wake_;
    std::array<Rival, sim::MindView::kPlayers> rivals_;
    std::deque<std::shared_ptr<Job>> waiting_;
    std::vector<std::shared_ptr<Job>> running_;
    Failures server_;                           // nobody can think while the server does not answer
    clock::time_point next_request_{};
    int requests_ = 0;
    std::atomic<bool> ending_ = false;          // as stopping_, for who does not have the lock
    bool stopping_ = false, told_user_ = false;
    Status last_;
    std::vector<std::thread> threads_;
};
// Null when the settings do not ask for it or have no usable address; then there is no thread and no connection.
std::unique_ptr<LlmMind> make_mind(const Settings&, const Paths&, LlmMind::Say);
} // namespace pc2::llm
