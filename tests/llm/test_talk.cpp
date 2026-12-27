// One conversation for each game and each boss, with a model server.
#include <gtest/gtest.h>
#include <set>
#include "fake_server.h"
#include "llm/check.h"
#include "llm/llm_mind.h"
#include "llm/server.h"
#include "view.h"

using namespace pc2;
using namespace pc2::llm;
using namespace pc2::llm::test;
using namespace std::chrono_literals;

namespace {
const std::atomic<bool> never = false;
Config quick(const FakeServer& server) {
    Config c;
    c.address = full_address(server.address());
    c.model = "small-model";
    c.timeout = 10s;
    return c;
}
json messages(const FakeServer& server, size_t i) { return json::parse(server.requests().at(i).body)["messages"]; }
bool goes_on(const json& before, const json& after) { // after begins with everything of before, and with the answer
    if (after.size() <= before.size() + 1) return false;
    for (size_t i = 0; i < before.size(); ++i) if (before[i].dump() != after[i].dump()) return false;
    return after[before.size()]["role"] == "assistant";
}
std::string with_context(const char* field) { return std::string(R"({"data":[{"id":"small-model",)") + field + "}]}"; }
} // namespace

TEST(Talk, EveryQuestionBeginsLikeTheLastOne) {
    FakeServer server(good);
    server.models = with_context(R"("context_length":100000)");
    const Config c = quick(server);
    Server s(c);
    Talk talk;
    for (int i = 0; i < 6; ++i) {
        auto v = view();
        v.hour = i; v.money += i;
        if (i > 2) v.possible = {Move::Kind::SetPrices, Move::Kind::Wait};
        ASSERT_EQ(s.ask(v, {}, {}, talk, never).trouble, Trouble::None);
    }
    for (size_t i = 1; i < 6; ++i) {
        EXPECT_TRUE(goes_on(messages(server, i - 1), messages(server, i))) << i;
        EXPECT_EQ(json::parse(server.requests()[i].body)["tools"], json::parse(server.requests()[0].body)["tools"]);
    }
    const auto last = messages(server, 5);
    EXPECT_FALSE(last.back()["content"].get<std::string>().contains("Goal of the game"));
    std::set<std::string> ids;                  // the server gives all of them the same
    size_t answered = 0;
    for (const auto& m : last) {
        if (m.contains("tool_calls")) for (const auto& call : m["tool_calls"]) ids.insert(call["id"]);
        if (m["role"] == "tool") { EXPECT_TRUE(ids.contains(m["tool_call_id"])); ++answered; }
    }
    EXPECT_EQ(answered, ids.size());
}
TEST(Talk, ABadAnswerIsNotPartOfIt) {
    std::atomic<bool> bad = false;
    FakeServer server([&](const Request& r) { return bad ? ways().at("wrong_arguments")(r) : good(r); });
    const Config c = quick(server);
    Server s(c);
    Talk talk;
    ASSERT_EQ(s.ask(view(), {}, {}, talk, never).trouble, Trouble::None);
    const std::string before = talk.text();
    bad = true;
    EXPECT_EQ(s.ask(view(), {}, {}, talk, never).trouble, Trouble::Unusable);
    EXPECT_EQ(talk.text(), before);
}
TEST(Talk, IsRenewedBeforeTheContextIsFull) {
    FakeServer server(good);
    server.models = with_context(R"("max_model_len":8192)");
    const Config c = quick(server);
    Server s(c);
    Talk talk;
    int new_ones = 0;
    for (int i = 0; i < 12; ++i) {
        ASSERT_EQ(s.ask(view(3), {{"day 1: x: done"}, "my plan"}, {}, talk, never).trouble, Trouble::None);
        EXPECT_LE(talk.tokens + 2'000, 8'192 + 1'000);
        const auto m = messages(server, size_t(i));
        if (m.size() == 2) { ++new_ones; EXPECT_TRUE(m[1]["content"].get<std::string>().contains("Your note: my plan")); }
        EXPECT_LE(json::parse(server.requests()[size_t(i)].body)["max_tokens"], 2'048);
    }
    EXPECT_GE(new_ones, 2);
    EXPECT_LT(new_ones, 12);                    // also a small context has room for more than one question
}
TEST(Talk, SizeOfTheContextIsAsked) {
    const struct { const char *name, *models, *page, *text; int64_t wish, context; } cases[] = {
        {"nobody says it", R"("a":1)", "", "", 0, 8'192},
        {"OpenRouter", R"("context_length":40000)", "", "", 0, 40'000},
        {"a big one", R"("context_length":1048576)", "", "", 0, 131'072},
        {"a wish", R"("context_length":1048576)", "", "", 500'000, 500'000},
        {"too big a wish", R"("max_model_len":16384)", "", "", 500'000, 16'384},
        {"a wish and nobody says it", R"("a":1)", "", "", 20'000, 20'000},
        {"llama.cpp", R"("meta":{"n_ctx_train":99999})", "/props", R"({"default_generation_settings":{"n_ctx":12288}})", 0, 12'288},
        {"Ollama", R"("a":1)", "/api/ps", R"({"models":[{"name":"other","context_length":1},{"name":"small-model","context_length":16000}]})", 0, 16'000},
        {"LM Studio", R"("a":1)", "/api/v0/models", R"({"data":[{"id":"small-model","max_context_length":99999,"loaded_context_length":9000}]})", 0, 9'000},
    };
    for (const auto& k : cases) {
        SCOPED_TRACE(k.name);
        FakeServer server(good);
        server.models = with_context(k.models);
        if (*k.page) server.pages[k.page] = k.text;
        Config c = quick(server);
        c.context = k.wish;
        const Check r = check(c, never);
        EXPECT_EQ(r.trouble, Trouble::None);
        EXPECT_EQ(r.context, k.context);
        EXPECT_EQ(r.context_known, !std::string(k.name).contains("nobody says"));
    }
}
TEST(Talk, ServerThatDoesNotLikeItGetsANewOne) {
    FakeServer server([](const Request& r) { return json::parse(r.body)["messages"].size() > 2 ? Response{400, R"({"error":{"message":"roles must alternate"}})"} : good(r); });
    const Config c = quick(server);
    Server s(c);
    Talk talk;
    for (int i = 0; i < 2; ++i) EXPECT_EQ(s.ask(view(), {}, {}, talk, never).trouble, Trouble::None);
    EXPECT_EQ(server.count(), 3u);
}
TEST(Talk, WhatWasSaidAfterSavingIsUnknownAfterLoading) {
    FakeServer server(good);
    Config c = quick(server);
    c.pause = 0ms; c.requests_a_day = 0;
    LlmMind mind(c);
    const auto turn = [&](int player) {
        auto v = view();
        v.player = player;
        mind.look(std::move(v));
        while (mind.state(player) != sim::RivalMind::State::HasMove) std::this_thread::sleep_for(1ms);
        while (mind.state(player) == sim::RivalMind::State::HasMove) mind.tell(player, {mind.take(player), sim::MoveResult::Kind::Done, {}});
    };
    turn(1); turn(2);
    const std::string one = mind.memory(1), two = mind.memory(2);
    turn(1);
    EXPECT_NE(mind.memory(1), one);
    mind.forget_everything();
    mind.remember(1, one);
    mind.remember(2, two);
    turn(1);
    EXPECT_TRUE(goes_on(messages(server, 0), messages(server, 3)));
    EXPECT_EQ(messages(server, 3).dump(), messages(server, 2).dump()); // as if the turn between had never been
    mind.forget_everything();                   // a new game
    turn(1);
    EXPECT_EQ(messages(server, 4).size(), 2u);
    mind.remember(1, "talk {\"with\":\"x\",\"messages\":[3]");  // damaged
    turn(1);
}
