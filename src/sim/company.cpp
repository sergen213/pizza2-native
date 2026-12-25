#include "sim/company.h"
#include <algorithm>
#include <cstring>
#include <iterator>
#include "sim/ad_campaign.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company_ports.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/items.h"
#include "sim/player.h"
#include "sim/recipe.h"
#include "sim/restaurant.h"
#include "sim/warehouse.h"

namespace pc2::sim {
namespace {
CompanyPorts* g_ports = nullptr;
void create_lists(Company& c) {
    for (List* l : {&c.recipes(), &c.campaigns(), &c.restaurants(), &c.accounts(), &c.warehouses(), &c.scores(), &c.staff()}) l->create(0);
}
template <class T> void destroy_items(const List& l) { for (T* o : items<T>(l)) company_ports().destroy(o); }
void release_items(const List& l) { for (Object* o : items<Object>(l)) host().release(o); }
} // namespace
CompanyPorts& company_ports() { return *g_ports; }
void set_company_ports(CompanyPorts& p) { g_ports = &p; }

Company* Company::create(int32_t leader) {
    constexpr int32_t kFull = 100;
    create_lists(*this);
    vtable() = host().vtable(Class::Company);
    number() = -1;
    contest_entry() = -1;
    player() = leader;
    guard_level() = thug_level() = gangster_level() = 1;
    money() = 0;
    automatic() = 0;
    contest_recipe() = nullptr;
    headquarters() = nullptr;
    contests_won() = contests_started() = headquarters_level_since() = hours_in_debt() = missions_achieved() = missions_failed() = 0;
    std::fill_n(&annoyances(), 9, 0);                                   // nine kinds of crimes
    std::fill_n(protection_price(), kCompanies, 0);
    std::fill_n(protects(), kCompanies, uint8_t(0));
    std::fill_n(protection_hours(), kCompanies, 0);
    std::fill_n(protection_income(), kCompanies, 0);
    // Nobody knows yet what these are. They are part of saved games.
    field<int32_t>(0x1e4) = 1;
    field<int32_t>(0x1e0) = 0;
    std::fill_n(&field<int32_t>(0xf0), 3, kFull);
    std::fill_n(&field<uint8_t>(0xe4), 10, uint8_t(0));

    open_account();
    auto* const a = static_cast<AdCampaign*>(host().allocate(AdCampaign::kBytes));
    company_ports().create_advertising(a, AdCampaign::Kind::Company);
    campaigns().add(a);
    return this;
}
Company* Company::load(Reader& in) {
    create_lists(*this);
    vtable() = host().vtable(Class::Company);
    read(in);
    return this;
}
// Running advertising is not deleted by the original either.
void Company::destroy() {
    vtable() = host().vtable(Class::Company);
    destroy_items<Restaurant>(restaurants());
    restaurants().clear();
    destroy_items<Account>(accounts());
    accounts().clear();
    destroy_items<Recipe>(recipes());
    destroy_items<Object>(warehouses());
    release_items(staff());
    release_items(scores());
    if (contest_recipe()) company_ports().destroy(contest_recipe().get());
    for (List* l : {&staff(), &scores(), &warehouses(), &accounts(), &restaurants(), &campaigns(), &recipes()}) l->destroy();
}
Company* Company::destroy_and_free(bool free) {
    destroy();
    if (free) host().release(this);
    return this;
}

// What a company has at the beginning is a gift: its cash is the same afterwards.
void Company::start_campaign() {
    constexpr double kMoreThanEnough = 1'000'000;
    constexpr int32_t kFirstRecipes = 3;
    const double before = money();
    money() = kMoreThanEnough;
    game().played_city().start_rival(*this);
    money() = before;
    for (int32_t i = 1; i <= kFirstRecipes; ++i) {
        auto* const r = static_cast<Recipe*>(host().allocate(Recipe::kBytes));
        r->invent(number(), int32_t(random().in_range(0, kGuestGroups - 1)), 2, game().current_city(), i);
        recipes().add(r);
        put_on_menu(r, true);
    }
}

Player* Company::leader() { return game().player(player()).get(); }
int32_t Company::colour_index() {
    constexpr uint32_t kColours[] = {0xc8, 0xedff, 0xff0000, 0xa600, 0xcd00cd, 0xe7e700, 0x65ff};   // red, green, blue from the lowest byte
    return int32_t(std::find(std::begin(kColours), std::end(kColours), colour()) - std::begin(kColours));
}
int32_t Company::level() { return headquarters() ? game().played_city().headquarters_level()[number()] : 0; }
void Company::lose_official_favour() {
    int32_t& a = game().played_city().official_favour()[number()];
    a = a * 8 / 10;
}

void Company::go_bankrupt(bool for_good) {
    CompanyPorts& ports = company_ports();
    // The number of those who are not in prison, but the first ones from the list: with somebody in prison others stay.
    for (int32_t i = available(kAll) - 1; i >= 0; --i) dismiss(staff().at<Henchman>(i)->person);
    for (int32_t i = campaigns().count - 1; i >= 0; --i) stop_advertising(campaigns().at<AdCampaign>(i), false);
    for (Restaurant* r : items<Restaurant>(restaurants())) if (r->manager()) r->dismiss(r->staff().at<Shift>(r->shift_of(r->manager().get())), false);

    City& city = game().played_city();
    if (Building* const b = headquarters().get()) {
        game().lock(false);
        if (for_good) city.start_work(*b, Work::Demolition, -1, BuildingType::Ruin, -1);
        else city.rebuild_as(*b, BuildingType::Residence);
        city.headquarters_level()[number()] = 0;
        headquarters() = nullptr;
        game().unlock();
    }
    if (for_good && number() == game().own_player_company()) {
        Player::Tasks& tasks = *game().player(0)->tasks();
        for (int i = 0; i < Player::Tasks::kActive; ++i) if (tasks.kind(i) == Player::Tasks::kStayInBusiness) lose_campaign();
    }
    ports.notify(Window::Main, Notice::CompanyChanged);
    if (number() == game().own_player_company()) ports.notify(Window::Main, Notice::OwnCompanyChanged);
}
} // namespace pc2::sim
