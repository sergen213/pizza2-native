#pragma once
#include <chrono>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>
#include "core/config.h"
#include "core/paths.h"

namespace pc2::llm {
using std::chrono::milliseconds;

// Who decides: a server, or a program of the player that is started for every decision and ends.
enum class Who { Server, Claude, Codex, Command };

// A server offers POST <address>/chat/completions like OpenAI's: Ollama, llama.cpp, LM Studio, vLLM, ...
struct Config {
    Who kind = Who::Server;
    std::string command;                        // of Who::Command
    std::filesystem::path program;              // of the others; empty: it is searched
    std::string address;                        // as full_address() returns it
    std::string model;                          // empty: the first one of the server
    std::string key;                            // empty: none is sent
    std::string thinking;                       // reasoning_effort; empty: none is sent
    bool once = false;                          // no conversation is kept
    int64_t context = 0;                        // most tokens of one conversation; 0: automatic
    std::filesystem::path folder;               // programs work in an empty one below it
    std::filesystem::path saves;                // saved games there may need the sessions of the programs
    std::vector<int> players;                   // numbers as in sim::MindView; empty: all
    milliseconds timeout{120'000};               // of one request
    milliseconds pause{5'000};                  // at least between the beginnings of two requests
    int requests_a_day = 12;                    // of each player for one played day, spread over its hours; 0: no limit
    int requests = 0;                           // altogether; 0: no limit
    int parallel = 1;                           // requests at the same time
    milliseconds rest{30'000}, longest_rest{600'000}; // after a failure; doubles with every further one
    milliseconds long_rest{3'600'000};          // when the limit of a plan is reached, or the player has to do something
    milliseconds glance{3'000};                 // how often to look whether the next request of the day is due
    std::filesystem::path log;                  // requests and answers go there; empty: nowhere
};

// Can it be asked at all? No request is sent.
bool usable(const Config&);
const char* name_of(Who);                      // for people
const char* login_command(Who);                // with which the player logs in himself; empty: there is none

// Accepts host:port, http://host:port and .../v1; empty when it is not an address.
std::string full_address(std::string_view);
std::string host_of(std::string_view address);
// The key in PC2_LLM_KEY wins over the stored one.
Config config_from(const Settings&, const Paths&);
} // namespace pc2::llm
