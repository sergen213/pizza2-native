#pragma once
#include <deque>
#include <string>
#include "llm/moves.h"

namespace pc2::llm {
// How the server takes and gives moves. It begins with tools; the next one follows when the server refuses.
enum class Mode { Tools, Schema, Text };

struct Memory {
    std::deque<std::string> moves;              // the last ones and what came of them
    std::string note;                           // by the model for itself
};

std::string instructions(Mode, const sim::MindView&);  // the same as long as the same moves are possible, so that the server can keep it
std::string situation(const sim::MindView&, const Memory&);
// mistake: what was wrong with the last answer; empty: this is the first try.
Json request(Mode, const std::string& model, const sim::MindView&, const Memory&, const std::string& mistake);
} // namespace pc2::llm
