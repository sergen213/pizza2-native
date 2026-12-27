#pragma once
#include "llm/partner.h"
#include "llm/process.h"

namespace pc2::llm {
// A program that the player has installed and logged in to himself. It is started for one decision, without a shell, in an empty folder, with everything
// switched off that it could do on this computer. The game never looks at its login.
class Program final : public Partner {
public:
    explicit Program(const Config&);
    Answer ask(const sim::MindView&, const Memory&, const std::string& mistake, Talk&, const std::atomic<bool>& cancelled) override;
    void tidy(const std::atomic<bool>& cancelled) override;
    // Is it there, and is the player logged in? Costs nothing. Empty when it cannot be known.
    Answer ready(const std::atomic<bool>& cancelled);
    std::vector<std::string> warnings() const;  // what may cost money beside the plan
    const std::filesystem::path& path() const { return path_; }
    const std::string& model() const { return model_; }
    int64_t context() const;                    // most tokens of a session; 0: every question is a new one
private:
    struct Said { Answer trouble; std::string text, session; int64_t counted = 0; };
    Said start(const std::vector<std::string>& arguments, const std::string& input, const std::atomic<bool>& cancelled, bool personal = false); // personal: its answer is not logged
    Said decide(const sim::MindView&, const std::string& question, const std::string& session, bool copy, const std::atomic<bool>& cancelled);
    void remember_session(const std::string& id);

    const Config& config_;
    const std::vector<std::string> words_;      // of the command
    std::filesystem::path path_, folder_, list_;
    std::string model_;
    bool own_choice_ = false;                   // the model was not chosen by the player
};
} // namespace pc2::llm
