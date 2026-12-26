#pragma once
#include <deque>
#include <map>
#include <string>
#include "llm/moves.h"
#include "llm/talk.h"

namespace pc2::llm {
// How the server takes and gives moves. It begins with tools; the next one follows when the server refuses.
enum class Mode { Tools, Schema, Text };

struct Memory {
    std::deque<std::string> moves;              // the last ones and what came of them
    std::string note;                           // by the model for itself
};

// The first message of a talk. It is the same for the whole game: no time, and nothing that may be possible or not.
std::string instructions(Mode, const sim::MindView&);
// Everything, for the first question. `told` gets what was said.
std::string situation(const sim::MindView&, const Memory&, std::map<std::string, uint64_t>* told = nullptr);
// For the later ones: what came of the moves, the own company, and what else has changed.
std::string changes(const sim::MindView&, const std::vector<Talk::Outcome>&, std::map<std::string, uint64_t>& told);
std::string complaint(const std::string& mistake, Mode);
} // namespace pc2::llm
