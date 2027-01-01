#include <gtest/gtest.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include "fake_server.h"
#include "llm/check.h"
#include "llm/llm_mind.h"
#include "tls_server.h"
#include "view.h"

using namespace pc2;
using namespace pc2::llm;
using namespace pc2::llm::test;
using namespace std::chrono_literals;
using State = sim::RivalMind::State;
using clock_type = std::chrono::steady_clock;
namespace fs = std::filesystem;

namespace {
double seconds_since(clock_type::time_point t) { return std::chrono::duration<double>(clock_type::now() - t).count(); }
size_t threads() { return size_t(std::distance(fs::directory_iterator("/proc/self/task"), {})); }

Config quick(const std::string& address) {
    Config c;
    c.address = full_address(address);
    c.model = "small-model";
    c.timeout = 10s;
    c.pause = 0ms; c.glance = 10ms;
    c.requests_a_day = 0;
    c.rest = 200ms; c.longest_rest = 10s;
    return c;
}
// Asks again and again, as the game does.
bool becomes(LlmMind& mind, State wanted, int player = 1, std::chrono::milliseconds patience = 8s) {
    const auto end = clock_type::now() + patience;
    while (mind.state(player) != wanted) {
        if (clock_type::now() > end) return false;
        std::this_thread::sleep_for(1ms);
    }
    return true;
}
MindView view_of(int player, int day = 7, int hour = 14) { auto v = view(); v.player = player; v.days_played = day; v.hour = hour; return v; }
void do_all(LlmMind& mind, int player = 1, sim::MoveResult::Kind result = sim::MoveResult::Kind::Done, const std::string& reason = {}) {
    while (mind.state(player) == State::HasMove) mind.tell(player, {mind.take(player), result, reason});
}
std::string question(const Request& r) { return json::parse(r.body)["messages"].back()["content"]; } // the newest one

struct Folder {
    fs::path path;
    Folder() { char name[] = "/tmp/pc2-llm-XXXXXX"; path = ::mkdtemp(name); }
    ~Folder() { fs::remove_all(path); }
};
} // namespace

// ---- good answers ----
TEST(Mind, MovesComeOneAfterTheOther) {
    FakeServer server(good);
    std::mutex m;
    std::string said;
    LlmMind mind(quick(server.address()), [&](const std::string& who, const std::string& text) { const std::lock_guard lock(m); said = who + ": " + text; });
    ASSERT_EQ(mind.state(1), State::WantsView);
    mind.look(view());
    ASSERT_TRUE(becomes(mind, State::HasMove));
    Move move = mind.take(1);
    EXPECT_EQ(move.kind, Move::Kind::SetPrices);
    EXPECT_EQ(move.percent, 95);
    mind.tell(1, {move, sim::MoveResult::Kind::Done, {}});
    ASSERT_EQ(mind.state(1), State::HasMove);
    move = mind.take(1);
    EXPECT_EQ(move.kind, Move::Kind::Wait);
    mind.tell(1, {move, sim::MoveResult::Kind::Impossible, "the night is over"});
    ASSERT_EQ(mind.state(1), State::WantsView);
    const Status s = mind.status();
    EXPECT_TRUE(s.answers);
    EXPECT_EQ(s.last_move, "set_prices percent=95, wait hours=3");

    mind.look(view()); // now it knows what came of them, and its own note
    ASSERT_TRUE(becomes(mind, State::HasMove));
    const auto requests = server.requests();
    ASSERT_EQ(requests.size(), 2u);
    EXPECT_FALSE(question(requests[0]).contains("Your last moves"));
    const auto told = json::parse(requests[1].body)["messages"];
    std::vector<std::string> results;
    for (const auto& m : told) if (m["role"] == "tool") results.push_back(m["content"]);
    EXPECT_EQ(results, (std::vector<std::string>{"done", "impossible, the night is over", "ok", "ok"}));
    EXPECT_EQ(requests[0].path, "/v1/chat/completions");
    EXPECT_FALSE(requests[0].headers.contains("Authorization"));
    mind.stop();
    EXPECT_EQ(said, "Tony Calzone: My oven is hotter than yours!");
}
TEST(Mind, FirstModelOfTheServerIsUsedWithoutAChoice) {
    FakeServer server(good);
    auto c = quick(server.address());
    c.model.clear();
    LlmMind mind(c);
    mind.look(view());
    ASSERT_TRUE(becomes(mind, State::HasMove));
    EXPECT_EQ(json::parse(server.requests()[0].body)["model"], "small-model");
}
TEST(Mind, CallsInTheTextWork) {
    FakeServer server(ways().at("call_in_content"));
    LlmMind mind(quick(server.address()));
    mind.look(view());
    ASSERT_TRUE(becomes(mind, State::HasMove));
    EXPECT_EQ(mind.take(1).percent, 80);
}
TEST(Mind, SlowAnswersDoNotStopTheGame) {
    FakeServer server([](const Request& r) { auto a = good(r); a.delay = 400ms; return a; });
    LlmMind mind(quick(server.address()));
    mind.look(view());
    double longest = 0;
    int asked = 0;
    for (;;) {
        const auto t = clock_type::now();
        const State s = mind.state(1);
        longest = std::max(longest, seconds_since(t));
        if (s == State::HasMove) break;
        ASSERT_EQ(s, State::Thinking);
        ++asked;
        std::this_thread::sleep_for(1ms);
    }
    EXPECT_GT(asked, 20);
    EXPECT_LT(longest, 0.1);
}

