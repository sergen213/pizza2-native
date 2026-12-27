// Pages about advertising on posters.
#include <cstdio>
#include "sim/building.h"
#include "sim/ad_campaign.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/game_queries.h"
#include "sim/host.h"
#include "sim/influence.h"
#include "sim/new_list.h"
#include "sim/object_windows.h"
#include "sim/restaurant.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
constexpr int32_t kHelp = 8000;
constexpr int32_t kTitle = 209, kHelpTitle = 424, kNoRival = 192, kNoIngredient = 193, kNoStrengths = 194, kStyleNames = 179, kIngredientNames = 487; // phrases
constexpr int32_t kPrice = 3500;                            // for a day
constexpr int32_t kStyleCount = 13;

const char* name_of_ingredient(int32_t campaign_ingredient) {
    return texts()[campaign_ingredient ? kIngredientNames + campaign_ingredient - 1 : kNoIngredient];
}
const char* name_of_rival(int32_t company) { return company == AdCampaign::kNone ? texts()[kNoRival] : game().company_or_none(company)->name(); }
void show_campaign_ratings(gui::Window& w, int32_t id, AdCampaign& c, int32_t company) {
    show_ratings(w, id, texts()[text_id::kAdvertisingRating], [&](int32_t group) { return bar_length(c.rating_for(company, group)); });
}

// ---- the user's own ---------------------------------------------------------------------------------------------------------------------------
enum { kFirstPraise = 1082, kStyleBefore = 1090, kStyleAfter = 1092, kRatings = 1289, kStyle = 1298, kIngredientBefore, kIngredient, kIngredientAfter,
       kRivalBefore, kRival, kRivalAfter, kStart, kCosts = 1307, kRestaurantAfter = 8003, kRestaurantName, kRestaurantBefore };
constexpr int32_t kPraises = 4;                             // AdCampaign::Praise, the highest bit first
int32_t praise_of(int32_t button) { return AdCampaign::Staff >> (button - kFirstPraise); }

