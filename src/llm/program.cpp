#include "llm/program.h"
#include <algorithm>
#include <cstdlib>
#include <fcntl.h>
#include <format>
#include <fstream>
#include <iterator>
#include <mutex>
#include <sstream>
#include <sys/file.h>
#include <unistd.h>
#include "core/log.h"
#include "llm/server.h"

namespace pc2::llm {
namespace fs = std::filesystem;
namespace {
constexpr int64_t kSession = 16'384;            // the cheapest length for both programs, measured with 22 questions in a row
constexpr const char* kSmallModels[] = {"", "haiku", "gpt-6-luna", ""};

bool has(std::string text, std::initializer_list<std::string_view> words) {
    std::ranges::transform(text, text.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; });
    return std::ranges::any_of(words, [&](std::string_view w) { return text.contains(w); });
}
Trouble trouble_of(const std::string& error) {
    if (has(error, {"not logged in", "/login", "codex login", "log in again", "sign in again", "login expired", "token_expired", "refresh token", "401 unauthorized", "(401)"})) return Trouble::Login;
    if (has(error, {"usage limit", "session limit", "weekly limit", "opus limit", "sonnet limit", "spend limit", "hit your", "credit balance", "quota", "too many requests", "(429)"})) return Trouble::Limit;
    return Trouble::Server;
}
int64_t number(const Json& o, const char* key) { const auto it = o.find(key); return it != o.end() && it->is_number_integer() ? it->get<int64_t>() : 0; }
std::string string_in(const Json& o, const char* key) { const auto it = o.is_object() ? o.find(key) : o.end(); return o.is_object() && it != o.end() && it->is_string() ? it->get<std::string>() : std::string(); }
bool is_id(std::string_view s) { return s.size() == 36 && std::ranges::all_of(s, [](char c) { return c == '-' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); }); }
std::string read_file(const fs::path& p) { std::ifstream in(p, std::ios::binary); return {std::istreambuf_iterator<char>(in), {}}; }
// Files that a program is given: only when they change.
void keep_file(const fs::path& p, const std::string& text) { if (read_file(p) != text) std::ofstream(p, std::ios::binary) << text; }

// Everything of Codex that can do something, and everything that it tells its model about it.
constexpr const char* kCodexOff[] = {
    "sandbox_mode=\"read-only\"", "approval_policy=\"never\"", "web_search=\"disabled\"", "project_doc_max_bytes=0", "history.persistence=\"none\"",
    "skills.include_instructions=false", "skills.bundled.enabled=false", "include_permissions_instructions=false", "include_environment_context=false",
    "include_apps_instructions=false", "include_collaboration_mode_instructions=false", "check_for_update_on_startup=false",
    "features.code_mode_host=false", "features.shell_tool=false", "features.unified_exec=false", "features.apps=false", "features.plugins=false", "features.remote_plugin=false",
    "features.hooks=false", "features.goals=false", "features.memories=false", "features.multi_agent=false", "features.multi_agent_v2=false", "features.tool_suggest=false",
    "features.image_generation=false", "features.view_image=false", "features.computer_use=false", "features.browser_use=false", "features.browser_use_external=false",
    "features.in_app_browser=false", "features.sleep_tool=false", "features.shell_snapshot=false", "features.workspace_dependencies=false",
    "features.skill_mcp_dependency_install=false", "features.model_catalog_in_context=false"};
} // namespace

std::unique_ptr<Partner> make_partner(const Config& c) {
    if (c.kind == Who::Server) return std::make_unique<Server>(c);
    return std::make_unique<Program>(c);
}

Program::Program(const Config& c) : config_(c), words_(words_of(c.command)), model_(c.model) {
    static constexpr const char* kNames[] = {"", "claude", "codex", ""};
    path_ = find_program(!c.program.empty() ? c.program.string() : c.kind != Who::Command ? kNames[int(c.kind)] : words_.empty() ? "" : words_[0]);
    folder_ = c.folder / (c.kind == Who::Command ? "command" : kNames[int(c.kind)]);
    list_ = c.folder / "sessions";
    if (model_.empty() && c.kind != Who::Command) { model_ = kSmallModels[int(c.kind)]; own_choice_ = true; }
    std::error_code ec;
    fs::create_directories(folder_, ec);
    fs::permissions(c.folder, fs::perms::owner_all, ec);
}
int64_t Program::context() const { return config_.kind == Who::Command || config_.once ? 0 : config_.context ? config_.context : kSession; }

