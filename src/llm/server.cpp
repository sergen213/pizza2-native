#include "llm/server.h"
#include <algorithm>
#include <ctime>
#include <fcntl.h>
#include <format>
#include <unistd.h>

namespace pc2::llm {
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
int64_t tokens_of(size_t bytes) { return int64_t(bytes * 2 / 5); } // numbers need more than words; measured: 2.75 bytes for each
void take_outcomes(Talk& t, const Decision& d) {
    t.outcomes.clear();
    for (const auto& result : d.results) t.outcomes.push_back({{}, {}, result});
    for (const auto& m : d.moves) if (m.call >= 0) t.outcomes[size_t(m.call)].move = m.text;
}

namespace {
constexpr int64_t kUnknownContext = 8'192, kMostContext = 131'072; // of servers that do not say it; without a wish of the player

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

int64_t Server::context() const {
    if (config_.context) return reported_ ? std::min(config_.context, reported_) : config_.context;
    return reported_ ? std::min(reported_, kMostContext) : kUnknownContext;
}

Reply Server::send(const std::string& url, const Json* body, const std::atomic<bool>& cancelled) {
    if (config_.address.empty()) return {Trouble::Address, 0, {}, "there is no usable address"};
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
    Reply r = send(config_.address + "/models", nullptr, cancelled);
    if (r.trouble != Trouble::None) return r;
    const Json j = Json::parse(r.body, nullptr, false);
    const auto list = j.is_object() ? j.find("data") : j.end();
    if (!j.is_object() || list == j.end() || !list->is_array()) { r.trouble = Trouble::Unusable; r.error = "this is not the list of models that an OpenAI-style server gives"; return r; }
    for (const auto& m : *list)
        if (const auto id = m.is_object() ? m.find("id") : m.end(); m.is_object() && id != m.end() && id->is_string()) names.push_back(id->get<std::string>());
    for (const auto& m : *list) {
        if (!m.is_object() || m.value("id", Json()) != (model_.empty() ? names.empty() ? "" : names.front() : model_)) continue;
        // OpenRouter and others; vLLM; llama.cpp
        for (const char* key : {"context_length", "max_model_len", "n_ctx"}) if (!reported_) reported_ = m.value(key, Json()).is_number_integer() ? m[key].get<int64_t>() : 0;
        if (const auto meta = m.find("meta"); !reported_ && meta != m.end() && meta->is_object() && meta->value("n_ctx", Json()).is_number_integer()) reported_ = (*meta)["n_ctx"].get<int64_t>();
        const auto reasoning = m.find("reasoning");
        if (reasoning == m.end() || !reasoning->is_object()) continue;
        ways_to_think_.clear();
        for (const auto& e : reasoning->value("supported_efforts", Json::array())) if (e.is_string()) ways_to_think_.push_back(e.get<std::string>());
    }
    if (names.empty()) { r.trouble = Trouble::NoModel; r.error = "the server has no model loaded"; }
    return r;
}

// Ollama cuts the beginning off without a word when a question is too long, so what cannot be found out is taken as small.
void Server::find_context(const std::atomic<bool>& cancelled) {
    if (reported_ || looks_ >= 2) return;       // Ollama knows it only when the model is loaded: after the first answer
    if (!looks_++) {
        std::vector<std::string> names;
        const Trouble t = models(names, cancelled).trouble;
        if (t != Trouble::None && t != Trouble::Refused && t != Trouble::Server) looks_ = 0; // nobody is there
        if (reported_ || !looks_) return;
    }
    const std::string root = config_.address.ends_with("/v1") ? config_.address.substr(0, config_.address.size() - 3) : config_.address;
    const auto look = [&](const char* path) { const Reply r = send(root + path, nullptr, cancelled); return r.trouble == Trouble::None ? Json::parse(r.body, nullptr, false) : Json(); };
    const auto number = [](const Json& j, const char* key) { const auto it = j.is_object() ? j.find(key) : j.end(); return j.is_object() && it != j.end() && it->is_number_integer() ? it->get<int64_t>() : int64_t(0); };
    if (const Json props = look("/props"); props.is_object() && props.contains("default_generation_settings")) reported_ = number(props["default_generation_settings"], "n_ctx"); // llama.cpp
    if (reported_) return;
    if (const Json loaded = look("/api/ps"); loaded.is_object() && loaded.contains("models") && loaded["models"].is_array()) // Ollama
        for (const auto& m : loaded["models"]) if (m.is_object() && (m.value("name", Json()) == model_ || m.value("model", Json()) == model_ || m.value("name", Json()) == model_ + ":latest")) reported_ = number(m, "context_length");
    if (reported_) return;
    if (const Json all = look("/api/v0/models"); all.is_object() && all.contains("data") && all["data"].is_array()) // LM Studio
        for (const auto& m : all["data"]) if (m.is_object() && m.value("id", Json()) == model_) reported_ = number(m, "loaded_context_length");
}

Answer Server::ask(const sim::MindView& view, const Memory& memory, const std::string& mistake, Talk& talk, const std::atomic<bool>& cancelled) {
    if (model_.empty()) {
        std::vector<std::string> names;
        if (Reply r = models(names, cancelled); r.trouble != Trouble::None) return {r.trouble, std::move(r.error), {}};
        model_ = names.front();
    }
    find_context(cancelled);
    Reply r;
    Talk next;                                  // the talk if this question is answered
    for (;;) {
        Json body = {{"model", model_}, {"messages", Json::array({{{"role", "system"}, {"content", instructions(mode_, view)}}})}};
        if (mode_ == Mode::Tools) {
            body["tools"] = tools(view);
            body["tool_choice"] = "auto";
            body["parallel_tool_calls"] = true; // llama.cpp allows only one without it
        } else if (mode_ == Mode::Schema) body["response_format"] = {{"type", "json_schema"}, {"json_schema", {{"name", "moves"}, {"schema", answer_schema(view)}}}};
        const std::string with = std::format("{} {:016x}", model_, mark_of(body.dump(-1, ' ', false, Json::error_handler_t::replace)));
        const int64_t room = std::clamp<int64_t>(context() / 4, 1'024, 8'192); // for the answer, with the thoughts of models that think

        const auto add_question = [&](std::string text) {
            if (!mistake.empty()) text += "\n" + complaint(mistake, mode_);
            next.messages.push_back({{"role", "user"}, {"content", std::move(text)}});
        };
        next = talk;
        bool goes_on = !config_.once && talk.begun() && talk.with == with;
        if (goes_on) {
            size_t added = 0;
            for (const auto& o : talk.outcomes)
                if (!o.id.empty()) { next.messages.push_back({{"role", "tool"}, {"tool_call_id", o.id}, {"content", o.result.empty() ? "ok" : o.result}}); added += 40 + o.result.size(); }
            std::string text = changes(view, talk.outcomes, next.told);
            added += text.size();
            goes_on = talk.tokens + tokens_of(added) + room <= context();
            if (goes_on) add_question(std::move(text));
        }
        if (!goes_on) {
            next = {};
            next.with = with;
            add_question(situation(view, memory, &next.told));
        }
        for (const auto& m : next.messages) body["messages"].push_back(m);
        body["max_tokens"] = room;
        body["stream"] = false;
        if (!thinking_.empty()) body["reasoning_effort"] = thinking_;
        r = send(config_.address + "/chat/completions", &body, cancelled);
        if (r.trouble != Trouble::Refused && r.trouble != Trouble::Server) break;   // some servers call an unknown field an error of their own
        if (!thinking_.empty() && mentions(r.body, {"reasoning", "effort", "think"})) thinking_.clear();
        else if (mode_ == Mode::Tools && mentions(r.body, {"tool", "function", "jinja"})) mode_ = Mode::Schema;
        else if (mode_ == Mode::Schema && mentions(r.body, {"response_format", "schema", "json", "grammar"})) mode_ = Mode::Text;
        else if (goes_on) talk = {};            // perhaps the talk is what it does not like: too long, or a template with rules of its own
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
    if (const auto u = j.find("usage"); u != j.end() && u->is_object()) {
        const auto number = [](const Json& o, const char* key) { const auto it = o.find(key); return it != o.end() && it->is_number_integer() ? it->get<int64_t>() : int64_t(0); };
        a.usage = {number(*u, "prompt_tokens"), 0, number(*u, "completion_tokens")};
        if (const auto d = u->find("prompt_tokens_details"); d != u->end() && d->is_object()) a.usage.cached = number(*d, "cached_tokens");
        a.usage.fresh -= a.usage.cached;
    }
    a.decision = read_message(*message, view);
    if (a.decision.moves.empty()) { a.error = (cut ? "Your answer was too long and was cut off. " : "") + a.decision.error; return a; }
    a.trouble = Trouble::None;

    // What it said becomes part of the talk, without its thoughts: templates leave out those of earlier answers.
    take_outcomes(next, a.decision);
    const auto content = message->find("content");
    Json said = {{"role", "assistant"}, {"content", content != message->end() && content->is_string() ? without_thoughts(content->get<std::string>()) : ""}};
    if (!a.decision.as_text) {
        Json all = Json::array();
        for (const auto& c : (*message)["tool_calls"]) {
            if (!c.is_object() || !c.contains("function") || !c["function"].is_object()) continue;
            const Json& f = c["function"];
            const Json arguments = f.value("arguments", Json::object());
            const std::string id = std::format("call_{}_{}", next.messages.size(), all.size()); // those of servers are sometimes missing, or all the same
            next.outcomes[all.size()].id = id;
            all.push_back({{"id", id}, {"type", "function"}, {"function", {{"name", f.value("name", "")}, {"arguments", arguments.is_string() ? arguments : Json(arguments.dump())}}}});
        }
        said["tool_calls"] = std::move(all);
    }
    next.messages.push_back(std::move(said));
    next.tokens = a.usage.fresh + a.usage.cached + a.usage.written;
    if (!next.tokens) {
        size_t bytes = 6'000;                   // instructions and tools
        for (const auto& m : next.messages) bytes += m.dump(-1, ' ', false, Json::error_handler_t::replace).size();
        next.tokens = tokens_of(bytes);
    }
    talk = std::move(next);
    find_context(cancelled);
    return a;
}
} // namespace pc2::llm