// ---- servers without tools ----
TEST(Mind, ModelWithoutToolsAnswersWithJson) {
    FakeServer server(no_tools);
    LlmMind mind(quick(server.address()));
    for (int i = 0; i < 2; ++i) {
        mind.look(view());
        ASSERT_TRUE(becomes(mind, State::HasMove));
        EXPECT_EQ(mind.take(1).percent, 90);
    }
    const auto requests = server.requests();
    ASSERT_EQ(requests.size(), 3u); // the refusal happens only once
    EXPECT_EQ(json::parse(requests[1].body)["response_format"]["type"], "json_schema");
    EXPECT_TRUE(json::parse(requests[1].body)["messages"][0]["content"].get<std::string>().contains("set_prices"));
}
TEST(Mind, ServerWithoutSchemasIsAskedForPlainJson) {
    FakeServer server([](const Request& r) -> Response {
        const json body = json::parse(r.body);
        if (body.contains("tools")) return {500, R"({"error":{"code":500,"message":"tools param requires --jinja flag"}})"};
        if (body.contains("response_format")) return {400, R"({"message":"response_format is not supported"})"};
        return {200, text(R"({"moves":[{"move":"wait","hours":5}]})")};
    });
    LlmMind mind(quick(server.address()));
    mind.look(view());
    ASSERT_TRUE(becomes(mind, State::HasMove));
    EXPECT_EQ(mind.take(1).hours, 5);
}

TEST(Mind, ThinkingIsSentOnlyWhenItIsWantedAndUnderstood) {
    FakeServer server([](const Request& r) -> Response {
        if (json::parse(r.body).value("reasoning_effort", "") == "medium") return {400, R"({"error":{"message":"reasoning_effort medium is not supported"}})"};
        return good(r);
    });
    server.models = R"({"data":[{"id":"small-model","reasoning":{"supported_efforts":["low","none"]}}]})";
    for (const auto& [thinking, sent] : {std::pair{"", std::vector<std::string>{""}}, {"low", {"low"}}, {"medium", {"medium", ""}}}) {
        const size_t before = server.count();
        auto c = quick(server.address());
        c.thinking = thinking;
        const std::atomic<bool> never = false;
        const Check r = check(c, never);
        EXPECT_EQ(r.trouble, Trouble::None) << r.error;
        EXPECT_EQ(r.ways_to_think, (std::vector<std::string>{"low", "none"}));
        std::vector<std::string> efforts;
        const auto requests = server.requests();
        for (size_t i = before; i < requests.size(); ++i) efforts.push_back(json::parse(requests[i].body).value("reasoning_effort", ""));
        EXPECT_EQ(efforts, sent);
    }
}

