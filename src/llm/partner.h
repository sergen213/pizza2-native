#pragma once
#include <memory>
#include "llm/config.h"
#include "llm/http.h"
#include "llm/prompt.h"
#include "llm/talk.h"

namespace pc2::llm {
struct Usage { int64_t fresh = 0, cached = 0, written = 0; }; // tokens: read anew, known from before, of the answer

struct Answer {
    Trouble trouble = Trouble::None;
    std::string error;                          // for Unusable also meant for the model
    Decision decision;
    Usage usage{};
};

// Whoever decides: a server or a program. For one thread.
class Partner {
public:
    virtual ~Partner() = default;
    // One question. Goes on with the talk, or begins a new one when it does not fit; the talk changes only by what was really said.
    // mistake: what was wrong with the last answer; empty: this is the first try.
    virtual Answer ask(const sim::MindView&, const Memory&, const std::string& mistake, Talk&, const std::atomic<bool>& cancelled) = 0;
    virtual void tidy(const std::atomic<bool>&) {} // at the beginning: removes what no saved game needs any more
};
std::unique_ptr<Partner> make_partner(const Config&);

// Whole entries, also from several threads. Only the user may read them.
void write_down(const std::filesystem::path& file, std::string_view what, std::string_view text);
int64_t tokens_of(size_t bytes);                // rather too many than too few
// The answer is in the talk from now on.
void take_outcomes(Talk&, const Decision&);
} // namespace pc2::llm
