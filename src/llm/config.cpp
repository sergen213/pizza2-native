#include "llm/config.h"
#include <algorithm>
#include <charconv>
#include <cstdlib>
#include "llm/process.h"

namespace pc2::llm {
std::string full_address(std::string_view text) {
    std::string a(text);
    std::erase_if(a, [](unsigned char c) { return c <= ' ' || c == 127; });
    if (const auto scheme = a.find("://"); scheme == a.npos) a.insert(0, "http://");
    else {
        std::ranges::transform(a.begin(), a.begin() + long(scheme), a.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; });
        if (!a.starts_with("http://") && !a.starts_with("https://")) return {};
    }
    while (a.ends_with('/') && !a.ends_with("://")) a.pop_back();
    for (const std::string_view end : {"/chat/completions", "/models"}) if (a.ends_with(end)) a.resize(a.size() - end.size());
    if (host_of(a).empty()) return {};
    // Services have paths of their own, such as /openai/v1.
    if (a.find('/', a.find("://") + 3) == a.npos) a += "/v1";
    return a;
}
std::string host_of(std::string_view address) {
    if (const auto scheme = address.find("://"); scheme != address.npos) address.remove_prefix(scheme + 3);
    address = address.substr(0, address.find('/'));
    if (const auto at = address.find('@'); at != address.npos) address.remove_prefix(at + 1);
    if (address.starts_with('[')) return std::string(address.substr(0, address.find(']') + 1));
    return std::string(address.substr(0, address.find(':')));
}

const char* name_of(Who k) {
    static constexpr const char* kNames[] = {"model server", "Claude Code", "Codex", "own command"};
    return kNames[int(k)];
}
const char* login_command(Who k) { return k == Who::Claude ? "claude auth login" : k == Who::Codex ? "codex login" : ""; }
bool usable(const Config& c) { return c.kind == Who::Server ? !c.address.empty() : c.kind != Who::Command || !words_of(c.command).empty(); }

Config config_from(const Settings& s, const Paths& paths) {
    Config c;
    c.kind = s.llm_partner == "claude" ? Who::Claude : s.llm_partner == "codex" ? Who::Codex : s.llm_partner == "command" ? Who::Command : Who::Server;
    c.command = s.llm_command;
    c.context = s.llm_context;
    c.folder = paths.state / "opponent";
    c.saves = s.save_dir.empty() ? paths.saves() : s.save_dir;
    c.address = full_address(s.llm_address);
    c.model = c.kind == Who::Claude ? s.llm_claude_model : c.kind == Who::Codex ? s.llm_codex_model : c.kind == Who::Server ? s.llm_model : "";
    c.thinking = s.llm_thinking;
    const char* key = std::getenv("PC2_LLM_KEY");
    c.key = key && *key ? key : s.llm_key;
    std::erase_if(c.key, [](unsigned char ch) { return ch <= ' ' || ch == 127; }); // it becomes a line of the request
    const std::string& list = s.llm_players;
    for (const char *p = list.data(), *end = p + list.size(); p < end;) {
        int number;
        if (const auto r = std::from_chars(p, end, number); r.ec == std::errc{}) { c.players.push_back(number); p = r.ptr; }
        else ++p;
    }
    c.timeout = std::chrono::seconds(s.llm_timeout);
    c.pause = std::chrono::seconds(s.llm_pause);
    c.requests_a_day = s.llm_requests_a_day >= 0 ? s.llm_requests_a_day : c.kind == Who::Server ? 12 : 6;
    c.requests = s.llm_requests;
    c.parallel = s.llm_parallel;
    if (s.llm_log) c.log = paths.state / "logs" / "llm.log";
    return c;
}
} // namespace pc2::llm
