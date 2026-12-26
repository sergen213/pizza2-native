#pragma once
// What the game remembers about the decisions of a RivalMind. Nothing of it is in saved games; a file beside them keeps the most of it.
#include <map>
#include <mutex>
#include <string>
#include <vector>
#include "sim/rivals.h"

namespace pc2::sim {
// Does somebody else decide for this computer player at the moment? Every thread may ask.
bool mind_decides(int32_t player);
// How he wants the room; orders that say something themselves stay as they are.
FurnishingOrder ordered_by_mind(Restaurant&, FurnishingOrder);

// While a computer player chooses the prices of a restaurant they are his own; afterwards the part of them that the mind wants.
class MindPrices {
public:
    explicit MindPrices(Restaurant&);
    ~MindPrices();
    MindPrices(const MindPrices&) = delete;
private:
    Restaurant& restaurant_;
};

struct MindMemory {
    struct Prices { int32_t percent, own_percent, own_fixed; bool applied; int32_t next_change = 0; };  // next_change: hour of the game
    struct Known { std::string name; int32_t stars, attackers, victims; bool vermin; };   // of a restaurant
    int32_t waits_until = 0;                    // counted since the start of the game
    std::map<int32_t, Prices> prices;           // these three by number of the restaurant
    std::map<int32_t, FurnishingOrder> rooms;
    std::map<int32_t, Known> restaurants;       // as it was shown last
    std::map<int32_t, int32_t> demands;         // of protection money, by company
    int32_t level = 0;
    std::vector<int32_t> lost;                  // companies
    bool has_seen = false;
};
// The threads of the windows and of the figures furnish rooms and set prices, too.
std::mutex& mind_lock();
MindMemory& mind_memory(int32_t player);        // hold the lock for prices, rooms and waits_until

// ---- beside a saved game (rival_mind_memory.cpp) ----
std::string keep_minds();                       // empty: there is nothing to keep
void offer_minds(std::string);                  // of the game that will be loaded next
void minds_of_loaded_game(bool loaded);         // the game was loaded, or a new one begins
void restore_minds();                           // the thread of the computer players, after it has forgotten the last game

// No two restaurants have the same number.
int32_t mind_number(Restaurant&);
Restaurant* restaurant_with_mind_number(int32_t);   // null: there is none
} // namespace pc2::sim
