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
        OpenRestaurant,                         // site, style, grade
        CloseRestaurant,                        // restaurant
        Enlarge,                                // restaurant
        Furnish,                                // restaurant, style, grade: everything anew, when the last guest has left
        SetPrices,                              // restaurant (-1: all), percent
        InventRecipe,                           // restaurant whose guests it is for (-1: any), guests (-1: the most frequent ones there)
        Advertise,                              // restaurant (-1: the whole company), money for a day (0: no more)
        PutUpPosters,                           // restaurant, posters: so many near it altogether, each for kPosterMoney a day (0: none)
        BuildHeadquarters,                      // or the next level of them
        HireGangster,
        TrainGangsters,                         // all of them, for the next level
        BuildPoliceStation,                     // near the own restaurants; keeps criminals away
        BribeMayor,                             // money for a day (0: no more)
        Sabotage,                               // restaurant of somebody else, sabotage
        Wait,                                   // hours; no view is shown before
    };
    // Punk: frightens guests; Graffiti: several punks paint walls. Extortion: offers to sell protection. DestroyHeadquarters: of the company that owns
    // the restaurant.
    enum class Sabotage : int32_t { Inspection, Punk, Graffiti, Cockroaches, Woodworms, Rats, StinkBomb, Extortion, Kidnapping, DestroyRestaurant,
        DestroyHeadquarters };
    static constexpr int kKinds = 15, kSabotages = 11;
    // Allowed values. Money is also limited by MindView::money.
    static constexpr int32_t kLeastPercent = 50, kMostPercent = 200, kMostHours = 12, kMostGrade = 2;
    // for a day: advertising, and the mayor
    static constexpr int32_t kMostForRestaurant = 5'000, kMostForCompany = 10'000, kMostForMayor = 100'000, kMostPosters = 10, kPosterMoney = 3'500;
    Kind kind{};
    int32_t restaurant = -1;                    // number, as in MindView: no two restaurants have the same, whoever they belong to
    int32_t site = -1;                          // number, as in MindView
    int32_t style = -1, grade = -1;             // number, as in MindView::styles; 0..2, cheap to expensive. -1: the computer player's own choice
    int32_t percent = 100;                      // of the profit on each pizza that the computer player would choose
    int32_t guests = -1;                        // number, as in MindView::guests
    int32_t money = 0;
    int32_t posters = 0;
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

// Texts are UTF-8; names of things are in the language of the game, everything else is English.
struct MindView {
    struct Place {                              // one's own restaurant
        int32_t number = -1;
        std::string name, city, district, style;
        int32_t size = 0, seats = 0, guests_yesterday = 0, staff = 0;
        int32_t guests_today = 0, advertising = 0;          // money for a day, without posters
        int32_t rating = 0, menu = 0, prices = 0, room = 0, service = 0;    // percent, by the guests
        int32_t posters = 0, free_walls = 0;                // near it
        int32_t sales_yesterday = 0, ingredients_yesterday = 0, staff_yesterday = 0;    // money
        double profit_today = 0, profit_yesterday = 0, profit_week = 0;
        int32_t price_percent = 100;
        bool is_open = false, needs_furniture = false;
        std::vector<std::string> problems, frequent_guests;
    };
    // Either price (to buy, once) or rent (for a day) is 0.
    struct Site { int32_t number = -1; std::string city, district; int32_t price = 0, rent = 0, size = 0,
        guests_nearby = 0; /* who would come */ std::vector<std::string> competitors_nearby; };
    struct OtherPlace { int32_t number = -1; std::string name, city, district, style; int32_t size = 0, rating = 0; };  // rating: percent, of all guests
    // only what every player can look up
    struct Other { std::string company, player; bool is_user = false; int32_t rank = 0, score = 0; std::vector<OtherPlace> places; };
    struct Kind { int32_t number = -1; std::string name; };     // of guests, styles...
    static constexpr int32_t kPlayers = 6;      // numbers 0..5; one of them is the user, usually 0
    int32_t player = 0, year = 0, quarter = 0, hour = 0, days_played = 0; // quarter 1..4: the game plays one day for each
    std::string company, name, goal;
    double money = 0, debts = 0, costs_a_day = 0;           // costs: wages, rents, advertising, the mayor
    int32_t advertising = 0, mayor_money = 0;               // for the whole company, for a day
    int32_t pizzas = 0, most_pizzas = 0;                    // on the menu
    int32_t rank = 0, score = 0, headquarters_level = 0, gangsters = 0, anger = 0;
    std::vector<Place> places;
    std::vector<Site> sites;                    // the best ones that can be bought, few
    std::vector<Other> others;
    std::vector<Kind> guests, styles;
    std::vector<Move::Kind> possible;           // now; every other kind would be refused
    std::vector<Move::Sabotage> possible_sabotage;
    std::vector<std::string> news;              // since the last view: what happened to this company
};

// The computer players ask for moves on their own thread. The game saves, forgets and restores on the loading thread.
// All functions have to return at once.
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
    virtual void forget_everything() = 0;       // leaving, starting or loading a game; no turn is running
    // What he wants to know again when a saved game is loaded; comes after forget_everything().
    virtual std::string memory(int32_t) { return {}; }
    virtual void remember(int32_t, const std::string&) {}
protected:
    ~RivalMind() = default;
};
void set_rival_mind(RivalMind*);                // null: nobody, as in the original
RivalMind* rival_mind();
} // namespace pc2::sim
