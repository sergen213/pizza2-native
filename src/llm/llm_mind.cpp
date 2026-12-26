#include "llm/llm_mind.h"
#include <algorithm>
#include <cstdio>
#include <format>
#include <sstream>
#include "core/log.h"
#include "llm/server.h"

namespace pc2::llm {
using sim::MindView;
using sim::Move;
using sim::MoveResult;
namespace {
constexpr int kPatience = 2;                    // so often the same move may fail
constexpr size_t kRemembered = 10, kLongestResult = 300;
}

struct LlmMind::Outcome {
    Answer answer;
    double seconds = 0;
    bool asked = false;                         // false: no request was allowed any more
};

LlmMind::LlmMind(Config config, Say say) : config_(std::move(config)), say_(std::move(say)) {
    if (!config_.log.empty()) {
        std::error_code ec;
        std::filesystem::create_directories(config_.log.parent_path(), ec);
        std::filesystem::rename(config_.log, config_.log.string() + ".1", ec);
    }
    for (int i = 0; i < std::max(1, config_.parallel); ++i) threads_.emplace_back([this] { work(); });
}
void LlmMind::stop() {
    {
        const std::lock_guard lock(mutex_);
        stopping_ = true;
        for (auto& job : running_) job->cancelled = true;
    }
    wake_.notify_all();
    for (auto& t : threads_) t.join();
    threads_.clear();
}

// ---- the game's side ----
sim::RivalMind::State LlmMind::state(int32_t player) {
    if (player < 0 || player >= MindView::kPlayers || (!config_.players.empty() && std::ranges::find(config_.players, player) == config_.players.end())) return State::Absent;
    const std::lock_guard lock(mutex_);
    const Rival& r = rivals_[size_t(player)];
    if (stopping_) return State::Absent;
    if (!r.moves.empty()) return State::HasMove;
    if (r.thinking) return State::Thinking;
    const auto now = clock::now();
    if (used_up() || now < server_.until || now < r.failures.until) return State::Absent;
    return now < r.next_look ? State::Thinking : State::WantsView;
}
void LlmMind::look(MindView&& view) {
    {
        const std::lock_guard lock(mutex_);
        Rival& r = rivals_[size_t(view.player)];
        if (const int a_day = config_.requests_a_day) {
            if (r.day != view.days_played) { r.day = view.days_played; r.turn = 0; }
            r.turn = std::max(r.turn, view.hour * a_day / 24);
            if (r.turn * 24 >= (view.hour + 1) * a_day) { r.next_look = clock::now() + config_.glance; return; }
            ++r.turn;
        }
        r.when = std::format("day {}, {}h", view.days_played + 1, view.hour);
        r.thinking = true;
        waiting_.push_back(std::make_shared<Job>(std::move(view)));
    }
    wake_.notify_all();
}
Move LlmMind::take(int32_t player) {
    const std::lock_guard lock(mutex_);
    Rival& r = rivals_[size_t(player)];
    Next next = std::move(r.moves.front());
    r.moves.pop_front();
    r.taken = std::move(next.text);
    return next.move;
}
void LlmMind::tell(int32_t player, MoveResult&& result) {
    const std::lock_guard lock(mutex_);
    Rival& r = rivals_[size_t(player)];
    if (result.move.kind == Move::Kind::Wait && result.kind == MoveResult::Kind::Done) return; // says nothing
    static constexpr const char* kWords[] = {"done", "failed", "impossible"};
    const std::string reason = one_line(result.reason, 120);
    r.memory.push_back(std::format("{}: {}: {}{}{}", r.when, r.taken, kWords[int(result.kind)], reason.empty() ? "" : ", ", reason));
    if (r.memory.size() > kRemembered) r.memory.pop_front();
    if (result.kind == MoveResult::Kind::Done) r.refused.clear();
    else ++r.refused[r.taken];
}
void LlmMind::forget_everything() {
    {
        const std::lock_guard lock(mutex_);
        for (auto& job : running_) job->cancelled = true;
        waiting_.clear();
        rivals_ = {};
    }
    wake_.notify_all();
}

// Lines: "day 7 3", "note ...", "move ...".
std::string LlmMind::memory(int32_t player) {
    const std::lock_guard lock(mutex_);
    const Rival& r = rivals_[size_t(player)];
    std::string out;
    if (r.day >= 0) out += std::format("day {} {}\n", r.day, r.turn);
    if (!r.note.empty()) out += "note " + r.note + "\n";
    for (const auto& m : r.memory) out += "move " + m + "\n";
    return out;
}
void LlmMind::remember(int32_t player, const std::string& text) {
    const std::lock_guard lock(mutex_);
    Rival& r = rivals_[size_t(player)];
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        if (line.starts_with("note ")) r.note = one_line(line.substr(5), kLongestNote);
        else if (line.starts_with("move ") && r.memory.size() < kRemembered) r.memory.push_back(one_line(line.substr(5), kLongestResult));
        else if (int day, turn; std::sscanf(line.c_str(), "day %d %d", &day, &turn) == 2) { r.day = day; r.turn = std::max(turn, 0); }
    }
}

