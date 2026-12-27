// Programs of the player: small scripts with their names in a folder of the test. The real ones are never started, because every test names the path.
#include <gtest/gtest.h>
#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include "llm/check.h"
#include "llm/llm_mind.h"
#include "llm/program.h"
#include "view.h"

using namespace pc2;
using namespace pc2::llm;
using namespace pc2::llm::test;
using namespace std::chrono_literals;
namespace fs = std::filesystem;
using State = sim::RivalMind::State;
using clock_type = std::chrono::steady_clock;

namespace {
const std::atomic<bool> never = false;
double seconds_since(clock_type::time_point t) { return std::chrono::duration<double>(clock_type::now() - t).count(); }
std::string read(const fs::path& p) { std::ifstream in(p, std::ios::binary); return {std::istreambuf_iterator<char>(in), {}}; }

// Writes down how it was started: args.N one in a line, in.N, env.N, cwd.N. Every start of a question gets a number.
constexpr const char* kBegin = R"(#!/bin/sh
D=$(dirname "$0")
case "$1 $2" in "auth status"|"login status") echo '{"email":"player@example.com"}'; [ ! -e "$D/logged-out" ]; exit;; esac
if [ "$1" = delete ]; then echo "$3" >> "$D/deleted"; exit; fi
N=$(cat "$D/count" 2>/dev/null || echo 0); N=$((N + 1)); echo $N > "$D/count"
for a in "$@"; do printf '%s\n' "$a"; done > "$D/args.$N"; cat > "$D/in.$N"; env > "$D/env.$N"; pwd > "$D/cwd.$N"; ls -A > "$D/files.$N"
ID=$(printf '%08d-0000-4000-8000-000000000000' $N)
OLD=; COPY=; LAST=
for a in "$@"; do
    [ "$LAST" = --resume ] && OLD=$a
    case "$a" in --fork-session|fork) COPY=1;; ????????-????-????-????-????????????) OLD=$a;; esac
    LAST=$a
done
[ -n "$OLD" ] && [ -e "$D/forgotten" ] && { rm "$D/forgotten"; echo "No conversation found with session ID: $OLD" >&2; exit 1; }
[ -n "$OLD" ] && [ -z "$COPY" ] && ID=$OLD
MOVES='{"moves":[{"move":"set_prices","restaurant":null,"percent":120},{"move":"wait","hours":3}],"say":"Ha!","note":"cheap oil"}'
)";
constexpr const char* kClaude = R"(echo '{"type":"result","is_error":false,"session_id":"'$ID'","result":"x","usage":{"input_tokens":2,"cache_creation_input_tokens":900,"cache_read_input_tokens":4000,"output_tokens":100},"structured_output":'$MOVES'}')";
constexpr const char* kCodex = R"(echo "Warning: deprecated" >&2
echo '{"type":"thread.started","thread_id":"'$ID'"}'
echo '{"type":"item.completed","item":{"type":"error","message":"Code Mode is unavailable"}}'
echo '{"type":"item.completed","item":{"type":"agent_message","text":"'$(echo "$MOVES" | sed 's/"/\\"/g')'"}}'
echo '{"type":"turn.completed","usage":{"input_tokens":'$((N * 6000))',"cached_input_tokens":'$(((N - 1) * 5500))',"output_tokens":'$((N * 60))'}}')";

