#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <string>

namespace pc2::llm {
enum class Trouble {
    None,
    Address,        // it is not one
    Connection,     // nobody answers there, or he hung up
    Certificate,    // of the server: this computer does not trust it, or trusts nobody because it has no list of authorities
    Encryption,     // https:// to a server without it
    Timeout,
    Key,            // the server wants one, or another one
    Refused,        // the server says that the request is wrong
    Server,         // the server says that something is wrong with itself
    NoModel,        // the server offers none
    Unusable,       // an answer that is not a move
    Program,        // it is not installed, or cannot be started
    Login,          // the player has to log in, in the program itself
    Limit,          // the plan of the player has no more for now
    Cancelled,
};

struct Reply {
    Trouble trouble = Trouble::None;
    int status = 0;
    std::string body, error;
};

// One request at a time, on the thread of the caller. The connection stays open for the next one.
class Http {
public:
    Http();
    ~Http();
    Http(const Http&) = delete;
    // body: null for GET. Returns within a fraction of a second after `cancelled` was set.
    Reply request(const std::string& url, const std::string* body, const std::string& key, std::chrono::milliseconds timeout, const std::atomic<bool>& cancelled);
    // GET of a large file, from this byte on; a server that cannot do that answers with status 200 and all of it. Only https, also behind redirects.
    // receive gets the status and the next bytes, and ends the transfer with false (Unusable). A server that sends nothing for 30 s has gone (Timeout).
    // certificates: a file with authorities instead of those of this computer; empty except in tests, which have a server of their own.
    using Receive = std::function<bool(int status, const char* data, size_t size)>;
    Reply fetch(const std::string& url, uint64_t from, const std::string& certificates, const Receive& receive, const std::atomic<bool>& cancelled);
private:
    void prepare(const std::string& url, const char* protocols);
    Reply run(const std::atomic<bool>& cancelled);
    std::string why_;
    void* multi_;
    void* easy_;
};
} // namespace pc2::llm