// ---- the threads ----
// Waits until the least time between two requests is over. False when there must not be another one.
bool LlmMind::may_ask(const Job& job, std::unique_lock<std::mutex>& lock) {
    while (!job.cancelled && clock::now() < next_request_) wake_.wait_until(lock, next_request_);
    if (job.cancelled || used_up()) return false;
    next_request_ = clock::now() + config_.pause;
    ++requests_;
    return true;
}
LlmMind::Outcome LlmMind::think(Server& server, Job& job, std::unique_lock<std::mutex>& lock) {
    Outcome out;
    for (int attempt = 0; attempt < 2; ++attempt) { // an answer that cannot be used gets one more chance
        if (!may_ask(job, lock)) return out;
        Rival& r = rivals_[size_t(job.view.player)];
        if (attempt && config_.requests_a_day && r.turn++ >= config_.requests_a_day) return out;
        const Memory memory{r.memory, r.note};
        const auto refused = r.refused;
        out.asked = true;
        job.began = clock::now();
        lock.unlock();
        out.answer = server.ask(job.view, memory, out.answer.error, job.cancelled);
        lock.lock();
        out.seconds = std::chrono::duration<double>(clock::now() - job.began).count();
        auto& [trouble, error, decision] = out.answer;
        if (trouble == Trouble::None && std::ranges::all_of(decision.moves, [&](const Planned& p) { const auto r = refused.find(p.text); return r != refused.end() && r->second >= kPatience; })) {
            trouble = Trouble::Unusable;
            error = "You have tried exactly this several times and it did not work. Choose something else.";
        }
        if (trouble != Trouble::Unusable) break;
        log::info(log::Cat::Simulation, "language model: unusable answer: {}", error);
    }
    return out;
}
void LlmMind::fail(Failures& f) {
    f.until = clock::now() + std::min(config_.longest_rest, config_.rest * (1 << std::min(f.count, 10)));
    ++f.count;
}
void LlmMind::work() {
    Server server(config_);
    std::unique_lock lock(mutex_);
    for (;;) {
        wake_.wait(lock, [&] { return stopping_ || !waiting_.empty(); });
        if (stopping_) return;
        const auto job = std::move(waiting_.front());
        waiting_.pop_front();
        running_.push_back(job);
        Outcome out = think(server, *job, lock);
        std::erase(running_, job);
        if (job->cancelled) continue;           // his player may be somebody else by now

        Rival& r = rivals_[size_t(job->view.player)];
        r.thinking = false;
        if (!out.asked) continue;
        auto& [trouble, error, decision] = out.answer;
        last_.answers = trouble == Trouble::None;
        last_.seconds = out.seconds;
        last_.player = job->view.name;
        last_.error = error;
        if (trouble == Trouble::None) {
            r.failures = server_ = {};
            last_.last_move.clear();
            for (auto& [move, text] : decision.moves) {
                last_.last_move += (last_.last_move.empty() ? "" : ", ") + text;
                r.moves.push_back({move, std::move(text)});
            }
            if (!decision.note.empty()) r.note = std::move(decision.note);
            if (!decision.error.empty()) r.memory.push_back(std::format("{}: not possible: {}", r.when, one_line(decision.error, 200)));
            if (say_ && !decision.say.empty()) {
                lock.unlock();
                say_(job->view.name, decision.say);
                lock.lock();
            }
            continue;
        }
        log::warn(log::Cat::Simulation, "language model: {}", error);
        if (trouble == Trouble::Unusable) { server_ = {}; fail(r.failures); continue; }
        // The others would only wait for the same failure.
        fail(server_);
        for (const auto& w : waiting_) rivals_[size_t(w->view.player)].thinking = false;
        waiting_.clear();
    }
}

Status LlmMind::status() const {
    const std::lock_guard lock(mutex_);
    Status s = last_;
    const auto now = clock::now();
    s.requests = requests_;
    if (!running_.empty()) {
        const Job& job = *running_.front();
        s.thinking = true;
        s.player = job.view.name;
        s.seconds = job.began == clock::time_point{} ? 0 : std::chrono::duration<double>(now - job.began).count();
    }
    auto until = server_.until;
    if (!s.answers) for (const auto& r : rivals_) until = std::max(until, r.failures.until);
    if (until > now) s.rest = int(std::chrono::ceil<std::chrono::seconds>(until - now).count());
    return s;
}

std::unique_ptr<LlmMind> make_mind(const Settings& settings, const Paths& paths, LlmMind::Say say) {
    if (!settings.llm) return nullptr;
    Config c = config_from(settings, paths);
    if (c.address.empty()) { log::warn(log::Cat::App, "language model: the address is missing or cannot be used; the game plays all computer players"); return nullptr; }
    return std::make_unique<LlmMind>(std::move(c), std::move(say));
}
} // namespace pc2::llm