struct ProgramTest : testing::Test {
    fs::path folder;
    Config config;
    void SetUp() override { char name[] = "/tmp/pc2-program-XXXXXX"; folder = ::mkdtemp(name); fs::create_directories(folder / "saves"); }
    void TearDown() override { fs::remove_all(folder); }
    void install(Who kind, const std::string& behaviour) {
        const fs::path p = folder / "program";
        std::ofstream(p) << kBegin << behaviour << "\n";
        fs::permissions(p, fs::perms::owner_all);
        config.kind = kind;
        config.program = p;
        config.folder = folder / "state";
        config.saves = folder / "saves";
        config.timeout = 10s; config.pause = 0ms; config.requests_a_day = 0;
    }
    std::string file(const char* what, int n) const { return read(folder / (std::string(what) + "." + std::to_string(n))); }
    int starts() const { return std::atoi(read(folder / "count").c_str()); }
};
bool becomes(LlmMind& mind, State wanted, int player = 1) {
    for (const auto end = clock_type::now() + 8s; mind.state(player) != wanted; std::this_thread::sleep_for(1ms)) if (clock_type::now() > end) return false;
    return true;
}
void turn(LlmMind& mind, int player = 1) {
    auto v = view();
    v.player = player;
    mind.look(std::move(v));
    ASSERT_TRUE(becomes(mind, State::HasMove, player));
    while (mind.state(player) == State::HasMove) mind.tell(player, {mind.take(player), sim::MoveResult::Kind::Done, {}});
}
bool line(const std::string& text, const std::string& wanted) { return ("\n" + text).contains("\n" + wanted + "\n"); }
} // namespace