AdCampaign& poster() { return *object_windows().poster; }
void show_own_ratings(gui::Window& w) { show_campaign_ratings(w, kRatings, poster(), own_company().number()); }
void show_style(gui::Window& w) { w.set_button_text(kStyle, texts()[kStyleNames + object_windows().poster_styles[poster().slogan()]]); }
// position 0: none; the others are sorted by name.
int32_t ingredient_at(int32_t position) { return position ? object_windows().poster_ingredients[position - 1] + 1 : 0; }
void choose_ingredient(gui::Window& w, int32_t position) {
    object_windows().poster_ingredient = position;
    poster().ingredient() = ingredient_at(position);
    w.set_button_text(kIngredient, name_of_ingredient(poster().ingredient()));
}
void choose_rival(gui::Window& w, int32_t company) {
    poster().against() = company;
    w.set_button_text(kRival, name_of_rival(company));
    show_own_ratings(w);
}
Restaurant& show_advertised(gui::Window& w, int32_t restaurant) {
    object_windows().advertised = restaurant;
    Restaurant& r = *own_company().restaurants().at<Restaurant>(restaurant);
    w.set_button_text(kRestaurantName, r.name());
    return r;
}
void start_poster() {
    constexpr int32_t kNoRestaurants = 396, kStartTitle = 395, kInfluence = 75;
    Game& g = game();
    Company& own = own_company();
    if (!own.restaurants().count) return show_message(g, kHelpWasRead, texts()[kStartTitle], texts()[kNoRestaurants], nullptr);
    Building& b = *g.shown_building();
    Influence& influence = *b.influence();
    AdCampaign& c = poster();
    c.daily_cost() = kPrice;
    c.start(1, g.own_player_company());
    int32_t& advertised = object_windows().advertised;
    if (!own.restaurants().at<Restaurant>(advertised)) advertised = own.restaurant_nearest_to(&b)->number();    // given up while the page was open
    c.restaurant() = advertised;
    own.campaigns().add(&c);
    g.city(b.city())->set_owner(b, g.own_player_company());
    influence.base() = kInfluence;
    g.main_window()->notify(kPosterWasPut, gui::Note::Answer, 1);
    played_city().show_poster(true, b, own);
}
void choose(int32_t answer, int32_t text, List* lines, int32_t marked) {
    choose_from_list(game(), answer, texts()[kTitle], texts()[text], lines, marked, nullptr);
}
} // namespace
void show_poster_advertising(gui::Window& w) {
    ObjectWindows& state = object_windows();
    sort_ingredients(state.poster_ingredients, state.poster_styles);
    Building& b = *game().shown_building();
    Company& own = own_company();
    state.poster_restaurant = own.restaurant_nearest_to(&b);
    state.advertised = state.poster_restaurant->number();
    w.set_button_text(kRestaurantName, state.poster_restaurant->name());
    state.poster = own.poster_on(&b);
    if (!state.poster) {
        auto* const c = static_cast<AdCampaign*>(host().allocate(AdCampaign::kBytes));
        c->create();
        state.poster = c;
        c->set_kind(AdCampaign::Kind::Poster);
        c->place() = b.place();
        c->restaurant() = state.poster_restaurant->number();
        set_text_of_button(w, kStart, text_id::kStartPosters);
    }
    AdCampaign& c = poster();
    show_style(w);
    for (int32_t id = kFirstPraise; id < kFirstPraise + kPraises; ++id) w.press(id, c.praises() & praise_of(id));
    if (c.ingredient()) state.poster_ingredient = ingredient_at(c.ingredient());    // the original looks in the wrong direction
    w.set_button_text(kIngredient, name_of_ingredient(c.ingredient()));
    w.set_button_text(kRival, name_of_rival(c.against()));
    show_money(w, kCosts, kPrice);
    show_own_ratings(w);
}
void on_poster_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    Game& g = game();
    ObjectWindows& state = object_windows();
    if (note == gui::Note::Answer) {
        const int32_t line = g.dialog_position();
        switch (id) {
        case kChoosePosterStyle:
            poster().slogan() = line;
            show_style(w);
            show_own_ratings(w);
            break;
        case kChoosePosterIngredient: choose_ingredient(w, line); break;
        // The line is taken for the number of the company, which is wrong when one is missing.
        case kChooseCompetitor: choose_rival(w, line ? line : AdCampaign::kNone); break;
        // closed while the user chose
        case kChooseAdvertised: if (own_company().restaurants().at<Restaurant>(g.dialog_value())) show_advertised(w, g.dialog_value()); break;
        default: break;
        }
        return;
    }
    if (note != gui::Note::Button) return;
    if (id >= kFirstPraise && id < kFirstPraise + kPraises) {
        if (value == 1) poster().praises() |= praise_of(id);
        else poster().praises() &= 0xf & ~praise_of(id);
        show_own_ratings(w);
    }
    switch (id) {
    case kHelp: return help("In_Plakat.txt", kHelpTitle);
    case kStyleBefore:
    case kStyleAfter:
        poster().slogan() = (poster().slogan() + (id == kStyleBefore ? kStyleCount - 1 : 1)) % kStyleCount;
        show_style(w);
        show_own_ratings(w);
        break;
    case kStyle: {
        List* const lines = new_list();
        for (int32_t i = 0; i < kStyleCount; ++i) add_line(*lines, texts()[kStyleNames + state.poster_styles[i]], 0);
        choose(kChoosePosterStyle, text_id::kChooseSlogan, lines, poster().slogan());
        break;
    }
    case kIngredientBefore: choose_ingredient(w, state.poster_ingredient == 0 ? kIngredients : state.poster_ingredient - 1); break;
    case kIngredientAfter: choose_ingredient(w, state.poster_ingredient == kIngredients ? 0 : state.poster_ingredient + 1); break;
    case kIngredient: {
        List* const lines = new_list();
        add_line(*lines, texts()[kNoIngredient], 0);
        for (int32_t i = 0; i < kIngredients; ++i) add_line(*lines, texts()[kIngredientNames + state.poster_ingredients[i]], 0);
        choose(kChoosePosterIngredient, text_id::kChooseIngredient, lines, 0);
        break;
    }
    case kRivalBefore: choose_rival(w, g.previous_company(poster().against(), false)); break;
    case kRivalAfter: choose_rival(w, g.next_company(poster().against(), false)); break;
    case kRival: {
        List* const lines = new_list();
        add_line(*lines, texts()[kNoRival], 0);
        for (int32_t i = 1; i < kCompanies; ++i) if (Company* const c = g.company_or_none(i)) add_line(*lines, c->name(), 0);
        choose(kChooseCompetitor, text_id::kChooseCompetitor, lines, poster().against() == AdCampaign::kNone ? 0 : poster().against());
        break;
    }
    case kStart: if (g.shown_building()) start_poster(); break;
    case kRestaurantBefore:
    case kRestaurantAfter: {
        if (!own_company().restaurants().count) return;     // the last one was given up while the page was open; the original crashes
        const int32_t next = id == kRestaurantAfter ? restaurant_after(g, state.advertised, true) : restaurant_before(g, state.advertised, true);
        poster().restaurant() = show_advertised(w, next).number();
        return show_own_ratings(w);
    }
    case kRestaurantName: {
        const List& all = own_company().restaurants();
        List* const lines = new_list();
        for (int32_t i = 0; i < all.count; ++i) add_line(*lines, all.at<Restaurant>(i)->name(), uint32_t(i));
        return choose(kChooseAdvertised, text_id::kChooseRestaurantOfRival, lines, 0);
    }
    default: break;
    }
    constexpr int32_t kElements = 1000, kElementsEnd = 1400;
    if (id > kElements && id < kElementsEnd) show_campaign_ratings(w, kRatings, poster(), g.own_player_company()); // every other element of the page
}