// ---- answers that cannot be used ----
TEST(Mind, UnusableAnswersAreAskedForOnceMoreThenTheGameTakesOver) {
    const struct { const char *way, *told; } cases[] = {{"broken_json", "not valid JSON"}, {"wrong_arguments", "percent must be a whole number"}, {"unknown_tool", "fly_to_mars"}, {"no_call", "no call in your answer"}};
    for (const auto& c : cases) {
        SCOPED_TRACE(c.way);
        FakeServer server(ways().at(c.way));
        auto config = quick(server.address());
        config.rest = 10s;
        LlmMind mind(config);
        mind.look(view());
        ASSERT_TRUE(becomes(mind, State::Absent));
        const auto requests = server.requests();
        ASSERT_EQ(requests.size(), 2u);
        EXPECT_FALSE(question(requests[0]).contains("could not be used"));
        EXPECT_TRUE(question(requests[1]).contains(c.told)) << question(requests[1]);
        EXPECT_FALSE(mind.status().answers);
        EXPECT_GT(mind.status().rest, 5);
        EXPECT_EQ(mind.state(2), State::WantsView); // only this one failed
    }
}
TEST(Mind, SecondAnswerCanBeGood) {
    std::atomic<int> n = 0;
    FakeServer server([&](const Request& r) { return n++ ? good(r) : ways().at("wrong_arguments")(r); });
    LlmMind mind(quick(server.address()));
    mind.look(view());
    ASSERT_TRUE(becomes(mind, State::HasMove));
    EXPECT_EQ(server.count(), 2u);
}
TEST(Mind, GoodMovesOfAMixedAnswerAreKept) {
    FakeServer server([](const Request&) { return Response{200, calls({call("open_restaurant", {{"site", 1}}), call("wait", {{"hours", 2}})})}; });
    LlmMind mind(quick(server.address()));
    mind.look(view());
    ASSERT_TRUE(becomes(mind, State::HasMove));
    EXPECT_EQ(mind.take(1).hours, 2);
    mind.look(view());
    ASSERT_TRUE(becomes(mind, State::HasMove));
    EXPECT_TRUE(server.requests().at(1).body.contains("there is no site 1"));
}
TEST(Mind, TheSameFailedMoveAgainAndAgainIsRefused) {
    FakeServer server([](const Request&) { return Response{200, calls({call("enlarge_restaurant", {{"restaurant", 10}})})}; });
    LlmMind mind(quick(server.address()));
    for (int i = 0; i < 2; ++i) {               // twice is allowed: "wait 2 hours" may have been the reason
        mind.look(view());
        ASSERT_TRUE(becomes(mind, State::HasMove));
        do_all(mind, 1, sim::MoveResult::Kind::Failed, "no room");
    }
    mind.look(view());
    ASSERT_TRUE(becomes(mind, State::Absent));
    const auto requests = server.requests();
    ASSERT_EQ(requests.size(), 4u);
    EXPECT_TRUE(question(requests[3]).contains("tried exactly this several times"));
}
TEST(Mind, MemoryIsKeptBesideASavedGame) {
    FakeServer server(good);
    std::string kept;
    {
        auto c = quick(server.address());
        c.requests_a_day = 12;
        LlmMind mind(c);
        mind.look(view_of(1, 7, 0));
        ASSERT_TRUE(becomes(mind, State::HasMove));
        do_all(mind);
        kept = mind.memory(1);
        EXPECT_TRUE(mind.memory(2).empty());
    }
    LlmMind mind(quick(server.address()));
    mind.forget_everything();
    mind.remember(1, kept);
    EXPECT_EQ(mind.memory(1), kept);
    mind.look(view());
    ASSERT_TRUE(becomes(mind, State::HasMove));
    EXPECT_TRUE(server.requests().at(1).body.contains("prices are low now"));
    mind.forget_everything();
    EXPECT_TRUE(mind.status().last_move.empty());
    EXPECT_TRUE(mind.status().player.empty());
    mind.remember(1, kept.substr(0, kept.find("talk "))); // without the talk, as when another model goes on
    mind.look(view());
    ASSERT_TRUE(becomes(mind, State::HasMove));
    EXPECT_TRUE(question(server.requests().at(2)).contains("Your note: prices are low now"));
    EXPECT_TRUE(question(server.requests().at(2)).contains("day 8, 0h: set_prices percent=95: done"));
    mind.remember(2, "day x\nnonsense\nnote " + std::string(5000, 'x') + "\nmove");
    EXPECT_LT(mind.memory(2).size(), 400u);
}

