#include "llm/check.h"
#include <algorithm>
#include <format>
#include <iostream>
#include "llm/program.h"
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

Check check(const Config& wanted, const std::atomic<bool>& cancelled) {
    Check c;
    Config config = wanted;
    const auto ask = [&](Partner& partner) {
        Talk talk;
        const auto began = std::chrono::steady_clock::now();
        Answer a = partner.ask(small_company(), {}, {}, talk, cancelled);
        c.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
        c.trouble = a.trouble; c.error = std::move(a.error);
        c.read = a.usage.fresh + a.usage.cached; c.written = a.usage.written;
        for (const auto& m : a.decision.moves) c.moves += (c.moves.empty() ? "" : ", ") + m.text;
        return a.decision.as_text;
    };
    if (config.kind != Who::Server) {
        config.once = true;                     // no session is left behind
        Program program(config);
        c.program = program.path().string(); c.keys = program.warnings();
        c.context = Program(wanted).context();
        const Answer a = program.ready(cancelled);
        c.trouble = a.trouble; c.error = a.error;
        if (c.trouble != Trouble::None) return c;
        ask(program);
        c.model = program.model(); c.way = Check::Way::Json;
        return c;
    }
    Server server(config);
    const Reply r = server.models(c.models, cancelled);
    c.trouble = r.trouble; c.error = r.error; c.ways_to_think = server.ways_to_think();
    // A server without a list is fine when the model is known.
    if (c.trouble != Trouble::None && (config.model.empty() || (c.trouble != Trouble::Refused && c.trouble != Trouble::Server))) return c;
    const bool as_text = ask(server);
    c.model = server.model();
    c.context = server.context(); c.context_known = server.reported() > 0;
    c.way = server.mode() != Mode::Tools ? Check::Way::Json : as_text ? Check::Way::CallsInText : Check::Way::Tools;
    return c;
}

int print_check(const Config& config) {
    if (config.kind == Who::Server) std::cout << "server   " << (config.address.empty() ? "(no usable address)" : config.address) << std::endl;
    else std::cout << "program  " << name_of(config.kind) << std::endl;
    const std::atomic<bool> never = false;
    const Check c = check(config, never);
    if (!c.program.empty()) std::cout << "found    " << c.program << "\n";
    for (const auto& k : c.keys) std::cout << "WARNING  " << k << " is set: the program may bill this key and not your plan\n";
    for (size_t i = 0; i < c.models.size(); ++i) std::cout << (i ? "         " : "models   ") << one_line(c.models[i], 100) << "\n";
    if (!c.model.empty()) std::cout << "asked    " << one_line(c.model, 100) << "\n";
    if (!c.ways_to_think.empty()) {
        std::cout << "thinking";
        for (const auto& w : c.ways_to_think) std::cout << ' ' << one_line(w, 20);
        std::cout << (config.thinking.empty() ? "" : "; asked for " + config.thinking) << "\n";
    }
    if (c.context) std::cout << "context  " << c.context << " tokens for one conversation" << (config.context ? ", as you wish" : "") << "\n";
    if (c.context && config.kind == Who::Server && !c.context_known) std::cout << "         The server does not say how much it can read. If it can read more, enter it as context (--llm-context).\n";
    if (c.written) std::cout << "tokens   " << c.read << " read, " << c.written << " written\n";
    if (c.trouble == Trouble::None) {
        static constexpr const char* kWays[] = {"tool calls", "tool calls written as text", "a JSON answer, because it has no tool calls"};
        const char* const way = config.kind == Who::Server ? kWays[int(c.way)] : "a JSON answer";
        std::cout << std::format("moves    {}\nway      {}\ntime     {:.1f} s\nThe model can play.\n", c.moves, way, c.seconds);
        return 0;
    }
    const auto [headline, advice] = [&] -> std::pair<const char*, const char*> {
        switch (c.trouble) {
        case Trouble::None: break;
        case Trouble::Address: return {"The address cannot be used", ""};
        case Trouble::Connection: return {"Nobody answers at this address", ""};
        case Trouble::Certificate: return {"The certificate of the server was refused", "https:// needs a certificate that this computer trusts. In your own network you can use http:// instead."};
        case Trouble::Encryption: return {"No encrypted connection to the server", "The server may have no https://. In your own network you can use http:// instead."};
        case Trouble::Timeout: return {"The server did not answer in time", ""};
        case Trouble::Key: return {"The key is missing or wrong", "Enter the key of the server in the launcher, or set PC2_LLM_KEY."};
        case Trouble::Refused: return {"The server refused the request", ""};
        case Trouble::Server: return {"The server reports an error of its own", ""};
        case Trouble::NoModel: return {"The server has no model", ""};
        case Trouble::Unusable: return {"The answer cannot be used", ""};
        case Trouble::Program: return {"The program cannot be used", ""};
        case Trouble::Login: return {"You have to log in, in the program itself", login_command(config.kind)};
        case Trouble::Limit: return {"The limit of your plan is reached", ""};
        case Trouble::Cancelled: return {"Cancelled", ""};
        }
        return {"", ""};
    }();
    std::cout << headline << ": " << c.error << "\n" << advice << (*advice ? "\n" : "");
    return 1;
}
} // namespace pc2::llm