// ---- a poster that somebody rents already ------------------------------------------------------------------------------------------------
void show_rival_poster(gui::Window& w) {
    enum { kEnd = 1047, kOwner = 1051, kFirstLine = 1053, kItsIngredient = 1058, kItsRival = 1060, kCostLabel, kCost, kItsRatings = 1198, kItsStyle = 1208,
        kItsRestaurant = 8002 };
    constexpr int32_t kLines = 4, kNothing = 16, kStrengths = 197, kQuit = 196;
    ObjectWindows& state = object_windows();
    sort_ingredients(state.rival_poster_ingredients, state.rival_poster_styles);
    Building& b = *game().shown_building();
    Company& owner = *game().company_or_none(b.company());
    state.rival_poster = owner.poster_on(&b);
    AdCampaign& c = *state.rival_poster;
    w.set_text(kItsRestaurant, owner.restaurants().at<Restaurant>(c.restaurant())->name());
    w.set_text(kOwner, owner.name());
    for (int32_t i = 0; i < kLines; ++i) w.set_text(kFirstLine + i, texts()[kNothing]);
    int32_t line = kFirstLine;
    for (int32_t i = 0; i < kPraises; ++i) if (c.praises() & praise_of(kFirstPraise + i)) w.set_text(line++, texts()[kStrengths + i]);
    if (!c.praises()) w.set_text(line, texts()[kNoStrengths]);
    w.set_text(kItsIngredient, name_of_ingredient(c.ingredient()));
    w.set_text(kItsRival, name_of_rival(c.against()));
    w.set_text(kItsStyle, texts()[kStyleNames + state.rival_poster_styles[c.slogan()]]);
    set_text_of_button(w, kEnd, kQuit);
    const bool is_own = b.company() == game().own_player_company();
    w.set_text(kCostLabel, texts()[is_own ? text_id::kCostsPerDay : text_id::kCostsOfStopping]);
    show_money(w, kCost, is_own ? kPrice : c.daily_cost() * 10);
    w.set_text(kCostLabel, texts()[is_own ? text_id::kStopAdvertising : text_id::kBoycottAdvertising]);
    set_text_of_button(w, kEnd, is_own ? text_id::kStopPoster : text_id::kBribePoster);
    show_campaign_ratings(w, kItsRatings, c, owner.number());
}
void on_rival_poster_event(gui::Window&, int32_t id, gui::Note note, uint32_t) {
    constexpr int32_t kEnd = 1047, kNoMoney = 32;
    if (note != gui::Note::Button) return;
    if (id == kHelp) return help("In_Plakatinfo.txt", kHelpTitle);
    if (id != kEnd) return;
    Game& g = game();
    Company* const owner = g.shown_building() ? g.company_or_none(g.shown_building()->company()) : nullptr;
    AdCampaign* const c = owner ? owner->poster_on(g.shown_building().get()) : nullptr;
    if (!c) return leave_page();                            // it ended while the page was open; the original works on with it
    if (g.is_own(owner) || own_company().pay(Expense::Crime, float(double(c->daily_cost()) * 10), true, -1)) owner->stop_advertising(c, false);
    else warn(kNoMoney);
    g.main_window()->notify(kPosterWasRemoved, gui::Note::Answer, 1);
}
} // namespace pc2::sim