// ---- no answers ----
TEST(Mind, FailuresOfTheServerAreNotRepeatedAtOnce) {
    for (const char* way : {"error_500", "hangs_up", "silent"}) {
        SCOPED_TRACE(way);
        FakeServer server(ways().at(way));
        auto c = quick(server.address());
        c.timeout = 300ms; c.rest = 10s;
        LlmMind mind(c);
        for (int p : {1, 2, 3}) mind.look(view_of(p));
        ASSERT_TRUE(becomes(mind, State::Absent));
        for (int p : {1, 2, 3}) EXPECT_EQ(mind.state(p), State::Absent); // and the others do not wait for the same
        EXPECT_LE(server.count(), std::string(way) == "hangs_up" ? 2u : 1u); // curl tries a connection that was open before once more
        EXPECT_FALSE(mind.status().error.empty());
    }
}
TEST(Mind, NobodyAtTheAddress) {
    std::string address;
    { FakeServer server(good); address = server.address(); }
    LlmMind mind(quick(address));
    mind.look(view());
    ASSERT_TRUE(becomes(mind, State::Absent));
    EXPECT_FALSE(mind.status().error.empty());
}
TEST(Mind, PausesGrowAndEndWithAnAnswer) {
    std::atomic<bool> works = false;
    FakeServer server([&](const Request& r) { return works ? good(r) : Response{503, R"({"error":{"message":"Loading model"}})"}; });
    LlmMind mind(quick(server.address()));
    double pauses[3];
    for (double& p : pauses) {
        ASSERT_TRUE(becomes(mind, State::WantsView));
        mind.look(view());
        ASSERT_TRUE(becomes(mind, State::Absent));
        const auto t = clock_type::now();
        ASSERT_TRUE(becomes(mind, State::WantsView));
        p = seconds_since(t);
    }
    EXPECT_NEAR(pauses[0], 0.2, 0.15);
    EXPECT_GT(pauses[1], 0.3);
    EXPECT_GT(pauses[2], 0.7);
    EXPECT_TRUE(mind.status().error.contains("Loading model"));
    works = true;
    mind.look(view());
    ASSERT_TRUE(becomes(mind, State::HasMove));
    EXPECT_TRUE(mind.status().error.empty());
    works = false;
    do_all(mind);
    mind.look(view());
    ASSERT_TRUE(becomes(mind, State::Absent));
    const auto t = clock_type::now();
    ASSERT_TRUE(becomes(mind, State::WantsView));
    EXPECT_LT(seconds_since(t), 0.4); // short again
}
TEST(Mind, EndlessAnswersEnd) {
    FakeServer server([](const Request&) { return Response{200, std::string(6 << 20, ' ')}; });
    LlmMind mind(quick(server.address()));
    mind.look(view());
    ASSERT_TRUE(becomes(mind, State::Absent));
    EXPECT_TRUE(mind.status().error.contains("too long"));
}

// ---- several players and limits ----
TEST(Mind, PlayersWaitInTurn) {
    const auto late = [](const Request& r) { auto a = good(r); a.delay = 60ms; return a; };
    for (const int parallel : {1, 3}) {
        FakeServer server(late);
        auto c = quick(server.address());
        c.parallel = parallel;
        LlmMind mind(c);
        for (int p = 1; p <= 5; ++p) mind.look(view_of(p));
        for (int p = 1; p <= 5; ++p) EXPECT_TRUE(becomes(mind, State::HasMove, p));
        EXPECT_EQ(server.count(), 5u);
        EXPECT_LE(server.most_at_once(), parallel);
        if (parallel > 1) { EXPECT_GT(server.most_at_once(), 1); }
    }
}
TEST(Mind, OnlyChosenPlayersAreHis) {
    FakeServer server(good);
    auto c = quick(server.address());
    c.players = {2, 4};
    LlmMind mind(c);
    for (int p = -1; p < 8; ++p) EXPECT_EQ(mind.state(p), p == 2 || p == 4 ? State::WantsView : State::Absent) << p;
}
TEST(Mind, LimitOfTheSession) {
    FakeServer server(good);
    auto c = quick(server.address());
    c.requests = 2;
    LlmMind mind(c);
    for (int i = 0; i < 2; ++i) {
        ASSERT_TRUE(becomes(mind, State::WantsView));
        mind.look(view());
        ASSERT_TRUE(becomes(mind, State::HasMove));
        do_all(mind);
    }
    EXPECT_EQ(mind.state(1), State::Absent);
    mind.forget_everything();                   // another game does not give new ones
    EXPECT_EQ(mind.state(1), State::Absent);
}
TEST(Mind, LimitOfTheDayIsSpreadOverItsHours) {
    FakeServer server(good);
    for (const auto& [a_day, wanted] : {std::pair{4, 8}, {12, 24}, {30, 60}, {1, 2}}) {
        auto c = quick(server.address());
        c.requests_a_day = a_day; c.glance = 0ms;
        LlmMind mind(c);
        const size_t before = server.count();
        size_t first_half = 0;
        for (int day = 3; day < 5; ++day)
            for (int hour = 0; hour < 24; ++hour) {
                if (day == 3 && hour == 12) first_half = server.count() - before;
                for (int i = 0; i < 3; ++i) { // the game asks more often than allowed
                    ASSERT_TRUE(becomes(mind, State::WantsView));
                    const size_t now = server.count();
                    mind.look(view_of(1, day, hour));
                    if (mind.state(1) == State::Thinking || server.count() > now) { ASSERT_TRUE(becomes(mind, State::HasMove)); }
                    do_all(mind);
                }
            }
        EXPECT_EQ(server.count() - before, size_t(wanted)) << a_day;
        EXPECT_EQ(first_half, size_t((a_day + 1) / 2)) << a_day;
    }
}
TEST(Mind, LeastTimeBetweenRequests) {
    FakeServer server(good);
    auto c = quick(server.address());
    c.pause = 200ms; c.parallel = 2;
    LlmMind mind(c);
    const auto t = clock_type::now();
    for (int p = 1; p <= 4; ++p) mind.look(view_of(p));
    for (int p = 1; p <= 4; ++p) ASSERT_TRUE(becomes(mind, State::HasMove, p));
    EXPECT_GT(seconds_since(t), 0.59);
}

