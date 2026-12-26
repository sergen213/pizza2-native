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
            if (r.path.ends_with("/models")) { out.body = models; out.status = models_status; }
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
inline Response no_tools(const Request& r) { // like Ollama with a model that has no tools
    if (json::parse(r.body).contains("tools")) return {400, R"({"error":{"message":"registry.ollama.ai/library/small-model does not support tools","type":"api_error"}})"};
    return {200, text(R"({"moves":[{"move":"set_prices","percent":90}],"say":"Ha!"})")};
}
inline const std::map<std::string, FakeServer::Handler>& ways() {
    static const std::map<std::string, FakeServer::Handler> all{
        {"good", good},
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
