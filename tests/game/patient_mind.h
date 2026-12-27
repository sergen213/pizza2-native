#pragma once
// The client for language models in a game that does not run in real time.
#include <algorithm>
#include <atomic>
#include <functional>
#include <map>
#include <mutex>
#include <vector>
#include "live_game.h"
#include "llm/llm_mind.h"
#include "sim/rival_mind.h"

namespace pc2::live {
// The computer players wait for the model here, so that the game goes the same way on a slow computer.
class Patient final : public sim::RivalMind {
public:
    std::function<void(int32_t, const sim::MoveResult&)> on_result; // on the thread of the computer players; set it before the game begins
    llm::LlmMind mind;
    std::atomic<bool> waits{true};
    std::atomic<int> forgets{0};
    std::atomic<bool> settled{true};            // false while another game is being remembered
    std::atomic<int> open_moves{0};             // taken, but not done
    std::chrono::seconds patience{10};
    std::mutex lock;
    std::map<int32_t, std::vector<sim::MoveResult>> results;

    Patient(llm::Config c, llm::LlmMind::Say say) : mind(std::move(c), std::move(say)) {}
    using State = sim::RivalMind::State;
    State state(int32_t player) override {
        settled = true;
        if (const std::function<void()>* const w = work_.exchange(nullptr)) { (*w)(); done_ = true; }
        State s;
        for (const auto end = live::clock::now() + patience; (s = mind.state(player)) == State::Thinking && waits && live::clock::now() < end;) std::this_thread::sleep_for(ms(1));
        return s;
    }
    void look(sim::MindView&& v) override { mind.look(std::move(v)); }
    sim::Move take(int32_t player) override { ++open_moves; return mind.take(player); }
    void tell(int32_t player, sim::MoveResult&& r) override {
        if (on_result) on_result(player, r);
        { const std::lock_guard l(lock); results[player].push_back(r); }
        mind.tell(player, std::move(r));
        --open_moves;
    }
    void forget_everything() override { settled = false; ++forgets; mind.forget_everything(); }
    std::string memory(int32_t player) override { return mind.memory(player); }
    void remember(int32_t player, const std::string& text) override { mind.remember(player, text); }
    int count(sim::Move::Kind k, sim::MoveResult::Kind result = sim::MoveResult::Kind::Done) {
        const std::lock_guard l(lock);
        int n = 0;
        for (const auto& [player, all] : results) n += int(std::ranges::count_if(all, [&](const sim::MoveResult& r) { return r.move.kind == k && r.kind == result; }));
        return n;
    }
    // On the thread of the computer players.
    bool run(const std::function<void()>& work) {
        done_ = false;
        work_ = &work;
        return Game::wait([&] { return done_.load(); }, 60'000);
    }
private:
    std::atomic<const std::function<void()>*> work_{nullptr};
    std::atomic<bool> done_{false};
};
} // namespace pc2::live