// ---- the end ----
TEST(Mind, StopsDuringARequest) {
    for (const char* way : {"silent", "slow"}) {
        FakeServer server(ways().at(way));
        LlmMind mind(quick(server.address()));
        mind.look(view_of(1));
        mind.look(view_of(2));
        while (!server.count()) std::this_thread::sleep_for(1ms);
        const auto t = clock_type::now();
        mind.stop();
        EXPECT_LT(seconds_since(t), 1.0);
        EXPECT_EQ(mind.state(1), State::Absent);
        mind.stop();                            // twice does no harm
    }
}
TEST(Mind, StopsWhileItWaitsForTheNextRequest) {
    FakeServer server(good);
    auto c = quick(server.address());
    c.pause = 60s;
    LlmMind mind(c);
    mind.look(view_of(1));
    mind.look(view_of(2));
    ASSERT_TRUE(becomes(mind, State::HasMove, 1));
    const auto t = clock_type::now();
    mind.stop();
    EXPECT_LT(seconds_since(t), 1.0);
}
TEST(Mind, AnotherGameForgetsEverything) {
    std::atomic<bool> hold = true;
    FakeServer server([&](const Request& r) { return hold ? ways().at("slow")(r) : good(r); });
    LlmMind mind(quick(server.address()));
    mind.look(view_of(1));
    mind.look(view_of(2));
    while (!server.count()) std::this_thread::sleep_for(1ms);
    auto t = clock_type::now();
    mind.forget_everything();
    EXPECT_LT(seconds_since(t), 0.1);
    EXPECT_FALSE(mind.status().thinking);
    hold = false;
    for (int p : {1, 2}) ASSERT_EQ(mind.state(p), State::WantsView);
    auto other = view_of(1);
    other.name = "Somebody else";
    mind.look(std::move(other));
    ASSERT_TRUE(becomes(mind, State::HasMove, 1, 2s)); // does not wait for the old answer
    EXPECT_EQ(server.count(), 2u);
    EXPECT_FALSE(question(server.requests()[1]).contains("Your last moves"));
}

// ---- off, key and log ----
TEST(Mind, NothingIsMadeWhileItIsOff) {
    std::this_thread::sleep_for(50ms);          // the system still counts threads of the last test for a moment
    const size_t before = threads();
    Settings s;
    s.llm_address = "127.0.0.1:9";
    EXPECT_FALSE(make_mind(s, {}, {}));
    s.llm = true;
    s.llm_address = "ftp://nowhere";
    EXPECT_FALSE(make_mind(s, {}, {}));
    EXPECT_EQ(threads(), before);
    s.llm_address = "127.0.0.1:9";
    const auto mind = make_mind(s, {}, {});
    ASSERT_TRUE(mind);
    EXPECT_EQ(threads(), before + 1);
}
TEST(Mind, KeyIsSentButNeverWrittenDown) {
    const Folder folder;
    FakeServer server([](const Request&) { return Response{401, R"({"error":{"message":"Incorrect API key provided: secret-123"}})"}; });
    for (const bool wanted : {false, true}) {
        auto c = quick(server.address());
        c.key = "secret-123";
        if (wanted) c.log = folder.path / "logs/llm.log";
        LlmMind mind(c);
        mind.look(view());
        ASSERT_TRUE(becomes(mind, State::Absent));
        EXPECT_FALSE(mind.status().error.contains("secret"));
        EXPECT_TRUE(server.requests().back().headers.contains("Authorization: Bearer secret-123"));
        EXPECT_EQ(fs::exists(folder.path / "logs"), wanted);
    }
    std::ifstream in(folder.path / "logs/llm.log");
    const std::string all{std::istreambuf_iterator<char>(in), {}};
    EXPECT_TRUE(all.contains("Pizza Mafiosa"));
    EXPECT_TRUE(all.contains("Incorrect API key"));
    EXPECT_FALSE(all.contains("secret"));
    EXPECT_EQ(fs::status(folder.path / "logs/llm.log").permissions(), fs::perms::owner_read | fs::perms::owner_write);
}

