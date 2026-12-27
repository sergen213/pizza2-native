#pragma once
// A server like Ollama or llama.cpp on a port of this computer, without a model. It gives the answer that the test wants.
#include <arpa/inet.h>
#include <atomic>
#include <chrono>
#include <functional>
#include <map>
#include <mutex>
#include <nlohmann/json.hpp>
#include <poll.h>
#include <sstream>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace pc2::llm::test {
using nlohmann::json;
using std::chrono::milliseconds;

struct Request { std::string method, path, headers, body; };
struct Response {
    int status = 200;
    std::string body;
    milliseconds delay{0};
    enum class End { Answer, HangUp, Silence } end = End::Answer;
};

inline json call(const std::string& name, const json& arguments) { return {{"id", "1"}, {"type", "function"}, {"function", {{"name", name}, {"arguments", arguments.dump()}}}}; }
inline std::string answer(json message) {
    message["role"] = "assistant";
    return json{{"id", "x"}, {"object", "chat.completion"}, {"choices", {{{"index", 0}, {"finish_reason", "stop"}, {"message", std::move(message)}}}}}.dump();
}
inline std::string calls(std::vector<json> all) { return answer({{"content", nullptr}, {"tool_calls", std::move(all)}}); }
inline std::string text(const std::string& content) { return answer({{"content", content}}); }

