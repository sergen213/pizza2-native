#include <gtest/gtest.h>
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include "llm/config.h"
#include "llm/prompt.h"
#include "view.h"

using namespace pc2;
using namespace pc2::llm;
using namespace pc2::llm::test;
using Kind = Move::Kind;

namespace {
Json tool_call(const std::string& name, const Json& arguments) { return {{"tool_calls", Json::array({{{"type", "function"}, {"function", {{"name", name}, {"arguments", arguments.dump()}}}}})}}; }
Decision decide(const std::string& name, const std::string& arguments, const MindView& v = view()) { return read_message(tool_call(name, Json::parse(arguments)), v); }
Move only(const Decision& d) {
    EXPECT_EQ(d.moves.size(), 1u) << d.error;
    return d.moves.empty() ? Move{} : d.moves[0].move;
}
size_t tokens(const Json& request) { return request.dump().size() * 4 / 13; } // 3.25 bytes for each, as measured with Qwen; other models need fewer tokens
// The first question of a talk.
Json request(Mode mode, const MindView& v, const Memory& memory, const std::string& mistake) {
    Json out = {{"messages", Json::array({{{"role", "system"}, {"content", instructions(mode, v)}}, {{"role", "user"}, {"content", situation(v, memory) + "\n" + complaint(mistake, mode)}}})}};
    if (mode == Mode::Tools) out["tools"] = tools(v);
    if (mode == Mode::Schema) out["schema"] = answer_schema(v);
    return out;
}
} // namespace