// ---- the test of the connection ----
TEST(Checking, ReportsModelsWayAndTime) {
    const std::atomic<bool> never = false;
    for (const auto& [way, expected] : {std::pair{"good", Check::Way::Tools}, {"call_in_content", Check::Way::CallsInText}, {"no_tools", Check::Way::Json}}) {
        FakeServer server(ways().at(way));
        auto c = quick(server.address());
        c.model.clear();
        const Check r = check(c, never);
        EXPECT_EQ(r.trouble, Trouble::None) << r.error;
        EXPECT_EQ(r.models, (std::vector<std::string>{"small-model", "big-model"}));
        EXPECT_EQ(r.model, "small-model");
        EXPECT_EQ(r.way, expected);
        EXPECT_TRUE(r.moves.contains("set_prices"));
    }
}
TEST(Checking, NamesEveryTrouble) {
    const std::atomic<bool> never = false, now = true;
    FakeServer server(ways().at("silent"));
    auto c = quick(server.address());
    c.timeout = 300ms;
    EXPECT_EQ(check(c, never).trouble, Trouble::Timeout);
    EXPECT_EQ(check(c, now).trouble, Trouble::Cancelled);
    FakeServer empty(good);
    empty.models = R"({"object":"list","data":[]})";
    c.address = full_address(empty.address());
    c.model.clear();
    EXPECT_EQ(check(c, never).trouble, Trouble::NoModel);
    empty.models_status = 404;
    EXPECT_EQ(check(c, never).trouble, Trouble::Refused);
    c.model = "known";
    EXPECT_EQ(check(c, never).trouble, Trouble::None); // no list is needed then
    for (const int status : {401, 403}) {
        empty.models_status = status;
        EXPECT_EQ(check(c, never).trouble, Trouble::Key);
    }
    FakeServer broken(ways().at("error_500"));
    c.address = full_address(broken.address());
    EXPECT_EQ(check(c, never).trouble, Trouble::Server);
    {
        const HandshakeServer own_certificate(true), plain(false);
        ASSERT_TRUE(own_certificate.ok() && plain.ok());
        c.address = full_address(own_certificate.address());
        EXPECT_EQ(check(c, never).trouble, Trouble::Certificate);
        c.address = full_address(plain.address());
        EXPECT_EQ(check(c, never).trouble, Trouble::Encryption);
    }
    {
        std::string address;
        { const FakeServer gone(good); address = gone.address(); }
        c.address = full_address(address);
        EXPECT_EQ(check(c, never).trouble, Trouble::Connection);
    }
    FakeServer page(ways().at("no_call"));
    page.models = "<html>router</html>";
    c.address = full_address(page.address());
    EXPECT_EQ(check(c, never).trouble, Trouble::Unusable);
    c.address.clear();
    EXPECT_EQ(check(c, never).trouble, Trouble::Address);
}
TEST(Checking, PrintsTheReasonAndWhatToDo) {
    const auto printed = [](const std::string& address) {
        auto c = quick(address);
        testing::internal::CaptureStdout();
        EXPECT_EQ(print_check(c), 1);
        return testing::internal::GetCapturedStdout();
    };
    FakeServer server(good);
    server.models_status = 401;
    EXPECT_TRUE(printed(server.address()).contains("The key is missing or wrong: HTTP 401"));
    const HandshakeServer own_certificate(true);
    const std::string text = printed(own_certificate.address());
    EXPECT_TRUE(text.contains("The certificate of the server was refused: ")) << text;
    EXPECT_TRUE(text.contains("use http:// instead"));
}