Program::Said Program::start(const std::vector<std::string>& arguments, const std::string& input, const std::atomic<bool>& cancelled, bool personal) {
    Said s;
    const auto fail = [&](Trouble t, std::string why) { s.trouble = {t, std::move(why), {}}; return s; };
    if (path_.empty()) return fail(Trouble::Program, config_.kind == Who::Command ? std::format("\"{}\" was not found", words_.empty() ? "" : words_[0]) : std::format("{} is not installed, or not in a usual place", name_of(config_.kind)));
    std::vector<std::string> command{path_.string()};
    command.insert(command.end(), arguments.begin(), arguments.end());
    auto environment = environment_for(path_);
    if (config_.kind == Who::Claude)
        for (const char* v : {"CLAUDE_CODE_DISABLE_AUTO_MEMORY=1", "CLAUDE_CODE_DISABLE_CLAUDE_MDS=1", "CLAUDE_CODE_DISABLE_NONESSENTIAL_TRAFFIC=1", "DISABLE_AUTOUPDATER=1", "CLAUDE_CODE_MAX_RETRIES=2"}) environment.emplace_back(v);
    const auto began = std::chrono::steady_clock::now();
    if (!config_.log.empty()) write_down(config_.log, "start " + path_.string(), input);
    Ran r = run(command, input, folder_, environment, config_.timeout, cancelled);
    static constexpr const char* kEnds[] = {"ended", "was not started", "took too long", "was cancelled", "wrote too much"};
    if (!config_.log.empty()) write_down(config_.log, std::format("{} with code {} after {:.2f} s", kEnds[int(r.end)], r.code, std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count()), personal ? "(not written down)" : r.out + r.err);
    s.text = std::move(r.out);
    switch (r.end) {
    case Ran::End::NotStarted: return fail(Trouble::Program, std::format("{} cannot be started: {}", path_.string(), r.err));
    case Ran::End::Timeout: return fail(Trouble::Timeout, std::format("no answer after {} s", std::chrono::duration_cast<std::chrono::seconds>(config_.timeout).count()));
    case Ran::End::Cancelled: return fail(Trouble::Cancelled, "cancelled");
    case Ran::End::TooLong: return fail(Trouble::Unusable, "the answer is too long");
    case Ran::End::Exited: break;
    }
    if (r.code) {
        // The warnings of Codex come first, so the end counts.
        std::string why = one_line(r.err, 100'000);
        if (why.size() > 300) why.erase(0, why.size() - 300);
        s.trouble = {trouble_of(r.err), why.empty() ? std::format("it ended with code {}", r.code) : why, {}};
    }
    return s;
}

Program::Said Program::decide(const sim::MindView& view, const std::string& question, const std::string& session, bool copy, const std::atomic<bool>& cancelled) {
    const bool keeps = context() > 0;
    const std::string rules = instructions(Mode::Schema, view);
    std::vector<std::string> a;
    if (config_.kind == Who::Command) {
        a.assign(words_.begin() + 1, words_.end());
        return start(a, rules + "\n" + question + "\n", cancelled);
    }
    const std::string schema = strict_schema(view).dump(-1, ' ', false, Json::error_handler_t::replace);
    if (config_.kind == Who::Claude) {
        a = {"-p", "--output-format", "json", "--system-prompt", rules, "--json-schema", schema, "--tools", "", "--strict-mcp-config", "--setting-sources", "",
             "--disable-slash-commands", "--no-chrome", "--effort", config_.thinking.empty() || config_.thinking == "none" ? "low" : config_.thinking};
        if (!model_.empty()) a.insert(a.end(), {"--model", model_});
        if (!keeps) a.emplace_back("--no-session-persistence");
        if (!session.empty()) a.insert(a.end(), {"--resume", session});
        if (!session.empty() && copy) a.emplace_back("--fork-session");
        Said s = start(a, question, cancelled);
        const Json j = Json::parse(s.text, nullptr, false);
        if (s.trouble.trouble != Trouble::None && (s.trouble.trouble != Trouble::Server || !j.is_object())) return s;
        if (!j.is_object()) { s.trouble = {Trouble::Unusable, "The answer was not JSON.", {}}; return s; }
        s.session = string_in(j, "session_id");
        const std::string said = string_in(j, "result");
        const auto failed = j.find("is_error");
        if (failed != j.end() && *failed == true) {
            const int64_t status = number(j, "api_error_status");
            s.trouble = {status == 429 ? Trouble::Limit : status == 401 || status == 403 || string_in(j, "api_error") == "no_credential" ? Trouble::Login : trouble_of(said), one_line(said, 300), {}};
            return s;
        }
        s.trouble = {};
        if (const auto u = j.find("usage"); u != j.end() && u->is_object()) s.trouble.usage = {number(*u, "input_tokens") + number(*u, "cache_creation_input_tokens"), number(*u, "cache_read_input_tokens"), number(*u, "output_tokens")};
        const auto object = j.find("structured_output");
        s.text = object != j.end() && object->is_object() ? object->dump(-1, ' ', false, Json::error_handler_t::replace) : said;
        return s;
    }
    const fs::path files = config_.folder / "codex-files"; // not in the folder where it works
    std::error_code ec;
    fs::create_directories(files, ec);
    keep_file(files / "instructions.txt", rules);
    keep_file(files / "schema.json", schema);
    a = {"exec"};
    if (!session.empty()) a.emplace_back(copy ? "fork" : "resume");
    a.insert(a.end(), {"--json", "--ignore-user-config", "--ignore-rules", "--skip-git-repo-check", "--output-schema", (files / "schema.json").string()});
    if (!keeps) a.emplace_back("--ephemeral");
    if (!model_.empty()) a.insert(a.end(), {"-m", model_});
    for (const char* c : kCodexOff) a.insert(a.end(), {"-c", c});
    a.insert(a.end(), {"-c", "model_instructions_file=" + Json((files / "instructions.txt").string()).dump(), "-c", "model_reasoning_effort=" + Json(config_.thinking.empty() || config_.thinking == "none" ? "low" : config_.thinking).dump()});
    if (!session.empty()) a.push_back(session);
    a.emplace_back("-");
    Said s = start(a, question, cancelled);
    if (s.trouble.trouble != Trouble::None && s.trouble.trouble != Trouble::Server && s.trouble.trouble != Trouble::Login) return s;
    std::string said, error;
    std::istringstream lines(s.text);
    for (std::string line; std::getline(lines, line);) {
        const Json j = Json::parse(line, nullptr, false);
        if (!j.is_object()) continue;
        const std::string type = string_in(j, "type");
        if (type == "thread.started") s.session = string_in(j, "thread_id");
        else if (type == "error") error = string_in(j, "message");
        else if (type == "turn.failed" && j.contains("error")) error = string_in(j["error"], "message");
        else if (type == "item.completed" && j.contains("item") && string_in(j["item"], "type") == "agent_message") said = string_in(j["item"], "text");
        else if (type == "turn.completed" && j.contains("usage") && j["usage"].is_object()) {
            const Json& u = j["usage"];         // of the whole session until now; ask() takes the difference
            s.trouble.usage = {number(u, "input_tokens"), number(u, "cached_input_tokens"), number(u, "output_tokens")};
        }
    }
    if (said.empty() && !error.empty()) s.trouble = {trouble_of(error), one_line(error, 300), {}};
    else if (!said.empty()) s.trouble.trouble = Trouble::None;
    else if (s.trouble.trouble == Trouble::None) s.trouble = {Trouble::Unusable, "There was no answer.", {}};
    s.text = std::move(said);
    return s;
}

Answer Program::ask(const sim::MindView& view, const Memory& memory, const std::string& mistake, Talk& talk, const std::atomic<bool>& cancelled) {
    const std::string with = std::format("{} {} {:016x}", name_of(config_.kind), model_, mark_of(instructions(Mode::Schema, view)));
    Talk next = talk;
    bool goes_on = context() > 0 && !talk.session.empty() && talk.with == with;
    std::string question;
    if (goes_on) {
        question = talk.mistaken && !mistake.empty() ? "" : changes(view, talk.outcomes, next.told) + "\n";
        if (!mistake.empty()) question += complaint(mistake, Mode::Schema);
        goes_on = talk.tokens + tokens_of(question.size()) + 2'000 <= context();
    }
    if (!goes_on) {
        next = {};
        next.with = with;
        question = situation(view, memory, &next.told);
        if (!mistake.empty()) question += "\n" + complaint(mistake, Mode::Schema);
    }
    Said s = decide(view, question, next.session, next.kept, cancelled);
    Answer a = std::move(s.trouble);
    if (!s.session.empty() && is_id(s.session) && s.session != next.session && context() > 0) remember_session(s.session);
    if (a.trouble == Trouble::Cancelled) return a;
    if (a.trouble != Trouble::None) {
        talk = {};                              // nobody knows what the session has now
        if (a.trouble == Trouble::Server && own_choice_ && has(a.error, {"model"})) { // it has another name by now
            log::warn(log::Cat::Simulation, "language model: {}; the program chooses one itself", a.error);
            model_.clear();
            own_choice_ = false;
            return ask(view, memory, mistake, talk, cancelled);
        }
        if (a.trouble == Trouble::Server && goes_on) return ask(view, memory, mistake, talk, cancelled); // the session may be gone
        return a;
    }
    if (config_.kind == Who::Codex) {
        const int64_t input = a.usage.fresh, cached = a.usage.cached, written = a.usage.written;
        a.usage = {input - next.counted - (cached - next.counted_cached), cached - next.counted_cached, written - next.counted_written};
        next.counted = input; next.counted_cached = cached; next.counted_written = written;
    }
    a.decision = read_message({{"content", s.text}}, view);
    next.session = is_id(s.session) ? s.session : "";
    next.kept = false;
    next.tokens = a.usage.fresh + a.usage.cached + a.usage.written;
    take_outcomes(next, a.decision);
    next.mistaken = a.decision.moves.empty();
    if (next.mistaken) { a.trouble = Trouble::Unusable; a.error = a.decision.error; }
    talk = std::move(next);
    return a;
}

Answer Program::ready(const std::atomic<bool>& cancelled) {
    if (config_.kind == Who::Command) return path_.empty() ? start({}, {}, cancelled).trouble : Answer{};
    // The programs answer this themselves, without a request. What they print may have the address of the player, so it is not passed on.
    const Said s = start(config_.kind == Who::Claude ? std::vector<std::string>{"auth", "status"} : std::vector<std::string>{"login", "status"}, {}, cancelled, true);
    if (s.trouble.trouble == Trouble::Program || s.trouble.trouble == Trouble::Cancelled || s.trouble.trouble == Trouble::Timeout) return s.trouble;
    if (s.trouble.trouble != Trouble::None) return {Trouble::Login, std::format("You are not logged in to {}", name_of(config_.kind)), {}};
    return {};
}
std::vector<std::string> Program::warnings() const {
    std::vector<std::string> out;
    const auto look = [&](std::initializer_list<const char*> names) { for (const char* n : names) if (const char* v = std::getenv(n); v && *v) out.emplace_back(n); };
    if (config_.kind == Who::Claude) look({"ANTHROPIC_API_KEY", "ANTHROPIC_AUTH_TOKEN"});
    if (config_.kind == Who::Codex) look({"CODEX_API_KEY", "OPENAI_API_KEY"});
    return out;
}

// ---- the sessions ----
// The game writes down which ones it has made: "claude ID FOLDER OF THE SAVED GAMES".
std::mutex g_list;

void Program::remember_session(const std::string& id) {
    const std::lock_guard lock(g_list);
    const int fd = ::open(list_.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
    if (fd < 0) return;
    const std::string line = std::format("{} {} {}\n", folder_.filename().string(), id, fs::absolute(config_.saves).string());
    [[maybe_unused]] const ssize_t written = ::write(fd, line.data(), line.size());
    ::close(fd);
}
void Program::tidy(const std::atomic<bool>& cancelled) {
    std::error_code ec;
    if (config_.kind == Who::Command || path_.empty() || !fs::is_directory(config_.saves, ec)) return;
    std::string needed;                         // everything that is remembered beside saved games
    for (fs::recursive_directory_iterator f(config_.saves, ec), end; !ec && f != end; f.increment(ec)) if (f->path().extension() == ".minds") needed += read_file(f->path());
    if (ec) return;
    const std::string mine = folder_.filename().string();
    const fs::path mine_saves = fs::weakly_canonical(config_.saves, ec);
    std::vector<std::string> removed;
    std::istringstream lines(read_file(list_));
    for (std::string line; !cancelled && std::getline(lines, line);) {
        std::istringstream in(line);
        std::string program, id, saves;
        in >> program >> id;
        std::getline(in >> std::ws, saves);
        if (!is_id(id) || program != mine || fs::weakly_canonical(saves, ec) != mine_saves || needed.contains(id)) continue;
        if (config_.kind == Who::Codex) start({"delete", "--force", id}, {}, cancelled);
        else {                                  // Claude Code has no command for one session: documented place, own folder, own id
            const char *own = std::getenv("CLAUDE_CONFIG_DIR"), *home = std::getenv("HOME");
            std::string project = fs::weakly_canonical(folder_, ec).string();
            std::ranges::replace_if(project, [](char c) { return !((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')); }, '-');
            fs::remove((own && *own ? fs::path(own) : fs::path(home ? home : "") / ".claude") / "projects" / project / (id + ".jsonl"), ec);
        }
        removed.push_back(line);
    }
    if (removed.empty()) return;
    const std::lock_guard lock(g_list);         // there may be new ones by now
    std::string rest;
    std::istringstream again(read_file(list_));
    for (std::string line; std::getline(again, line);) if (!std::ranges::contains(removed, line)) rest += line + "\n";
    const fs::path fresh = list_.string() + ".new";
    std::ofstream(fresh, std::ios::binary) << rest;
    fs::rename(fresh, list_, ec);
}
} // namespace pc2::llm
