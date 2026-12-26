#pragma once
#include "llm/config.h"
#include "llm/http.h"
#include "llm/prompt.h"

namespace pc2::llm {
struct Answer {
    Trouble trouble = Trouble::None;
    std::string error;                          // for Unusable also meant for the model
    Decision decision;
};

// The conversation with one server; for one thread. Remembers what the server cannot do.
class Server {
public:
    explicit Server(const Config& c) : config_(c), model_(c.model), thinking_(c.thinking) {}
    // One question to the model; more requests only while it is found out what the server understands.
    Answer ask(const sim::MindView&, const Memory&, const std::string& mistake, const std::atomic<bool>& cancelled);
    Reply models(std::vector<std::string>& names, const std::atomic<bool>& cancelled);
    const std::vector<std::string>& ways_to_think() const { return ways_to_think_; } // of the model, when the list of models says so
    Mode mode() const { return mode_; }
    const std::string& model() const { return model_; }
private:
    Reply send(const char* path, const Json* body, const std::atomic<bool>& cancelled);

    const Config& config_;
    Http http_;
    std::string model_, thinking_;
    std::vector<std::string> ways_to_think_;
    Mode mode_ = Mode::Tools;
};
} // namespace pc2::llm
