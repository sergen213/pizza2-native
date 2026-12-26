#pragma once
#include <atomic>
#include <chrono>
#include <string>

namespace pc2::llm {
enum class Trouble {
    None,
    Address,        // it is not one
    Connection,     // nobody answers there, or he hung up
    Timeout,
    Refused,        // the server answered with an error
    NoModel,        // the server offers none
    Unusable,       // an answer that is not a move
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
private:
    void* multi_;
    void* easy_;
};
} // namespace pc2::llm