class FakeServer {
public:
    using Handler = std::function<Response(const Request&)>; // for everything but the list of models; called by several threads
    explicit FakeServer(Handler h, int port = 0, bool everywhere = false) : handler_(std::move(h)) {
        socket_ = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
        const int yes = 1;
        ::setsockopt(socket_, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(uint16_t(port));
        a.sin_addr.s_addr = htonl(everywhere ? INADDR_ANY : INADDR_LOOPBACK);
        socklen_t size = sizeof a;
        ok_ = ::bind(socket_, reinterpret_cast<sockaddr*>(&a), size) == 0 && ::listen(socket_, 16) == 0 && ::getsockname(socket_, reinterpret_cast<sockaddr*>(&a), &size) == 0;
        port_ = ntohs(a.sin_port);
        listener_ = std::thread([this] { listen(); });
    }
    ~FakeServer() {
        stop_ = true;
        listener_.join();
        for (auto& t : connections_) t.join();
        ::close(socket_);
    }
    bool ok() const { return ok_; }
    std::string address() const { return "127.0.0.1:" + std::to_string(port_); }
    std::vector<Request> requests() const { const std::lock_guard lock(mutex_); return requests_; } // without those for the list of models
    size_t count() const { const std::lock_guard lock(mutex_); return requests_.size(); }
    int most_at_once() const { return most_; }
    std::string models = R"({"object":"list","data":[{"id":"small-model"},{"id":"big-model"}]})";
    int models_status = 200;
    std::map<std::string, std::string> pages;   // what else can be read, such as /props; not counted

private:
    bool readable(int fd) { // false: stopped
        pollfd p{fd, POLLIN, 0};
        while (!stop_) if (::poll(&p, 1, 10) > 0) return true;
        return false;
    }
    void listen() {
        while (readable(socket_))
            if (const int fd = ::accept4(socket_, nullptr, nullptr, SOCK_CLOEXEC); fd >= 0) connections_.emplace_back([this, fd] { serve(fd); ::close(fd); });
    }
    void serve(int fd) {
        std::string in;
        const auto more = [&] {
            char part[8192];
            if (!readable(fd)) return false;
            const ssize_t n = ::recv(fd, part, sizeof part, 0);
            if (n > 0) in.append(part, size_t(n));
            return n > 0;
        };
        for (;;) {
            size_t head;
            while ((head = in.find("\r\n\r\n")) == in.npos) if (!more()) return;
            Request r;
            r.method = in.substr(0, in.find(' '));
            r.path = in.substr(r.method.size() + 1, in.find(' ', r.method.size() + 1) - r.method.size() - 1);
            r.headers = in.substr(0, head);
            size_t length = 0;
            if (const auto at = r.headers.find("Content-Length: "); at != r.headers.npos) length = std::stoul(r.headers.substr(at + 16));
            while (in.size() < head + 4 + length) if (!more()) return;
            r.body = in.substr(head + 4, length);
            in.erase(0, head + 4 + length);

            Response out;
            if (const auto p = pages.find(r.path); p != pages.end()) out.body = p->second;
            else if (r.path.ends_with("/models")) { out.body = models; out.status = models_status; }
            else if (r.method == "GET") out.status = 404;
            else {
                { const std::lock_guard lock(mutex_); requests_.push_back(r); }
                const int now = ++at_once_;
                for (int before = most_; before < now && !most_.compare_exchange_weak(before, now);) {}
                out = handler_(r);
                for (auto left = out.delay; left.count() > 0 && !stop_; left -= milliseconds(5)) std::this_thread::sleep_for(milliseconds(5));
                --at_once_;
            }
            if (out.end == Response::End::Silence) { while (more()) {} return; }
            if (out.end == Response::End::HangUp) return;
            const std::string all = "HTTP/1.1 " + std::to_string(out.status) + " X\r\nContent-Type: application/json\r\nContent-Length: " + std::to_string(out.body.size()) + "\r\n\r\n" + out.body;
            if (::send(fd, all.data(), all.size(), MSG_NOSIGNAL) < 0) return;
        }
    }

    Handler handler_;
    int socket_ = -1, port_ = 0;
    bool ok_ = false;
    std::atomic<bool> stop_ = false;
    std::atomic<int> at_once_ = 0, most_ = 0;
    mutable std::mutex mutex_;
    std::vector<Request> requests_;
    std::thread listener_;
    std::vector<std::thread> connections_;
};

// ---- ways to behave ----
// What the model was told, the newest last.
inline std::string all_questions(const json& body) {
    std::string out;
    for (const auto& m : body["messages"]) if (m["role"] == "user") out += "\n\n" + m["content"].get<std::string>();
    return out;
}
inline Response good(const Request& r) {
    const json body = json::parse(r.body, nullptr, false);
    std::vector<json> out;
    for (const auto& t : body.value("tools", json::array())) {
        const std::string name = t["function"]["name"];
        if (name == "set_prices") out.push_back(call(name, {{"percent", 95}}));
        if (name == "wait") out.push_back(call(name, {{"hours", 3}}));
    }
    out.push_back(call("say", {{"text", "My oven is hotter than yours!"}}));
    out.push_back(call("remember", {{"text", "prices are low now"}}));
    return {200, calls(out)};
}
// Plays by simple rules and knows only the text of the request: it opens restaurants, sets prices, advertises, builds, and harms the USER.
inline Response player(const Request& r) {
    const json body = json::parse(r.body, nullptr, false);
    const std::string state = all_questions(body), possible = state.substr(state.rfind("\nPossible now: "), 1000), now = possible.substr(0, possible.find('\n', 1));
    std::map<std::string, json> can;            // name of the tool -> its parameters
    for (const auto& t : body.value("tools", json::array())) can[t["function"]["name"]] = t["function"]["parameters"]["properties"];
    std::erase_if(can, [&](const auto& c) { return !now.contains(c.first); });
    // The lines between a heading and the next empty line, cut at the semicolons.
    const auto section = [&](const std::string& heading) {
        std::vector<std::vector<std::string>> out;
        size_t at = state.rfind("\n" + heading);
        if (at == state.npos) return out;
        std::istringstream in(state.substr(at + 1, state.find("\n\n", at + 1) - at - 1));
        std::string line;
        std::getline(in, line);
        while (std::getline(in, line)) {
            std::istringstream fields(line);
            for (out.emplace_back(); std::getline(fields >> std::ws, line, ';');) out.back().push_back(line);
        }
        return out;
    };
    const auto number_after = [](const std::string& text, const std::string& word) { const auto at = text.rfind(word); return at == text.npos ? 0 : std::atoi(text.c_str() + at + word.size()); };
    const auto own = section("Your restaurants"), sites = section("Sites"), others = section("Other companies");
    const int money = number_after(state, "\nMoney ");
    std::vector<json> out;
    if (can.contains("open_restaurant") && own.size() < 6)
        for (const auto& s : sites) {
            const int rent = number_after(s.at(2), "rent "), price = number_after(s.at(2), "buy ");
            if (rent * 3 + price > money * 3 / 4) continue;
            out.push_back(call("open_restaurant", {{"site", std::atoi(s[0].c_str())}}));
            break;
        }
    for (const auto& p : own)
        if (out.size() < 2 && !p.back().contains("being built")) {
            if (std::atoi(p.at(5).c_str()) != 90) { out.push_back(call("set_prices", {{"restaurant", std::atoi(p[0].c_str())}, {"percent", 90}})); break; }
        }
    if (can.contains("advertise") && !own.empty() && !own[0].back().contains("being") && !state.contains("advertising 500 a day")) out.push_back(call("advertise", {{"restaurant", std::atoi(own[0][0].c_str())}, {"money", 500}}));
    if (can.contains("sabotage"))
        for (bool users = false; const auto& o : others) {
            if (o[0].starts_with("USER:")) { users = true; continue; }
            if (!users) continue;
            if (std::atoi(o[0].c_str()) > 0) out.push_back(call("sabotage", {{"restaurant", std::atoi(o[0].c_str())}, {"kind", now.substr(now.rfind(", ") + 2, now.rfind('.') - now.rfind(", ") - 2)}}));
            break;
        }
    if (can.contains("build_headquarters") && money > 150'000) out.push_back(call("build_headquarters", json::object()));
    if (out.size() < 4) out.push_back(call("wait", {{"hours", 1}}));
    out.push_back(call("say", {{"text", "I have " + std::to_string(own.size()) + " restaurants. And you?"}}));
    out.push_back(call("remember", {{"text", "I had " + std::to_string(own.size()) + " restaurants"}}));
    return {200, calls(out)};
}
// Opens the first site when there is no restaurant, and does nothing else: what the daily business alone comes to.
inline Response idle(const Request& r) {
    const std::string state = all_questions(json::parse(r.body));
    const size_t sites = state.find("\nSites");
    if (state.rfind("You have no restaurant yet") + 1 > state.rfind("Your restaurants (") + 1 && sites != state.npos) return {200, calls({call("open_restaurant", {{"site", std::atoi(state.c_str() + state.find('\n', sites + 1) + 1)}})})};
    return {200, calls({call("wait", {{"hours", 12}})})};
}
inline Response no_tools(const Request& r) { // like Ollama with a model that has no tools
    if (json::parse(r.body).contains("tools")) return {400, R"({"error":{"message":"registry.ollama.ai/library/small-model does not support tools","type":"api_error"}})"};
    return {200, text(R"({"moves":[{"move":"set_prices","percent":90}],"say":"Ha!"})")};
}
inline const std::map<std::string, FakeServer::Handler>& ways() {
    static const std::map<std::string, FakeServer::Handler> all{
        {"good", good},
        {"player", player},
        {"idle", idle},
        {"slow", [](const Request& r) { Response a = good(r); a.delay = milliseconds(5000); return a; }},
        {"broken_json", [](const Request&) { return Response{200, R"({"choices":[{"message":{"content")"}; }},
        {"wrong_arguments", [](const Request&) { return Response{200, calls({call("set_prices", {{"percent", "very cheap"}})})}; }},
        {"unknown_tool", [](const Request&) { return Response{200, calls({call("fly_to_mars", {{"when", "now"}})})}; }},
        {"no_call", [](const Request&) { return Response{200, text("I think I should lower my prices.")}; }},
        {"call_in_content", [](const Request&) { return Response{200, text("<think>Maybe {\"name\":\"wait\"}?</think>\n```json\n{\"name\": \"set_prices\", \"arguments\": {\"percent\": 80}}\n```")}; }},
        {"no_tools", no_tools},
        {"error_500", [](const Request&) { return Response{500, R"({"error":"out of memory"})"}; }},
        {"hangs_up", [](const Request&) { return Response{200, {}, milliseconds(0), Response::End::HangUp}; }},
        {"silent", [](const Request&) { return Response{200, {}, milliseconds(0), Response::End::Silence}; }},
    };
    return all;
}
} // namespace pc2::llm::test
