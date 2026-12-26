#pragma once
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <vector>
#include "sim/rival_mind.h"

namespace pc2::llm {
using Json = nlohmann::ordered_json;            // keeps the order in which things are explained
constexpr size_t kMostMoves = 5;                // of one answer
constexpr size_t kLongestRemark = 160, kLongestNote = 300;

// ---- what the model can call ----
Json tools(const sim::MindView&);               // the moves that are possible now, and "say" and "remember"
Json answer_schema(const sim::MindView&);       // the same as one JSON object, for models without tools
std::string list_of_moves(const sim::MindView&); // and as text

// ---- what it called ----
struct Call { std::string name; Json arguments; };
struct Planned { sim::Move move; std::string text; }; // "set_prices restaurant=12 percent=120"
struct Decision {
    std::vector<Planned> moves;                 // all are allowed
    std::string say, note, error;               // error: about every call that is not, for the model
    bool as_text = false;                       // the calls were in the text
};
Decision read_message(const Json& message, const sim::MindView&);
std::vector<Call> calls_in_text(std::string_view); // understands the usual ways to write a call as JSON; thoughts do not count

// One line of at most `most` bytes, cut between characters.
std::string one_line(std::string_view, size_t most);
} // namespace pc2::llm