TEST(Moves, EveryKindIsUnderstood) {
    Move m = only(decide("open_restaurant", R"({"site":1207,"grade":"cheap"})"));                     // the furniture is always the usual one
    EXPECT_EQ(std::tuple(m.kind, m.site, m.style, m.grade), std::tuple(Kind::OpenRestaurant, 1207, -1, -1));
    m = only(decide("furnish_restaurant", R"({"restaurant":10,"style":"rustic","grade":"expensive"})"));
    EXPECT_EQ(std::tuple(m.kind, m.style, m.grade), std::tuple(Kind::Furnish, 4, 2));
    m = only(decide("close_restaurant", R"({"restaurant":12})"));
    EXPECT_EQ(std::tuple(m.kind, m.restaurant), std::tuple(Kind::CloseRestaurant, 12));
    m = only(decide("enlarge_restaurant", R"({"restaurant":10})"));
    EXPECT_EQ(std::tuple(m.kind, m.restaurant), std::tuple(Kind::Enlarge, 10));
    m = only(decide("furnish_restaurant", R"({"restaurant":13,"style":"Punk","grade":"cheap"})"));
    EXPECT_EQ(std::tuple(m.kind, m.restaurant, m.style, m.grade), std::tuple(Kind::Furnish, 13, 8, 0));
    m = only(decide("set_prices", R"({"percent":85})"));
    EXPECT_EQ(std::tuple(m.kind, m.restaurant, m.percent), std::tuple(Kind::SetPrices, -1, 85));
    m = only(decide("set_prices", R"({"restaurant":11,"percent":200})"));
    EXPECT_EQ(std::tuple(m.restaurant, m.percent), std::tuple(11, 200));
    m = only(decide("invent_recipe", R"({"restaurant":11,"guests":"Families"})"));
    EXPECT_EQ(std::tuple(m.kind, m.restaurant, m.guests), std::tuple(Kind::InventRecipe, 11, 5));
    m = only(decide("invent_recipe", "{}"));
    EXPECT_EQ(std::tuple(m.restaurant, m.guests), std::tuple(-1, -1));
    m = only(decide("advertise", R"({"money":7000})"));
    EXPECT_EQ(std::tuple(m.kind, m.restaurant, m.money), std::tuple(Kind::Advertise, -1, 7000));
    m = only(decide("advertise", R"({"restaurant":14,"money":0})"));
    EXPECT_EQ(std::tuple(m.restaurant, m.money), std::tuple(14, 0));
    m = only(decide("put_up_posters", R"({"restaurant":11,"posters":3})"));
    EXPECT_EQ(std::tuple(m.kind, m.restaurant, m.posters), std::tuple(Kind::PutUpPosters, 11, 3));
    EXPECT_EQ(only(decide("build_headquarters", "{}")).kind, Kind::BuildHeadquarters);
    EXPECT_EQ(only(decide("hire_gangster", "{}")).kind, Kind::HireGangster);
    EXPECT_EQ(only(decide("train_gangsters", "{}")).kind, Kind::TrainGangsters);
    EXPECT_EQ(only(decide("build_police_station", "{}")).kind, Kind::BuildPoliceStation);
    m = only(decide("bribe_mayor", R"({"money":100000})"));
    EXPECT_EQ(std::tuple(m.kind, m.money), std::tuple(Kind::BribeMayor, 100'000));
    m = only(decide("wait", R"({"hours":12})"));
    EXPECT_EQ(std::tuple(m.kind, m.hours), std::tuple(Kind::Wait, 12));

    const auto kinds = tools(view()).back(); // the names of sabotage come from the description that the model gets
    const Json all = tools(view());
    const auto sabotage = std::ranges::find_if(all, [](const Json& t) { return t["function"]["name"] == "sabotage"; });
    ASSERT_NE(sabotage, all.end());
    const Json names = (*sabotage)["function"]["parameters"]["properties"]["kind"]["enum"];
    ASSERT_EQ(names.size(), size_t(Move::kSabotages));
    for (int i = 0; i < Move::kSabotages; ++i) {
        m = only(decide("sabotage", Json{{"restaurant", 100}, {"kind", names[size_t(i)]}}.dump()));
        EXPECT_EQ(std::tuple(m.kind, m.restaurant, m.sabotage), std::tuple(Kind::Sabotage, 100, Move::Sabotage(i)));
    }
    EXPECT_EQ(only(decide("sabotage", R"({"restaurant":100,"kind":"stink bomb"})")).sabotage, Move::Sabotage::StinkBomb);
}
TEST(Moves, OnlyWhatIsPossibleIsTaken) {
    auto v = view();
    v.possible = {Kind::SetPrices, Kind::Sabotage};
    v.possible_sabotage = {Move::Sabotage::Rats};
    EXPECT_EQ(tools(v), tools(view()));         // the beginning of a talk does not change
    EXPECT_EQ(instructions(Mode::Schema, v), instructions(Mode::Schema, view(9)));
    EXPECT_EQ(strict_schema(v), strict_schema(view(9)));
    EXPECT_TRUE(situation(v, {}).contains("\nPossible now: set_prices, sabotage. Sabotage: rats.\n"));
    EXPECT_TRUE(decide("wait", R"({"hours":3})", v).error.contains("not possible now"));
    EXPECT_TRUE(decide("sabotage", R"({"restaurant":100,"kind":"thugs"})", v).error.contains("rats"));
    EXPECT_EQ(only(decide("sabotage", R"({"restaurant":100,"kind":"rats"})", v)).sabotage, Move::Sabotage::Rats);
}
TEST(Moves, WrongArgumentsAreExplained) {
    const struct { const char *name, *arguments, *error; } cases[] = {
        {"set_prices", "{}", "percent is missing"},
        {"set_prices", R"({"percent":"low"})", "percent must be a whole number"},
        {"set_prices", R"({"percent":97.5})", "whole number"},
        {"set_prices", R"({"percent":1e30})", "whole number"},
        {"set_prices", R"({"percent":[90]})", "whole number"},
        {"set_prices", R"({"percent":201})", "from 50 to 200"},
        {"set_prices", R"({"percent":90,"restaurant":100})", "you have no restaurant 100; yours are: 10, 11, 12, 13, 14"},
        {"close_restaurant", R"({"restaurant":-1})", "no restaurant -1"},
        {"open_restaurant", R"({"site":5})", "choose one of: 1200"},
        {"furnish_restaurant", R"({"restaurant":10,"style":"Baroque"})", "style must be one of: Italian"},
        {"sabotage", R"({"restaurant":10,"kind":"rats"})", "no other company has a restaurant 10"},
        {"sabotage", R"({"restaurant":100})", "kind is missing"},
        {"advertise", R"({"money":-5})", "from 0 to 10000"},
        {"advertise", R"({"money":7000,"restaurant":10})", "from 0 to 5000"},
        {"wait", R"({"hours":0})", "from 1 to 12"},
        {"wait", R"([3])", "not a JSON object"},
        {"dance", "{}", "There is no move \"dance\""},
    };
    for (const auto& c : cases) {
        const auto d = decide(c.name, c.arguments);
        EXPECT_TRUE(d.moves.empty()) << c.name << c.arguments;
        EXPECT_TRUE(d.error.contains(c.error)) << c.arguments << ": " << d.error;
    }
    auto poor = view();
    poor.money = 300;
    EXPECT_TRUE(decide("bribe_mayor", R"({"money":5000})", poor).error.contains("only 300"));
    poor.money = -9000;
    EXPECT_EQ(only(decide("bribe_mayor", R"({"money":0})", poor)).money, 0);
}
TEST(Moves, HarmlessMistakesOfModelsAreAccepted) {
    EXPECT_EQ(only(decide("set_prices", R"({"percent":"90","restaurant":null,"reason":"cheap"})")).percent, 90);
    EXPECT_EQ(only(decide("functions.Set_Prices", R"({"percent":90.0})")).percent, 90);
    EXPECT_EQ(only(decide("furnish_restaurant", R"({"restaurant":10,"style":5})")).style, 5);
    EXPECT_EQ(only(read_message({{"tool_calls", Json::array({{{"function", {{"name", "wait"}, {"arguments", {{"hours", 2}}}}}}})}}, view())).hours, 2); // not packed into a string
}
TEST(Moves, OneAnswerHasAtMostFiveDifferentMoves) {
    Json list = Json::array();
    for (int i = 0; i < 40; ++i) list.push_back({{"function", {{"name", "hire_gangster"}, {"arguments", ""}}}});
    for (int i = 1; i < 10; ++i) list.push_back({{"function", {{"name", "wait"}, {"arguments", Json{{"hours", i}}.dump()}}}});
    const auto d = read_message({{"tool_calls", list}}, view());
    ASSERT_EQ(d.moves.size(), 5u);
    EXPECT_EQ(d.moves[0].move.kind, Kind::HireGangster);
    EXPECT_EQ(d.moves[4].move.hours, 4);
}
TEST(Moves, CallsWrittenAsTextAreUnderstood) {
    const char* const texts[] = {
        R"({"name":"set_prices","arguments":{"percent":80}})",
        "I will do this:\n```json\n{\"name\": \"set_prices\", \"parameters\": {\"percent\": 80}}\n```\nGood luck {friend}!",
        "<tool_call>\n{\"name\": \"set_prices\", \"arguments\": \"{\\\"percent\\\": 80}\"}\n</tool_call>",
        R"([TOOL_CALLS][{"name":"set_prices","arguments":{"percent":80}}])",
        R"({"tool_calls":[{"type":"function","function":{"name":"set_prices","arguments":{"percent":80}}}]})",
        R"({"moves":[{"move":"set_prices","percent":80}]})",
        R"([{"move":"set_prices","percent":80}])",
        R"({"set_prices":{"percent":80}})",
        R"(<think>Perhaps {"name":"wait","arguments":{"hours":9}}</think>{"name":"set_prices","arguments":{"percent":80}})",
        R"(or {"name":"wait","arguments":{"hours":9}} hm</think>{"name":"set_prices","arguments":{"percent":80}})",
    };
    for (const char* t : texts) {
        const auto d = read_message({{"content", t}}, view());
        EXPECT_TRUE(d.as_text) << t;
        EXPECT_EQ(only(d).percent, 80) << t;
    }
    const auto d = read_message({{"content", R"({"moves":[{"move":"wait","hours":4},{"move":"hire_gangster"}],"say":"Boo\nhoo","note":"save money"})"}}, view());
    EXPECT_EQ(d.moves.size(), 2u);
    EXPECT_EQ(d.say, "Boo hoo");
    EXPECT_EQ(d.note, "save money");
}
TEST(Moves, OtherTextIsNoMove) {
    for (const std::string& t : {std::string("I would lower the prices."), std::string("<think>{\"name\":\"wait\",\"arguments\":{\"hours\":9}}"), std::string("{\"a\":1} [1,2]"), std::string("{\"name\":\"Mafiosa 1\"}"), std::string(60'000, '['), std::string("{\"hours\": "), std::string()}) {
        const auto d = read_message({{"content", t}}, view());
        EXPECT_TRUE(d.moves.empty()) << t.substr(0, 60);
        EXPECT_FALSE(d.error.empty());
    }
    EXPECT_TRUE(read_message({{"content", nullptr}}, view()).moves.empty());
    EXPECT_TRUE(read_message({{"tool_calls", {1, "x", {{"function", 3}}}}}, view()).moves.empty());
    EXPECT_EQ(only(decide("say", R"({"text":"Ha!"})")).kind, Kind::Wait); // nothing shall change
    auto v = view(1);
    v.possible = {Kind::Advertise};
    EXPECT_TRUE(decide("say", R"({"text":"Ha!"})", v).error.contains("only talked"));
    EXPECT_EQ(only(decide("advertise", R"({"money":900})", v)).restaurant, 10);
}
TEST(Moves, RemarksAreShortAndWhole) {
    std::string text;
    for (int i = 0; i < 200; ++i) text += "ö";
    const auto d = decide("say", Json{{"text", text}}.dump());
    EXPECT_LE(d.say.size(), kLongestRemark);
    EXPECT_GE(d.say.size(), kLongestRemark - 1);
    EXPECT_EQ(d.say.size() % 2, 0u);
    EXPECT_EQ(one_line("  a \n\t b\x01  ", 10), "a b");
    EXPECT_EQ(one_line("aö", 2), "a");
}

TEST(Prompt, FitsIntoASmallContext) {
    const Memory memory{{"day 6, 20h: set_prices percent=90: done", "day 7, 2h: open_restaurant site=1200: failed, not enough money"}, "open a second restaurant"};
    const Json middle = request(Mode::Tools, view(), memory, {});
    if (std::getenv("PC2_SHOW_PROMPT")) std::cout << middle["messages"][0]["content"].get<std::string>() << "\n========\n" << middle["messages"][1]["content"].get<std::string>() << "\n========\n" << middle["tools"].dump() << "\n";
    RecordProperty("tokens_middle", int(tokens(middle)));
    std::cout << "middle-sized game: " << tokens(middle) << " tokens, " << middle.dump().size() << " bytes\n";
    EXPECT_LT(tokens(middle), 3300u);

    auto huge = view(80, 5, 80, 60);
    for (auto& p : huge.places) { p.name = std::string(500, 'x'); p.problems.assign(40, std::string(500, 'y')); p.frequent_guests = p.problems; }
    for (auto& o : huge.others) for (auto& p : o.places) p.name = p.district = std::string(500, 'z');
    for (auto& s : huge.sites) s.competitors_nearby.assign(30, std::string(500, 'c'));
    huge.news.assign(500, std::string(1000, 'n'));
    huge.goal = std::string(5000, 'g');
    for (const auto mode : {Mode::Tools, Mode::Schema, Mode::Text}) {
        const size_t n = tokens(request(mode, huge, memory, std::string(600, 'e')));
        std::cout << "largest game: " << n << " tokens\n";
        EXPECT_LT(n, 6500u);                    // and names of 500 letters do not exist
    }
}
TEST(Prompt, BeginningStaysTheSame) {
    const Json a = request(Mode::Tools, view(3), {}, {}), b = request(Mode::Tools, view(9), {{"x"}, "y"}, "wrong");
    EXPECT_EQ(a["messages"][0], b["messages"][0]);
    EXPECT_EQ(a["tools"], b["tools"]);
    EXPECT_TRUE(b["messages"][1]["content"].get<std::string>().contains("wrong"));
}
TEST(Prompt, LaterOnlyWhatHasChanged) {
    std::map<std::string, uint64_t> told;
    auto v = view();
    EXPECT_TRUE(situation(v, {}, &told).contains("Goal of the game"));
    std::string s = changes(v, {{"", "wait hours=3", "done"}, {"id", "x", "told elsewhere"}, {"", "", ""}}, told);
    EXPECT_TRUE(s.starts_with("What came of your last moves:\n- wait hours=3: done\n\nYear 2002")) << s;
    EXPECT_TRUE(s.contains("Your restaurants"));
    for (const char* old : {"Goal of the game", "Sites for", "Other companies", "News", "Possible now", "elsewhere"}) EXPECT_FALSE(s.contains(old)) << old;
    v.sites.clear();
    v.news.push_back("Rats!");
    s = changes(v, {}, told);
    EXPECT_TRUE(s.contains("no site that you can pay"));
    EXPECT_TRUE(s.contains("Rats!"));
    EXPECT_FALSE(changes(v, {}, told).contains("Rats!"));
}
TEST(Prompt, ManyRestaurantsKeepThoseWithProblems) {
    auto v = view(40);
    for (auto& p : v.places) { p.problems.clear(); p.profit_week = 5000; p.needs_furniture = false; }
    v.places[33].problems = {"rats"};
    v.places[21].profit_week = -3000;
    const std::string s = situation(v, {});
    EXPECT_TRUE(s.contains("\n43 Mafiosa 34"));
    EXPECT_TRUE(s.contains("\n31 Mafiosa 22"));
    EXPECT_TRUE(s.contains("and 28 more"));
}
TEST(Prompt, DamagedTextDoesNotStopIt) {
    auto v = view();
    v.name = "M\xfcller";
    EXPECT_FALSE(request(Mode::Schema, v, {}, {}).dump(-1, ' ', false, Json::error_handler_t::replace).empty());
}

TEST(LlmConfig, Addresses) {
    EXPECT_EQ(full_address("192.168.1.5:11434"), "http://192.168.1.5:11434/v1");
    EXPECT_EQ(full_address(" http://box:8080/ "), "http://box:8080/v1");
    EXPECT_EQ(full_address("HTTP://box:1234/v1/"), "http://box:1234/v1");
    EXPECT_EQ(full_address("http://box/v1/chat/completions"), "http://box/v1");
    EXPECT_EQ(full_address("https://api.example.com/openai/v1"), "https://api.example.com/openai/v1");
    EXPECT_EQ(full_address("[fe80::1]:8080"), "http://[fe80::1]:8080/v1");
    for (const char* bad : {"", "   ", "http://", "ftp://box", "file:///etc/passwd", ":8080"}) EXPECT_EQ(full_address(bad), "") << bad;
    EXPECT_EQ(host_of("http://192.168.1.5:11434/v1"), "192.168.1.5");
    EXPECT_EQ(host_of("http://[fe80::1]:8080/v1"), "[fe80::1]");
}
TEST(LlmConfig, WhoDecides) {
    Settings s;
    EXPECT_FALSE(usable(config_from(s, {})));
    EXPECT_EQ(config_from(s, {}).requests_a_day, 12);
    s.llm_partner = "claude";
    EXPECT_EQ(config_from(s, {}).kind, Who::Claude);
    EXPECT_TRUE(usable(config_from(s, {})));
    EXPECT_EQ(config_from(s, {}).requests_a_day, 6); // it uses up the plan of the player
    s.llm_partner = "command"; s.llm_command = "  ";
    EXPECT_FALSE(usable(config_from(s, {})));
    s.llm_command = "ask --now"; s.llm_requests_a_day = 0;
    EXPECT_TRUE(usable(config_from(s, {})));
    EXPECT_EQ(config_from(s, {}).requests_a_day, 0);
}
TEST(LlmConfig, KeyOfTheEnvironmentWins) {
    Settings s;
    s.llm_address = "box:1"; s.llm_key = "stored"; s.llm_players = "1, 3,x"; s.llm_timeout = 7;
    ::unsetenv("PC2_LLM_KEY");
    Config c = config_from(s, {});
    EXPECT_EQ(c.key, "stored");
    EXPECT_EQ(c.players, (std::vector<int>{1, 3}));
    EXPECT_EQ(c.timeout, std::chrono::seconds(7));
    EXPECT_TRUE(c.log.empty());
    ::setenv("PC2_LLM_KEY", "from-outside\r\n", 1);
    EXPECT_EQ(config_from(s, {}).key, "from-outside");
    ::unsetenv("PC2_LLM_KEY");
}
