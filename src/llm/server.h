#pragma once
#include "llm/partner.h"

namespace pc2::llm {
// Remembers what the server cannot do. It keeps no conversation, so every question sends all of it, with the same beginning: then the server goes on
// from what it has read before.
class Server final : public Partner {
public:
    explicit Server(const Config& c) : config_(c), model_(c.model), thinking_(c.thinking) {}
    Answer ask(const sim::MindView&, const Memory&, const std::string& mistake, Talk&, const std::atomic<bool>& cancelled) override;
    Reply models(std::vector<std::string>& names, const std::atomic<bool>& cancelled);
    const std::vector<std::string>& ways_to_think() const { return ways_to_think_; } // of the model, when the list of models says so
    Mode mode() const { return mode_; }
    const std::string& model() const { return model_; }
    int64_t reported() const { return reported_; } // tokens that the server says it can read at once; 0: it does not say
    int64_t context() const;                    // most tokens of a talk
private:
    Reply send(const std::string& url, const Json* body, const std::atomic<bool>& cancelled);
    void find_context(const std::atomic<bool>& cancelled);

    const Config& config_;
    Http http_;
    std::string model_, thinking_;
    std::vector<std::string> ways_to_think_;
    Mode mode_ = Mode::Tools;
    int64_t reported_ = 0;
    int looks_ = 0;                             // for the context
};
} // namespace pc2::llm
