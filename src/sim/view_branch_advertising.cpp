// Page of a restaurant of the user: its advertising.
#include "sim/branch_views.h"
#include "sim/city.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/view_pages_town.h"
#include "sim/view_tools.h"
#include "sim/window_events.h"

namespace pc2::sim {
namespace {
constexpr int32_t kElements = 1000, kElementsEnd = 1200;
enum { kMeans = 1082, kLastMeans = 1085, kPreviousSlogan = 1090, kNextSlogan = 1092, kSlogan = 1154, kPreviousIngredient = 1162, kIngredient, kNextIngredient,
       kPreviousRival, kRival, kNextRival, kMood = 1305, kHelp = 8000, kCostBar = 8004, kCost, kEffect, kStart };
constexpr int32_t kSlogans = 13, kMostCost = 5000, kNobody = -1;
constexpr int kNoRival = 192, kNoIngredient = 193, kFirstSlogan = 179, kFirstIngredient = 487;     // phrases
constexpr int32_t kAllMeans = 0xf;

auto& state() { return branch_views().advertising; }
int32_t means_of(int32_t button) { return 8 >> (button - kMeans); }
// The number of an ingredient, from 1, at a position of the sorted list, also from 1. 0: none.
int32_t ingredient_at(int32_t position) { return position ? state().ingredients[position - 1] + 1 : 0; }

void show_slogan(gui::Window& w) { w.set_button_text(kSlogan, texts()[kFirstSlogan + state().slogans[state().campaign->slogan()]]); }
void show_ingredient(gui::Window& w) {
    const int32_t number = state().campaign->ingredient();
    w.set_button_text(kIngredient, texts()[number ? kFirstIngredient + number - 1 : kNoIngredient]);
}
void show_rival(gui::Window& w, Game& g) {
    const int32_t rival = state().campaign->against();
    w.set_button_text(kRival, rival == kNobody ? texts()[kNoRival] : g.company(rival)->name());
}
void show_cost(gui::Window& w) { print(w, kCost, "%d $", state().campaign->daily_cost()); }
void show_advertising_moods(gui::Window& w, Game& g) {
    show_moods(w, kMood, texts()[text_id::kAdvertisingRating], [&](int32_t group) {
        return bar_length(state().campaign->rating_for(g.own_player_company(), group));
    });
}
void show_effect(gui::Window& w, Game& g) {
    print(w, kEffect, "%d", state().campaign->expected_effect(g.own_player_company()));
    show_advertising_moods(w, g);
}
void step(int32_t& value, int32_t by, int32_t count) {
    value += by;
    if (value < 0) value = count - 1;
    else if (value >= count) value = 0;
}
void step_ingredient(gui::Window& w, int32_t by) {
    auto& s = state();
    step(s.ingredient, by, kIngredients + 1);
    s.campaign->ingredient() = ingredient_at(s.ingredient);
    show_ingredient(w);
}
void check_missions(Game& g) {
    constexpr int32_t kGood = 70;
    for (int32_t group = 0; group < kGuestGroups - 1; ++group) { // the last one is forgotten
        if (state().campaign->rating_for(own_company(g).number(), group) <= kGood) continue;
        g.missions().note(Mission::GoodAdvertising);
        g.missions().check(Mission::GoodAdvertising);
        return;
    }
}
void start(gui::Window& w, Game& g) {
    constexpr int32_t kStrong = 45;
    auto& s = state();
    s.is_off = 0;
    w.set_button_text(kStart, texts()[text_id::kQuitCampaign]);
    const int32_t strength = s.campaign->strength(AdCampaign::kNone);
    g.played_city().send_flyer_boy(*g.shown_restaurant());
    s.campaign->start(true, g.own_player_company());
    check_missions(g);
    if (strength < kStrong) return;
    g.missions().note(Mission::Advertise);
    g.missions().check(Mission::Advertise);
}
void stop(gui::Window& w, Game& g) {
    auto& s = state();
    s.is_off = 1;
    own_company(g).stop_advertising(s.campaign.get(), false);
    w.set_button_text(kStart, texts()[text_id::kStartCampaign]);
    ChangedPrice{g.missions().free_advertising(), g.missions().dear_advertising(), 0}.use();
}
void press(gui::Window& w, Game& g, int32_t id, bool down) {
    auto& s = state();
    AdCampaign& campaign = *s.campaign;
    switch (id) {
    case kMeans: case kMeans + 1: case kMeans + 2: case kLastMeans:
        if (down) campaign.praises() |= means_of(id);
        else campaign.praises() &= kAllMeans & ~means_of(id);
        break;
    case kPreviousSlogan: step(campaign.slogan(), -1, kSlogans); show_slogan(w); break;
    case kNextSlogan: step(campaign.slogan(), 1, kSlogans); show_slogan(w); break;
    case kSlogan: {
        List& choices = *new_choices();
        for (int32_t i = 0; i < kSlogans; ++i) add_choice(choices, texts()[kFirstSlogan + s.slogans[i]]);
        choose_from_list(g, kSloganChosen, texts()[text_id::kRestaurantAdvertising], texts()[text_id::kChooseSlogan], &choices, campaign.slogan(), nullptr);
        break;
    }
    case kPreviousIngredient: step_ingredient(w, -1); break;
    case kNextIngredient: step_ingredient(w, 1); break;
    case kIngredient: {
        List& choices = *new_choices();
        add_choice(choices, texts()[kNoIngredient]);
        for (int32_t i = 0; i < kIngredients; ++i) add_choice(choices, texts()[kFirstIngredient + s.ingredients[i]]);
        choose_from_list(g, kAdvertisedIngredientChosen, texts()[text_id::kRestaurantAdvertising], texts()[text_id::kChooseIngredient], &choices, 0, nullptr);
        break;
    }
    case kPreviousRival: campaign.against() = game().previous_company(campaign.against(), false); show_rival(w, g); break;
    case kNextRival: campaign.against() = game().next_company(campaign.against(), false); show_rival(w, g); break;
    case kRival: {
        List& choices = *new_choices();
        add_choice(choices, texts()[kNoRival]);
        for (int32_t i = 1; i < kCompanies; ++i) if (Company* const c = g.company_or_none(i)) add_choice(choices, c->name());
        choose_from_list(g, kComparedRivalChosen, texts()[text_id::kRestaurantAdvertising], texts()[text_id::kChooseCompetitor], &choices,
            campaign.against() == kNobody ? 0 : campaign.against(), nullptr);
        break;
    }
    default: break;
    }
}
} // namespace

void fill_branch_advertising(gui::Window& w) {
    Game& g = game();
    auto& s = state();
    sort_ingredients(s.ingredients, s.slogans);
    Restaurant& r = *g.shown_restaurant();
    Company& company = own_company(g);
    s.campaign = company.advertising_of(r.number());
    AdCampaign& campaign = *s.campaign;
    campaign.restaurant() = r.number();
    s.is_off = !campaign.running();
    w.set_button_text(kStart, texts()[s.is_off ? text_id::kStartCampaign : text_id::kQuitCampaign]);
    show_slogan(w);
    for (int32_t id = kMeans; id <= kLastMeans; ++id) w.press(id, campaign.praises() & means_of(id));
    if (campaign.ingredient()) s.ingredient = ingredient_at(campaign.ingredient()); // looks wrong: the arrows go on from somewhere else
    show_ingredient(w);
    show_rival(w, g);
    w.set_range(kCostBar, 0, kMostCost, false);
    w.set_value(kCostBar, campaign.daily_cost());
    w.follow_slider(kCostBar, true);
    show_cost(w);
    show_effect(w, g);
}
void on_branch_advertising_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    Game& g = game();
    auto& s = state();
    switch (note) {
    case gui::Note::Button:
        if (id == kHelp) show_help(g, kHelpWasRead, "fi_werbung.txt", texts()[text_id::kAdvertisingOfRestaurant], nullptr);
        else if (id == kStart) {
            if (s.is_off) start(w, g);
            else stop(w, g);
        } else if (id > kElements && id < kElementsEnd) {
            press(w, g, id, value == 1);
            show_effect(w, g);
        }
        break;
    case gui::Note::SliderChanged:
        if (id != kCostBar) break;
        s.campaign->daily_cost() = int32_t(value);
        show_cost(w);
        show_effect(w, g);
        break;
    case gui::Note::Slider:                                 // was let go. This also starts the campaign, although the button does not say so
        if (id != kCostBar) break;
        s.campaign->daily_cost() = int32_t(value);
        s.campaign->start(true, g.own_player_company());
        show_advertising_moods(w, g);
        break;
    case gui::Note::Answer:
        switch (id) {
        case kSloganChosen:
            s.campaign->slogan() = g.dialog_position();
            show_slogan(w);
            show_effect(w, g);
            break;
        case kAdvertisedIngredientChosen:
            s.ingredient = g.dialog_position();
            s.campaign->ingredient() = ingredient_at(s.ingredient);
            show_ingredient(w);
            show_advertising_moods(w, g);
            break;
        case kComparedRivalChosen:
            s.campaign->against() = g.dialog_position() ? g.dialog_position() : kNobody;
            show_rival(w, g);
            show_effect(w, g);
            break;
        case kOtherRestaurant: if (chosen_restaurant(g, value)) fill_branch_advertising(w); break;
        default: break;
        }
        break;
    default: break;
    }
}
} // namespace pc2::sim
