#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace pc2::sim {
// Somebody outside of the game who decides what a computer player does, for example a language model. The game shows him what a player in that
// place could know, and he answers with moves. The functions of the computer players carry them out, with the same rules and prices for all.
// He decides the strategy; the daily business (deliveries, shifts, guards) stays with the built-in computer player.

struct Move {
    enum class Kind : int32_t {
        OpenRestaurant,                         // site, size, style
        CloseRestaurant,                        // restaurant
        Furnish,                                // restaurant, style, grade
        SetPrices,                              // restaurant (-1: all), percent
        InventRecipe,                           // restaurant whose guests it is for, guests (-1: the most frequent ones)
        Advertise,                              // restaurant (-1: the whole company), money for a day
        BuildHeadquarters,                      // or the next level of them
        HireGangster,
        ImproveSecurity,                        // restaurant (-1: where it is needed most)
        BribeMayor,
        Sabotage,                               // victim: a restaurant of somebody else; sabotage
        Wait,                                   // hours
    };
    enum class Sabotage : int32_t { Inspection, Punks, Cockroaches, Woodworms, Rats, StinkBomb, Thugs, Extortion, Kidnapping, Destruction };
    Kind kind{};
    int32_t restaurant = -1;                    // number, as in MindView
    int32_t site = -1;                          // number, as in MindView
    int32_t size = 0;                           // 0..2
    int32_t style = -1, grade = -1;             // -1: the computer player's own choice
    int32_t percent = 100;                      // of the price that the computer player would choose
    int32_t guests = -1;
    int32_t money = 0;
    int32_t hours = 0;
    Sabotage sabotage{};
};

// What came of a move. The text is for the one who made it: "not enough money: 40000 needed, 12000 there".
struct MoveResult {
    enum class Kind : int32_t { Done, Failed, Impossible };     // Impossible: broke a rule, nothing was tried
    Move move;
    Kind kind{};
    std::string reason;
};

struct MindView {
    struct Place {                              // one's own restaurant
        int32_t number = -1;
        std::string name, city, district, style;
        int32_t size = 0, seats = 0, guests_yesterday = 0, staff = 0;
        double profit_yesterday = 0, profit_week = 0;
        int32_t price_percent = 100;
        bool is_open = false, needs_furniture = false;
        std::vector<std::string> problems, frequent_guests;
    };
    struct Site { int32_t number = -1; std::string city, district; int32_t price = 0, size = 0, guests_nearby = 0; std::vector<std::string> competitors_nearby; };
    struct OtherPlace { int32_t number = -1; std::string name, city, district, style; int32_t rating = 0; };
    struct Other { std::string company, player; bool is_user = false; int32_t rank = 0; std::vector<OtherPlace> places; }; // only what every player can look up
    struct Kind { int32_t number = -1; std::string name; };     // of guests, styles...
    int32_t player = 0, year = 0, month = 0, day = 0, hour = 0, days_played = 0;
    std::string company, name, goal;
    double money = 0, debts = 0, costs_a_day = 0;
    int32_t rank = 0, headquarters_level = 0, gangsters = 0, anger = 0;
    std::vector<Place> places;
    std::vector<Site> sites;                    // the best ones that can be bought, few
    std::vector<Other> others;
    std::vector<Kind> guests, styles;
    std::vector<Move::Kind> possible;           // now; every other kind would be refused
    std::vector<Move::Sabotage> possible_sabotage;
    std::vector<MoveResult> results;            // of the last moves
    std::vector<std::string> news;              // since the last view: what happened to this company
};

// All functions are called by the thread of the computer players and have to return at once.
class RivalMind {
public:
    enum class State : int32_t {
        Absent,                                 // not his player, or he does not answer: the built-in computer player decides everything
        WantsView,                              // has nothing to do and nothing to think about
        Thinking,                               // meanwhile only the daily business is done
        HasMove,
    };
    virtual State state(int32_t player) = 0;
    virtual void look(MindView&&) = 0;          // after WantsView; for the player in the view
    virtual Move take(int32_t player) = 0;      // after HasMove
    virtual void tell(int32_t player, MoveResult&&) = 0;        // of a move taken before
    virtual void forget_everything() = 0;       // another game begins or was loaded
protected:
    ~RivalMind() = default;
};
void set_rival_mind(RivalMind*);                // null: nobody, as in the original
RivalMind* rival_mind();
} // namespace pc2::sim
