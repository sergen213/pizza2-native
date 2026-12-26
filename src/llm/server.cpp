#include "llm/server.h"
#include <algorithm>
#include <ctime>
#include <fcntl.h>
#include <format>
#include <unistd.h>

namespace pc2::llm {
namespace {
// Whole entries, also from several threads. Only the user may read them.
void write_down(const std::filesystem::path& file, std::string_view what, std::string_view text) {
    const int fd = ::open(file.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
    if (fd < 0) return;
    const time_t now = time(nullptr);
    tm t;
    localtime_r(&now, &t);
    const std::string entry = std::format("---- {:02}:{:02}:{:02} {}\n{}\n", t.tm_hour, t.tm_min, t.tm_sec, what, text);
    [[maybe_unused]] const ssize_t written = ::write(fd, entry.data(), entry.size());
    ::close(fd);
}
// Servers put it into {"error": {"message": ...}}, {"error": ...}, {"message": ...} or {"detail": ...}.
std::string complaint(const std::string& body) {
    if (body.find_first_not_of(" \t\r\n") == body.find('<') && !body.empty()) return "a web page and not an answer of an OpenAI-style server";
    const Json j = Json::parse(body, nullptr, false);
    const Json* at = &j;
    for (const char* key : {"error", "message", "detail"})
        if (at->is_object() && at->contains(key)) at = &(*at)[key];
    const auto* text = at->get_ptr<const std::string*>();
    return one_line(text ? *text : body, 300);
}
bool mentions(std::string text, std::initializer_list<std::string_view> words) {
    std::ranges::transform(text, text.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; });
    return std::ranges::any_of(words, [&](std::string_view w) { return text.contains(w); });
}
} // namespace

Reply Server::send(const char* path, const Json* body, const std::atomic<bool>& cancelled) {
    if (config_.address.empty()) return {Trouble::Address, 0, {}, "there is no usable address"};
    const std::string url = config_.address + path;
    const std::string text = body ? body->dump(-1, ' ', false, Json::error_handler_t::replace) : std::string();
    if (!config_.log.empty()) write_down(config_.log, body ? "POST " + url : "GET " + url, text);
    const auto began = std::chrono::steady_clock::now();
    Reply r = http_.request(url, body ? &text : nullptr, config_.key, config_.timeout, cancelled);
    if (!config_.key.empty()) // some servers repeat it in their complaint
        for (size_t at; (at = r.body.find(config_.key)) != r.body.npos;) r.body.replace(at, config_.key.size(), "(key)");
    if (!config_.log.empty()) write_down(config_.log, r.trouble == Trouble::None ? std::format("answer {} after {:.2f} s", r.status, std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count()) : "no answer: " + r.error, r.body);
    if (r.trouble == Trouble::None && (r.status < 200 || r.status > 299)) {
        r.trouble = r.status == 401 || r.status == 403 ? Trouble::Key : r.status >= 500 ? Trouble::Server : Trouble::Refused;
        r.error = std::format("HTTP {}: {}", r.status, complaint(r.body));
    }
    return r;
}

Reply Server::models(std::vector<std::string>& names, const std::atomic<bool>& cancelled) {
    Reply r = send("/models", nullptr, cancelled);
    if (r.trouble != Trouble::None) return r;
    const Json j = Json::parse(r.body, nullptr, false);
    const auto list = j.is_object() ? j.find("data") : j.end();
    if (!j.is_object() || list == j.end() || !list->is_array()) { r.trouble = Trouble::Unusable; r.error = "this is not the list of models that an OpenAI-style server gives"; return r; }
    for (const auto& m : *list)
        if (const auto id = m.is_object() ? m.find("id") : m.end(); m.is_object() && id != m.end() && id->is_string()) names.push_back(id->get<std::string>());
    for (const auto& m : *list) {
        if (!m.is_object() || m.value("id", Json()) != (model_.empty() ? names.empty() ? "" : names.front() : model_)) continue;
        const auto reasoning = m.find("reasoning");
        if (reasoning == m.end() || !reasoning->is_object()) continue;
        ways_to_think_.clear();
        for (const auto& e : reasoning->value("supported_efforts", Json::array())) if (e.is_string()) ways_to_think_.push_back(e.get<std::string>());
    }
    if (names.empty()) { r.trouble = Trouble::NoModel; r.error = "the server has no model loaded"; }
    return r;
}

Answer Server::ask(const sim::MindView& view, const Memory& memory, const std::string& mistake, const std::atomic<bool>& cancelled) {
    if (model_.empty()) {
        std::vector<std::string> names;
        if (Reply r = models(names, cancelled); r.trouble != Trouble::None) return {r.trouble, std::move(r.error), {}};
        model_ = names.front();
    }
    Reply r;
    for (;;) {
        Json body = request(mode_, model_, view, memory, mistake);
        if (!thinking_.empty()) body["reasoning_effort"] = thinking_;
        r = send("/chat/completions", &body, cancelled);
        if (r.trouble != Trouble::Refused && r.trouble != Trouble::Server) break;   // some servers call an unknown field an error of their own
        if (!thinking_.empty() && mentions(r.body, {"reasoning", "effort", "think"})) thinking_.clear();
        else if (mode_ == Mode::Tools && mentions(r.body, {"tool", "function", "jinja"})) mode_ = Mode::Schema;
        else if (mode_ == Mode::Schema && mentions(r.body, {"response_format", "schema", "json", "grammar"})) mode_ = Mode::Text;
        else break;
    }
    if (r.trouble != Trouble::None) return {r.trouble, std::move(r.error), {}};

    Answer a{Trouble::Unusable, {}, {}};
    const Json j = Json::parse(r.body, nullptr, false);
    const Json* message = nullptr;
    bool cut = false;
    if (j.is_object() && j.contains("choices") && j["choices"].is_array() && !j["choices"].empty() && j["choices"][0].is_object()) {
        const Json& choice = j["choices"][0];
        if (choice.contains("message") && choice["message"].is_object()) message = &choice["message"];
        cut = choice.contains("finish_reason") && choice["finish_reason"] == "length";
    }
    if (!message) { a.error = "The answer was not valid JSON of a chat completion."; return a; }
    a.decision = read_message(*message, view);
    if (!a.decision.moves.empty()) a.trouble = Trouble::None;
    else a.error = (cut ? "Your answer was too long and was cut off. " : "") + a.decision.error;
    return a;
}
} // namespace pc2::llm
