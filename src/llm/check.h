#pragma once
#include <atomic>
#include <string>
#include <vector>
#include "llm/config.h"
#include "llm/http.h"

namespace pc2::llm {
// Lists the models of the server, or looks whether the program is there and the player logged in; then it lets the model decide on a move in a small made-up company, as in the game.
struct Check {
    Trouble trouble = Trouble::None;
    std::string error;
    std::string program;                        // its path
    std::vector<std::string> keys;              // names in the environment that may be billed instead of the plan
    int64_t context = 0;                        // tokens of a conversation; 0: every question is a new one
    bool context_known = false;                 // the server says how much it can read
    int64_t read = 0, written = 0;              // tokens of the question and of the answer
    std::vector<std::string> models, ways_to_think; // the second: of the model that was asked, when the server says it
    std::string model;                          // the one that was asked
    std::string moves;                          // what it decided
    double seconds = 0;                         // that it took
    enum class Way { Tools, CallsInText, Json } way = Way::Tools;
};
Check check(const Config&, const std::atomic<bool>& cancelled);
int print_check(const Config&);                 // for a terminal; returns the exit code of the program
} // namespace pc2::llm