TEST_F(ProgramTest, ClaudeDecidesWithoutToolsAndWithoutTheEnvironmentOfTheGame) {
    install(Who::Claude, kClaude);
    for (const char* v : {"LD_LIBRARY_PATH", "APPDIR", "QT_PLUGIN_PATH", "PC2_LLM_KEY", "CLAUDECODE"}) ::setenv(v, "/from/the/game", 1);
    Program p(config);
    Talk talk;
    const Answer a = p.ask(view(), {}, {}, talk, never);
    for (const char* v : {"LD_LIBRARY_PATH", "APPDIR", "QT_PLUGIN_PATH", "PC2_LLM_KEY", "CLAUDECODE"}) ::unsetenv(v);
    ASSERT_EQ(a.trouble, Trouble::None) << a.error;
    ASSERT_EQ(a.decision.moves.size(), 2u);
    EXPECT_EQ(a.decision.moves[0].text, "set_prices percent=120");
    EXPECT_EQ(a.decision.say, "Ha!");
    EXPECT_EQ(a.usage.fresh, 902); EXPECT_EQ(a.usage.cached, 4'000); EXPECT_EQ(a.usage.written, 100);
    const std::string args = file("args", 1);
    for (const char* wanted : {"--tools\n", "--strict-mcp-config", "--setting-sources\n", "--disable-slash-commands", "--model\nhaiku", "--effort\nlow"}) EXPECT_TRUE(line(args, wanted)) << wanted;
    EXPECT_FALSE(line(args, "--resume"));
    EXPECT_FALSE(file("env", 1).contains("/from/the/game"));
    EXPECT_TRUE(file("env", 1).contains("HOME="));
    EXPECT_EQ(file("files", 1), "");            // it works in an empty folder
    EXPECT_TRUE(file("cwd", 1).ends_with("/state/claude\n"));
    EXPECT_TRUE(file("in", 1).contains("Pizza Mafiosa"));
}
TEST_F(ProgramTest, OneSessionForEachBossAndACopyAfterSaving) {
    for (const auto& [kind, behaviour, copy] : {std::tuple{Who::Claude, kClaude, "--fork-session"}, {Who::Codex, kCodex, "fork"}}) {
        SCOPED_TRACE(copy);
        fs::remove(folder / "count");
        install(kind, behaviour);
        LlmMind mind(config);
        const std::string first = "00000001-0000-4000-8000-000000000000";
        turn(mind);
        turn(mind);
        EXPECT_TRUE(line(file("args", 2), first));
        EXPECT_FALSE(line(file("args", 2), copy));
        EXPECT_FALSE(file("in", 2).contains("Goal of the game"));
        EXPECT_TRUE(file("in", 2).contains("set_prices percent=120: done"));
        turn(mind, 2);
        EXPECT_FALSE(line(file("args", 3), first));
        const std::string saved = mind.memory(1);
        EXPECT_TRUE(saved.contains(first));
        turn(mind);                             // from now on in a copy, so that the saved one stays as it is
        EXPECT_TRUE(line(file("args", 4), first)); EXPECT_TRUE(line(file("args", 4), copy));
        turn(mind);
        EXPECT_FALSE(line(file("args", 5), first)); EXPECT_FALSE(line(file("args", 5), copy));
        mind.forget_everything();
        mind.remember(1, saved);
        turn(mind);
        EXPECT_TRUE(line(file("args", 6), first)); EXPECT_TRUE(line(file("args", 6), copy));
        mind.forget_everything();               // a new game
        turn(mind);
        EXPECT_FALSE(line(file("args", 7), first));
        EXPECT_TRUE(file("in", 7).contains("Goal of the game"));
        mind.forget_everything();               // the program has lost it
        mind.remember(1, saved);
        std::ofstream(folder / "forgotten");
        turn(mind);
        EXPECT_FALSE(line(file("args", 9), first));
        EXPECT_TRUE(file("in", 9).contains("Goal of the game"));
        EXPECT_TRUE(mind.status().error.empty());
    }
}
TEST_F(ProgramTest, CodexCountsTheWholeSession) {
    install(Who::Codex, kCodex);
    Program p(config);
    Talk talk;
    const Answer a = p.ask(view(), {}, {}, talk, never), b = p.ask(view(), {}, {}, talk, never);
    ASSERT_EQ(b.trouble, Trouble::None) << b.error;
    EXPECT_EQ(a.usage.fresh, 6'000); EXPECT_EQ(a.usage.cached, 0);
    EXPECT_EQ(b.usage.fresh, 500); EXPECT_EQ(b.usage.cached, 5'500); EXPECT_EQ(b.usage.written, 60);
    EXPECT_EQ(talk.tokens, 6'060);
    const std::string args = file("args", 1);
    for (const char* wanted : {"exec", "--ignore-user-config", "--ignore-rules", "sandbox_mode=\"read-only\"", "features.code_mode_host=false", "features.hooks=false", "web_search=\"disabled\""}) EXPECT_TRUE(line(args, wanted)) << wanted;
}
TEST_F(ProgramTest, SessionIsRenewedWhenItIsLong) {
    install(Who::Claude, kClaude);
    config.context = 7'000;                     // the program says that it has 5,002 now
    Program p(config);
    Talk talk;
    ASSERT_EQ(p.ask(view(), {{"x: done"}, "my plan"}, {}, talk, never).trouble, Trouble::None);
    ASSERT_EQ(p.ask(view(), {{"x: done"}, "my plan"}, {}, talk, never).trouble, Trouble::None);
    EXPECT_FALSE(line(file("args", 2), "--resume"));
    EXPECT_TRUE(file("in", 2).contains("Your note: my plan"));
}
TEST_F(ProgramTest, AnyCommandCanDecide) {
    install(Who::Command, "echo \"Sure: $MOVES\"");
    config.command = "'" + (folder / "program").string() + "' --fast 'two words' \"\"";
    config.program.clear();
    const Check c = check(config, never);
    EXPECT_EQ(c.trouble, Trouble::None) << c.error;
    EXPECT_EQ(c.context, 0);
    EXPECT_EQ(file("args", 1), "--fast\ntwo words\n\n");
    EXPECT_TRUE(file("in", 1).starts_with("You are the boss"));
    EXPECT_EQ(words_of("  a  'b c'\"d\" "), (std::vector<std::string>{"a", "b cd"}));
}
TEST_F(ProgramTest, NothingIsLeftRunning) {
    install(Who::Claude, "sleep 300 & echo $! > \"$D/child\"; trap '' TERM; sleep 300 & wait; sleep 300");
    const auto child_is_gone = [&] {
        const pid_t child = std::atoi(read(folder / "child").c_str());
        for (int i = 0; i < 200; ++i) { // somebody else has to collect it
            if (::kill(child, 0) != 0 || read("/proc/" + std::to_string(child) + "/stat").contains(") Z")) return child > 0;
            std::this_thread::sleep_for(5ms);
        }
        return false;
    };
    config.timeout = 500ms;
    {
        Program p(config);
        Talk talk;
        const auto t = clock_type::now();
        EXPECT_EQ(p.ask(view(), {}, {}, talk, never).trouble, Trouble::Timeout);
        EXPECT_LT(seconds_since(t), 1.5);
        EXPECT_TRUE(child_is_gone());
    }
    fs::remove(folder / "child");
    config.timeout = 60s;
    for (const bool another_game : {false, true}) {
        LlmMind mind(config);
        mind.look(view());
        for (int i = 0; i < 1'000 && read(folder / "child").empty(); ++i) std::this_thread::sleep_for(5ms);
        const auto t = clock_type::now();
        if (another_game) mind.forget_everything();
        else mind.stop();
        EXPECT_TRUE(child_is_gone());
        EXPECT_LT(seconds_since(t), 1.0);
        fs::remove(folder / "child");
    }
}
TEST_F(ProgramTest, AHelperThatOutlivesTheProgramIsEndedToo) {
    install(Who::Claude, std::string("sleep 300 & echo $! > \"$D/child\"\n") + kClaude);
    Program p(config);
    Talk talk;
    const auto t = clock_type::now();
    EXPECT_EQ(p.ask(view(), {}, {}, talk, never).trouble, Trouble::None);
    EXPECT_LT(seconds_since(t), 2);             // it holds the output open
}
TEST_F(ProgramTest, NamesEveryTrouble) {
    using K = Who;
    const struct { K kind; const char* behaviour; Trouble trouble; } cases[] = {
        {K::Claude, "echo garbage", Trouble::Unusable},
        {K::Claude, "echo '{\"is_error\":false,\"result\":\"I would wait.\"}'", Trouble::Unusable},
        {K::Claude, "echo '{\"is_error\":true,\"api_error\":\"no_credential\",\"result\":\"Not logged in\"}'; exit 1", Trouble::Login},
        {K::Claude, "echo '{\"is_error\":true,\"api_error_status\":429,\"result\":\"You have hit your session limit · resets 3pm\"}'; exit 1", Trouble::Limit},
        {K::Claude, "echo 'out of memory' >&2; exit 1", Trouble::Server},
        {K::Claude, "yes 12345678901234567890", Trouble::Unusable},
        {K::Codex, "echo garbage", Trouble::Unusable},
        {K::Codex, "echo 'Error: Not logged in. Run `codex login` or set CODEX_API_KEY.' >&2; exit 1", Trouble::Login},
        {K::Codex, "echo '{\"type\":\"turn.failed\",\"error\":{\"message\":\"You have hit your usage limit. Try again at 5pm.\"}}'; exit 1", Trouble::Limit},
        {K::Codex, "echo '{\"type\":\"turn.failed\",\"error\":{\"message\":\"stream disconnected\"}}'; exit 1", Trouble::Server},
        {K::Command, "echo garbage", Trouble::Unusable},
        {K::Command, "exit 3", Trouble::Server},
    };
    for (const auto& c : cases) {
        SCOPED_TRACE(c.behaviour);
        install(c.kind, c.behaviour);
        config.command = config.program;
        Program p(config);
        Talk talk;
        const Answer a = p.ask(view(), {}, {}, talk, never);
        EXPECT_EQ(int(a.trouble), int(c.trouble)) << a.error;
        EXPECT_FALSE(a.error.empty());
    }
    install(K::Codex, kCodex);
    config.program = "/nowhere/codex";
    EXPECT_EQ(check(config, never).trouble, Trouble::Program);
}
TEST_F(ProgramTest, LimitMakesOneMessageAndALongPause) {
    install(Who::Claude, "echo '{\"is_error\":true,\"result\":\"You have hit your weekly limit\"}'; exit 1");
    std::mutex m;
    std::vector<std::string> said;
    config.long_rest = 200ms;
    LlmMind mind(config, [&](const std::string& who, const std::string& text) { const std::lock_guard lock(m); EXPECT_TRUE(who.empty()); said.push_back(text); });
    for (int i = 0; i < 3; ++i) {
        ASSERT_TRUE(becomes(mind, State::WantsView));
        mind.look(view());
        ASSERT_TRUE(becomes(mind, State::Absent));
    }
    EXPECT_EQ(starts(), 3);
    mind.stop();
    ASSERT_EQ(said.size(), 1u);
    EXPECT_TRUE(said[0].contains("limit of your plan"));
    config.long_rest = 1h;
    LlmMind other(config);
    other.look(view());
    ASSERT_TRUE(becomes(other, State::Absent));
    EXPECT_GT(other.status().rest, 3'500);
}
TEST_F(ProgramTest, TheCheckAsksForTheLoginFirstAndNamesKeys) {
    install(Who::Claude, kClaude);
    config.log = folder / "llm.log";
    ::setenv("ANTHROPIC_API_KEY", "secret-123", 1);
    const Check c = check(config, never);
    ::unsetenv("ANTHROPIC_API_KEY");
    EXPECT_EQ(c.trouble, Trouble::None) << c.error;
    EXPECT_EQ(c.keys, std::vector<std::string>{"ANTHROPIC_API_KEY"});
    EXPECT_EQ(c.context, 16'384);
    EXPECT_EQ(c.read, 4'902);
    EXPECT_TRUE(line(file("args", 1), "--no-session-persistence"));
    std::ofstream(folder / "logged-out");
    EXPECT_EQ(check(config, never).trouble, Trouble::Login);
    EXPECT_EQ(starts(), 1);                     // no question without a login
    const std::string log = read(config.log);
    EXPECT_FALSE(log.contains("secret")); EXPECT_FALSE(log.contains("player@example.com"));
}
TEST_F(ProgramTest, SessionsThatNoSavedGameNeedsAreRemoved) {
    ::setenv("CLAUDE_CONFIG_DIR", (folder / "claude-home").c_str(), 1);
    for (const auto& [kind, behaviour] : {std::pair{Who::Claude, kClaude}, {Who::Codex, kCodex}}) {
        fs::remove(folder / "count");
        install(kind, behaviour);
        std::string project = fs::canonical(folder).string() + "/state/claude";
        std::ranges::replace_if(project, [](char c) { return !std::isalnum(static_cast<unsigned char>(c)); }, '-');
        const fs::path files = folder / "claude-home/projects" / project;
        fs::create_directories(files);
        const auto id = [](int n) { return "0000000" + std::to_string(n) + "-0000-4000-8000-000000000000"; };
        for (int n : {1, 2, 9}) std::ofstream(files / (id(n) + ".jsonl"));
        {
            LlmMind mind(config);
            turn(mind);
            std::ofstream(folder / "saves/save_000.piz.minds") << mind.memory(1);
            turn(mind, 2);
        }
        config.saves = folder / "state/../saves"; // the same one
        Program(config).tidy(never);
        if (kind == Who::Claude) {
            EXPECT_TRUE(fs::exists(files / (id(1) + ".jsonl")));
            EXPECT_FALSE(fs::exists(files / (id(2) + ".jsonl")));
            EXPECT_TRUE(fs::exists(files / (id(9) + ".jsonl"))); // not made by the game
        } else EXPECT_EQ(read(folder / "deleted"), id(2) + "\n");
        EXPECT_TRUE(read(folder / "state/sessions").contains(id(1)));
        EXPECT_FALSE(read(folder / "state/sessions").contains(id(2)));
    }
    ::unsetenv("CLAUDE_CONFIG_DIR");
}
