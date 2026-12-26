#include "llm/check.h"
#include <algorithm>
#include <format>
#include <iostream>
#include "llm/server.h"

namespace pc2::llm {
namespace {
sim::MindView small_company() {
    sim::MindView v;
    v.player = 1; v.year = 2001; v.quarter = 2; v.hour = 9; v.days_played = 5;
    v.company = "Test Pizza"; v.name = "Tony"; v.money = 50'000; v.costs_a_day = 900; v.rank = 2;
    sim::MindView::Place p;
    p.number = 3; p.name = "Test Pizza 1"; p.city = "Berlin"; p.style = "Modern"; p.seats = 24; p.staff = 3; p.guests_yesterday = 15; p.profit_yesterday = -120; p.profit_week = -600; p.is_open = true;
    p.problems = {"too expensive"};
    v.places = {p};
    v.others = {{"Pizza Rivale", "User", true, 1, 90'000, {{7, "Rivale 1", "Berlin", "", "Modern", 0, 71}}}};
    v.possible = {sim::Move::Kind::SetPrices, sim::Move::Kind::Advertise, sim::Move::Kind::Wait};
    return v;
}
} // namespace

Check check(const Config& config, const std::atomic<bool>& cancelled) {
    Check c;
    Server server(config);
    const Reply r = server.models(c.models, cancelled);
    c.trouble = r.trouble; c.error = r.error; c.ways_to_think = server.ways_to_think();
    // A server without a list is fine when the model is known.
    if (c.trouble != Trouble::None && (config.model.empty() || c.trouble != Trouble::Refused || r.status == 401 || r.status == 403)) return c;
    const auto began = std::chrono::steady_clock::now();
    Answer a = server.ask(small_company(), {}, {}, cancelled);
    c.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
    c.trouble = a.trouble; c.error = std::move(a.error); c.model = server.model();
    for (const auto& m : a.decision.moves) c.moves += (c.moves.empty() ? "" : ", ") + m.text;
    c.way = server.mode() != Mode::Tools ? Check::Way::Json : a.decision.as_text ? Check::Way::CallsInText : Check::Way::Tools;
    return c;
}

int print_check(const Config& config) {
    std::cout << "server   " << (config.address.empty() ? "(no usable address)" : config.address) << std::endl;
    const std::atomic<bool> never = false;
    const Check c = check(config, never);
    for (size_t i = 0; i < c.models.size(); ++i) std::cout << (i ? "         " : "models   ") << one_line(c.models[i], 100) << "\n";
    if (!c.model.empty()) std::cout << "asked    " << one_line(c.model, 100) << "\n";
    if (!c.ways_to_think.empty()) {
        std::cout << "thinking";
        for (const auto& w : c.ways_to_think) std::cout << ' ' << one_line(w, 20);
        std::cout << (config.thinking.empty() ? "" : "; asked for " + config.thinking) << "\n";
    }
    if (c.trouble == Trouble::None) {
        static constexpr const char* kWays[] = {"tool calls", "tool calls written as text", "a JSON answer, because it has no tool calls"};
        std::cout << std::format("moves    {}\nway      {}\ntime     {:.1f} s\nThe model can play.\n", c.moves, kWays[int(c.way)], c.seconds);
        return 0;
    }
    static constexpr const char* kTroubles[] = {"", "The address cannot be used", "No connection to the server", "The server did not answer in time", "The server refused the request", "The server has no model", "The answer cannot be used", "Cancelled"};
    std::cout << kTroubles[int(c.trouble)] << ": " << c.error << "\n";
    return 1;
}
} // namespace pc2::llm
