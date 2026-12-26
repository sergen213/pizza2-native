#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>
#include "llm/moves.h"

namespace pc2::llm {
uint64_t mark_of(std::string_view);             // the same in every run of the program

// The conversation of one boss with his model, from the beginning of a game on. A server keeps nothing, so it has all messages; a program keeps them
// itself in a session. Copies are independent: what is said after a game was saved is unknown when it is loaded again.
struct Talk {
    struct Outcome { std::string id, move, result; }; // of a call in the last answer; id: of the server, empty when it was text
    std::string with;                           // model, instructions and tools; another one cannot go on with it
    Json messages = Json::array();              // without the instructions
    std::string session;
    bool kept = false;                          // a saved game has this session: go on in a copy of it
    std::map<std::string, uint64_t> told;       // parts of the situation, as they were told last
    std::vector<Outcome> outcomes;
    int64_t tokens = 0;                         // its size after the last answer
    int64_t counted = 0, counted_cached = 0, counted_written = 0; // what a program had counted for the whole session up to then
    bool mistaken = false;                      // the last answer in the session could not be used

    bool begun() const { return tokens > 0; }
    std::string text() const;                   // one line, for a saved game
    static Talk from(std::string_view text);    // an empty one when it is damaged
};
} // namespace pc2::llm
