// The page about advertising of the whole company.
#include <cstdio>
#include <numeric>
#include <utility>
#include "sim/ad_campaign.h"
#include "sim/animation.h"
#include "sim/city.h"
#include "sim/new_list.h"
#include "sim/sprite_library.h"
#include "sim/text_numbers.h"
#include "sim/view_pages_town.h"
#include "sim/view_town_internal.h"

namespace pc2::sim {
namespace {
constexpr int32_t kElements = 1000, kElementsEnd = 1200;
enum { kCost = 1068, kFirstMeans = 1082, kSloganBefore = 1090, kSloganNext = 1092, kSlogan = 1154, kIngredientBefore = 1162, kIngredient, kIngredientNext,
       kRivalBefore, kRival, kRivalNext, kCostText, kEffect, kMoods = 1305, kHelp = 8000, kStart = 8003 };
constexpr int32_t kSlogans = 13, kMeans = 4;
// phrases
constexpr int32_t kFirstSlogan = 179, kFirstIngredient = 487, kTitle = 207, kNoRival = 192, kNoIngredient = 193, kStartText = 327, kStopText = 328,
    kRating = 1672;

AdCampaign& campaign() { return *town_view_state().advertising.campaign; }
const char* slogan(int32_t position) { return texts()[kFirstSlogan + town_view_state().advertising.slogans[position]]; }
const char* ingredient(int32_t number) { return texts()[number ? kFirstIngredient + number - 1 : kNoIngredient]; } // plus 1, as in the campaign
const char* rival(Game& g, int32_t number) { return number == -1 ? texts()[kNoRival] : g.company_or_none(number)->name(); }

void show_effect(Game& g, gui::Window& w) { show_number(w, kEffect, campaign().expected_effect(g.own_player_company())); }
void show_ratings(Game& g, gui::Window& w) {
    for (int32_t group = 0; group < kGuestGroups; ++group)
        show_mood(w, kMoods, group, bar_length(campaign().rating_for(g.own_player_company(), group)), texts()[kRating]);
}
void turn_slogans(gui::Window& w, int32_t step) {
    int32_t& now = campaign().slogan();
    now = (now + step + kSlogans) % kSlogans;
    w.set_button_text(kSlogan, slogan(now));
}
void choose_ingredient(gui::Window& w, int32_t position) {
    town_view_state().advertising.ingredient = position;
    campaign().ingredient() = advertised_ingredient(position);
    w.set_button_text(kIngredient, ingredient(campaign().ingredient()));
}
void turn_ingredients(gui::Window& w, int32_t step) {
    const int32_t next = town_view_state().advertising.ingredient + step;
    choose_ingredient(w, next == -1 ? kIngredients : next == kIngredients + 1 ? 0 : next);
}
void set_rival(Game& g, gui::Window& w, int32_t number) {
    campaign().against() = number;
    w.set_button_text(kRival, rival(g, number));
}
void start_or_stop(Game& g, gui::Window& w) {
    constexpr int32_t kStrong = 45;
    TownViewPorts& ports = town_view_ports();
    uint8_t& is_stopped = town_view_state().advertising.is_stopped;
    if (!is_stopped) {
        is_stopped = true;
        campaign().start(false, g.own_player_company());
        w.set_button_text(kStart, texts()[kStartText]);
        return;
    }
    AnimationSet& planes = *ports.library().planes();
    const int32_t plane = ports.library().company_planes()[own_company(g).player()];
    if (plane < 0 || plane >= planes.capacity() || !planes.animations()[plane].running) g.played_city().start_plane(g.own_player_company());
    is_stopped = false;
    campaign().start(true, g.own_player_company());
    w.set_button_text(kStart, texts()[kStopText]);
    if (campaign().strength(AdCampaign::kNone) < kStrong) return;
    missions(g).note(Mission::AdvertiseEverywhere);
    missions(g).check(Mission::AdvertiseEverywhere);
}
void list_slogans(Game& g) {
    List* const lines = new_list();
    for (int32_t i = 0; i < kSlogans; ++i) lines->add(new_entry(slogan(i), 0));
    choose_from_list(g, kSloganChosen, texts()[kTitle], texts()[text_id::kChooseSlogan], lines, campaign().slogan(), nullptr);
}
void list_ingredients(Game& g) {
    List* const lines = new_list();
    lines->add(new_entry(texts()[kNoIngredient], 0));
    for (int32_t i = 1; i <= kIngredients; ++i) lines->add(new_entry(ingredient(advertised_ingredient(i)), 0));
    choose_from_list(g, kAdvertisedIngredientChosen, texts()[kTitle], texts()[text_id::kChooseIngredient], lines, 0, nullptr);
}
void list_rivals(Game& g) {
    List* const lines = new_list();
    lines->add(new_entry(texts()[kNoRival], 0));
    for (int32_t i = 1; i < kCompanies; ++i) if (Company* const c = g.company_or_none(i)) lines->add(new_entry(c->name(), 0));
    choose_from_list(g, kComparedRivalChosen, texts()[kTitle], texts()[text_id::kChooseCompetitor], lines, campaign().against() == -1 ? 0
        : campaign().against(), nullptr);
}
} // namespace

void sort_ingredients(int32_t* sorted, int32_t* second) {
    constexpr int32_t kRoom = 90;
    std::iota(sorted, sorted + kRoom, 0);
    std::iota(second, second + kRoom, 0);
    for (int32_t end = kIngredients - 1; end > 0; --end)
        for (int32_t i = 0; i < end; ++i) if (compare_names(texts()[kFirstIngredient + sorted[i]], texts()[kFirstIngredient + sorted[i + 1]]) > 0)
            std::swap(sorted[i], sorted[i + 1]);
}
int32_t advertised_ingredient(int32_t position) { return position ? town_view_state().advertising.ingredients[position - 1] + 1 : 0; }

void fill_town_advertising(gui::Window& w) {
    Game& g = game();
    auto& state = town_view_state().advertising;
    sort_ingredients(state.ingredients, state.slogans);
    Company& own = own_company(g);
    AdCampaign& c = *own.company_advertising();
    state.campaign = &c;
    state.is_stopped = !c.running();
    w.set_button_text(kStart, texts()[c.running() ? kStopText : kStartText]);
    w.set_button_text(kSlogan, slogan(c.slogan()));
    for (int32_t i = 0; i < kMeans; ++i) w.press(kFirstMeans + i, c.praises() & (1 << (kMeans - 1 - i)));
    if (c.ingredient()) state.ingredient = advertised_ingredient(c.ingredient()); // the original confuses the number with the place in the list
    w.set_button_text(kIngredient, ingredient(c.ingredient()));
    w.set_button_text(kRival, rival(g, c.against()));
    set_slider(w, kCost, 10'000, c.daily_cost());
    show_price(w, kCostText, c.daily_cost());
    show_effect(g, w);
    for (int32_t group = 0; group < kGuestGroups; ++group) show_mood(w, kMoods, group, bar_length(c.rating_for(own.number(), group)), texts()[kRating]);
}
void on_town_advertising_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    Game& g = game();
    AdCampaign& advertising = campaign();
    switch (note) {
    case gui::Note::Button:
        if (id == kHelp) return help(g, "st_werbung.txt", kTitle);
        if (id == kStart) return start_or_stop(g, w);
        if (id >= kFirstMeans && id < kFirstMeans + kMeans) {
            const int32_t bit = 1 << (kMeans - 1 - (id - kFirstMeans)), all = (1 << kMeans) - 1;
            advertising.praises() = value == 1 ? advertising.praises() | bit : advertising.praises() & (all ^ bit);
        }
        switch (id) {
        case kSlogan: list_slogans(g); break;
        case kSloganBefore: turn_slogans(w, -1); break;
        case kSloganNext: turn_slogans(w, 1); break;
        case kIngredientBefore: turn_ingredients(w, -1); break;
        case kIngredient: list_ingredients(g); break;
        case kIngredientNext: turn_ingredients(w, 1); break;
        case kRivalBefore: set_rival(g, w, g.previous_company(advertising.against(), false)); break;
        case kRival: list_rivals(g); break;
        case kRivalNext: set_rival(g, w, g.next_company(advertising.against(), false)); break;
        default: break;
        }
        if (id <= kElements || id >= kElementsEnd) return;               // a button of another kind of window
        break;
    case gui::Note::Slider:
        if (id != kCost) return;
        advertising.daily_cost() = int32_t(value);
        advertising.start(true, g.own_player_company()); // also when it was stopped
        return show_ratings(g, w);
    case gui::Note::SliderChanged:
        if (id != kCost) return;
        advertising.daily_cost() = int32_t(value);
        show_price(w, kCostText, advertising.daily_cost());
        break;
    case gui::Note::Answer:
        if (id == kSloganChosen) {
            advertising.slogan() = g.dialog_position();
            w.set_button_text(kSlogan, slogan(advertising.slogan()));
        } else if (id == kAdvertisedIngredientChosen) {
            choose_ingredient(w, g.dialog_position());
            return show_ratings(g, w);
        } else if (id == kComparedRivalChosen) set_rival(g, w, g.dialog_position() ? g.dialog_position() : -1);
        else return;
        break;
    default: return;
    }
    show_effect(g, w);
    show_ratings(g, w);
}
} // namespace pc2::sim
