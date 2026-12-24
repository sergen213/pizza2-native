#include "sim/restaurant.h"
#include "game/internal.h"
#include "port/bind.h"
#include "port/internal.h"
#include "port/port.h"

namespace pc2::port {
using namespace guest;
namespace {
// The original's code and data that the restaurants still need. All of it lies outside their part of the program.
constexpr addr kAcceptedPrice = 0x489070, kCountPizzas = 0x4ddde0, kPizza = 0x4dde30, kPizzaPrice = 0x513bf0, kPizzaRating = 0x513b00;
constexpr addr kCampaignOf = 0x4e34a0, kCampaignRating = 0x50f870, kMeanCampaignRating = 0x50f840, kCountPeople = 0x4d2ae0, kOutsideTemperature = 0x4dc6a0;
constexpr addr kDrawFloorPlan = 0x4fbae0, kPlanToMap = 0x4fba90, kDirectionOf = 0x489b20, kSkill = 0x4d3f90, kSpeed = 0x4d3fc0, kHealth = 0x4d3fe0, kAbility = 0x4d4000;
constexpr addr kMissionActive = 0x503250, kMissionProgress = 0x502f10, kLeftDebt = 0x4e3be0, kShowNumber = 0x54bf70, kSendToView = 0x5301c0;
constexpr uint32_t kUsualPrice = uint32_t(-999), kEverything = uint32_t(-1);

uint32_t at(const void* p) { return to_guest(p); }

struct Ports final : sim::RestaurantPorts {
    sim::Game& game() override { return *ref<Ptr<sim::Game>>(game::kGame); }
    addr game_field(uint32_t offset) { return game().field<addr>(offset); }
    addr first_players(uint32_t offset) { return game().player(0)->field<addr>(offset); }

    void notify(Notice n) override {
        struct Message { uint32_t view, number; };
        constexpr Message kMessages[] = {{0x264, 0xfffe79b8}};
        const Message& m = kMessages[int(n)];
        if (const addr view = game_field(m.view)) thiscall(kSendToView, view, {m.number, 0x23, 0});
    }
    void show_money(int64_t before, int64_t change) override {
        const addr display = game_field(0x2d9c);
        if (!display) return;
        const auto show = [&](int64_t v, uint32_t which) { thiscall(kShowNumber, display, {uint32_t(v), uint32_t(v >> 32), which}); };
        show(before, 0);
        show(ref<int64_t>(display + 0x1b0) + change, 1);
    }
    void mission_income(int32_t amount) override {
        for (const uint32_t mission : {0x14u, 0x17u}) thiscall(kMissionActive, first_players(0xa8), {mission, kEverything});
        for (const uint32_t mission : {0x14u, 0x17u}) thiscall(kMissionProgress, first_players(0xa8), {mission, uint32_t(amount), kEverything});
    }
    void left_debt(sim::Company& c) override { thiscall(kLeftDebt, at(&c)); }

    double accepted_price(sim::City& c, int type) override { thiscall(kAcceptedPrice, at(&game()), {at(&c), uint32_t(type)}); return take_float(); }
    int count_pizzas(sim::Company& c) override { return int(thiscall(kCountPizzas, at(&c))); }
    sim::Pizza* pizza(sim::Company& c, int i) override { return ptr<sim::Pizza>(thiscall(kPizza, at(&c), {uint32_t(i)})); }
    double pizza_price(sim::Pizza& p, sim::Restaurant& r) override { thiscall(kPizzaPrice, at(&p), {at(&r), kUsualPrice}); return take_float(); }
    int pizza_rating(sim::Pizza& p, sim::Restaurant& r, int type, float price) override { return int(thiscall(kPizzaRating, at(&p), {at(&r), uint32_t(type), bits(price)})); }
    void* campaign(sim::Company& c, int restaurant) override {
        const addr campaign = thiscall(kCampaignOf, at(&c), {uint32_t(restaurant)});
        return campaign && ref<int32_t>(campaign + 4) ? ptr(campaign) : nullptr;
    }
    int campaign_rating(void* campaign, int company, int type) override {
        return int(type == sim::kAll ? thiscall(kMeanCampaignRating, at(campaign), {uint32_t(company)}) : thiscall(kCampaignRating, at(campaign), {uint32_t(company), uint32_t(type)}));
    }
    int count_people(sim::Building& b, int kind) override { return int(thiscall(kCountPeople, at(&b), {uint32_t(kind)})); }
    int outside_temperature(sim::City& c) override { return int(thiscall(kOutsideTemperature, at(&c))); }
    void draw_floor_plan(sim::Map& map, sim::FloorPlan& plan) override {
        const StackMemory copy(sizeof plan);    // the native stack is out of reach for original code
        std::memset(ptr(copy.at()), 0, sizeof plan);
        thiscall(kDrawFloorPlan, game_field(0x90), {at(&map), copy.at()});
        std::memcpy(&plan, ptr(copy.at()), sizeof plan);
    }
    void plan_to_map(sim::Map& map, int column, int row, int& map_column, int& map_row) override {
        const StackMemory out(8);
        thiscall(kPlanToMap, game_field(0x90), {at(&map), uint32_t(column), uint32_t(row), out.at(), out.at(4)});
        map_column = ref<int32_t>(out.at());
        map_row = ref<int32_t>(out.at(4));
    }
    int direction_of(sim::Furniture& f, int graphic) override { return int(thiscall(kDirectionOf, at(&game()), {uint32_t(graphic), uint32_t(f.type()), uint32_t(f.variant())})); }

    int skill(sim::Employee& e) override { return int(thiscall(kSkill, at(&e))); }
    int speed(sim::Employee& e) override { return int(thiscall(kSpeed, at(&e))); }
    int health(sim::Employee& e) override { return int(thiscall(kHealth, at(&e))); }
    int ability(sim::Employee& e) override { return int(thiscall(kAbility, at(&e))); }
} g_ports;

template <auto Fn> void install(addr function, const char* name, std::array<uint8_t, 5> expected) {
    replace(function, name, expected, detail::Bound<Fn>::handle, detail::Bound<Fn>::bytes);
}
} // namespace

void install_restaurant() {
    sim::set_restaurant_ports(g_ports);
    install<&sim::Restaurant::account>(0x477c20, "account", {0x53, 0x55, 0x8b, 0xa9, 0xf8});
    install<&sim::Restaurant::earn>(0x477c80, "earn", {0x8b, 0x44, 0x24, 0x0c, 0x83});
    install<&sim::Restaurant::spend>(0x477e40, "spend", {0x8a, 0x44, 0x24, 0x0c, 0x83});
    install<&sim::Restaurant::sales>(0x477f50, "sales", {0x83, 0xec, 0x08, 0x8b, 0x81});
    install<&sim::Restaurant::income>(0x477fe0, "income", {0x83, 0xec, 0x08, 0x8b, 0x81});
    install<&sim::Restaurant::expenses>(0x478090, "expenses", {0x83, 0xec, 0x08, 0x8b, 0x81});
    install<&sim::Restaurant::guests>(0x47a430, "guests", {0x8b, 0x15, 0x70, 0xc6, 0x57});
    install<&sim::Restaurant::most_guests_of_a_day>(0x47a4a0, "most guests of a day", {0x8b, 0x15, 0x70, 0xc6, 0x57});
    install<&sim::Restaurant::guests_of_yesterday>(0x47a4f0, "guests of yesterday", {0x53, 0x8b, 0x5c, 0x24, 0x08});
    install<&sim::Restaurant::guests_of_today>(0x47a540, "guests of today", {0x53, 0x8b, 0x5c, 0x24, 0x08});
    install<&sim::Restaurant::most_guests_of_yesterday>(0x47a590, "most guests of yesterday", {0x53, 0x55, 0x8b, 0x6c, 0x24});
    install<&sim::Restaurant::sales_of_yesterday>(0x47a5d0, "sales of yesterday", {0xd9, 0x05, 0xe4, 0xc2, 0x55});
    install<&sim::Restaurant::best_sales_of_yesterday>(0x47a620, "best sales of yesterday", {0x51, 0x56, 0x57, 0xc7, 0x44});
    install<&sim::Restaurant::expense_group>(0x47a670, "expense group", {0x51, 0xd9, 0x05, 0xe4, 0xc2});
    install<&sim::Restaurant::highest_expense_group>(0x47a7b0, "highest expense group", {0x51, 0xa1, 0x70, 0xc6, 0x57});
    install<&sim::Restaurant::lost_guests>(0x47a820, "lost guests", {0x56, 0x8b, 0x74, 0x24, 0x08});
    install<&sim::Restaurant::statistic>(0x47a850, "statistic", {0x8b, 0x44, 0x24, 0x04, 0x83});
    install<&sim::Restaurant::highest_statistic>(0x47a8e0, "highest statistic", {0x56, 0x33, 0xc0, 0x81, 0xc1});

    install<&sim::Restaurant::temperature>(0x478140, "temperature", {0x56, 0x57, 0x8b, 0xf9, 0x6a});
    install<&sim::Restaurant::cleanliness>(0x4781b0, "cleanliness", {0x8b, 0x81, 0xf4, 0x19, 0x00});
    install<&sim::Restaurant::stock_level>(0x4781e0, "stock level", {0x53, 0x56, 0x8b, 0xb1, 0xac});
    install<&sim::Restaurant::mean_motivation>(0x478250, "mean motivation", {0x53, 0x8b, 0x99, 0x14, 0x15});
    install<&sim::Restaurant::job_load>(0x4782a0, "job load", {0xa1, 0x70, 0xc6, 0x57, 0x00});
    install<&sim::Restaurant::menu_rating>(0x478320, "menu rating", {0x56, 0x57, 0x8b, 0xf9, 0x33});
    install<&sim::Restaurant::price_rating>(0x4783c0, "price rating", {0x56, 0x57, 0x8b, 0xf9, 0x33});
    install<&sim::Restaurant::advertising_rating>(0x478420, "advertising rating", {0x56, 0x8b, 0xf1, 0x8b, 0x0d});
    install<&sim::Restaurant::rate_menu>(0x4784e0, "rate menu", {0x83, 0xec, 0x7c, 0x53, 0x55});
    install<&sim::Restaurant::staff_rating>(0x4787f0, "staff rating", {0x8b, 0x44, 0x24, 0x04, 0x56});
    install<&sim::Restaurant::rate_staff>(0x478880, "rate staff", {0x83, 0xec, 0x24, 0x53, 0x55});
    install<&sim::rate_employee>(0x478ae0, "rate employee", {0x83, 0xec, 0x14, 0x53, 0x33});
    install<&sim::Restaurant::room_rating>(0x478be0, "room rating", {0x83, 0xec, 0x08, 0x53, 0x8b});
    install<&sim::Restaurant::rate_room>(0x478db0, "rate room", {0xb8, 0x00, 0xc8, 0x00, 0x00});
    install<&sim::Restaurant::rate_style>(0x478eb0, "rate style", {0x53, 0x56, 0x8b, 0xf1, 0x57});
    install<&sim::Restaurant::rate_layout>(0x478f60, "rate layout", {0x81, 0xec, 0xe0, 0x00, 0x00});
    install<&sim::Restaurant::measure_styles>(0x479120, "measure styles", {0x83, 0xec, 0x18, 0x33, 0xc0});
    install<&sim::Restaurant::measure_uniformity>(0x4791e0, "measure uniformity", {0x83, 0xec, 0x08, 0x53, 0x56});
    install<&sim::Restaurant::measure_style_purity>(0x479290, "measure style purity", {0x83, 0xec, 0x20, 0x33, 0xc0});
    install<&sim::Restaurant::measure_fullness>(0x4793b0, "measure fullness", {0x83, 0xec, 0x0c, 0x8b, 0x44});
    install<&sim::Restaurant::is_seat>(0x479460, "is seat", {0x8b, 0x89, 0xe0, 0x14, 0x00});
    install<&sim::Restaurant::count_seats>(0x479530, "count seats", {0x83, 0xec, 0x0c, 0x8b, 0x44});
    install<&sim::Restaurant::measure_chairs>(0x4795e0, "measure chairs", {0x8b, 0x44, 0x24, 0x04, 0x56});
    install<&sim::Restaurant::measure_evenness>(0x479620, "measure evenness", {0x83, 0xec, 0x1c, 0x89, 0x4c});
    install<&sim::count_free_sides>(0x479750, "count free sides", {0x8b, 0x4c, 0x24, 0x04, 0x8b});
    install<&sim::Restaurant::measure_free_sides>(0x479960, "measure free sides", {0x83, 0xec, 0x0c, 0x8b, 0x44});
    install<&sim::Restaurant::measure_decoration>(0x479a40, "measure decoration", {0x56, 0x57, 0x8b, 0xf1, 0x6a});
    install<&sim::Restaurant::measure_extras>(0x479ab0, "measure extras", {0x56, 0x8b, 0xf1, 0x6a, 0x03});
    install<&sim::Restaurant::measure_ovens>(0x479ae0, "measure ovens", {0x56, 0x8b, 0xf1, 0x6a, 0x05});
    install<&sim::count_crowding>(0x479b00, "count crowding", {0x81, 0xec, 0x00, 0x05, 0x00});
    install<&sim::Restaurant::is_cold>(0x479c20, "is cold", {0x56, 0x8b, 0xf1, 0x8b, 0x0d});
    install<&sim::Restaurant::measure_faults>(0x479ca0, "measure faults", {0x51, 0x53, 0x56, 0x57, 0x8b});
    install<&sim::Restaurant::condition>(0x479db0, "condition", {0x81, 0xec, 0xa4, 0x00, 0x00});
    install<&sim::Restaurant::rate_comfort>(0x479ef0, "rate comfort", {0x83, 0xec, 0x40, 0x53, 0x55});
    install<&sim::Restaurant::people_bonus>(0x47a000, "people bonus", {0x81, 0xec, 0xec, 0x00, 0x00});
    install<&sim::Restaurant::rating>(0x47a3b0, "rating", {0x53, 0x55, 0x56, 0x57, 0x8b});
    install<&sim::Restaurant::count_staff>(0x47aac0, "count staff", {0x51, 0x55, 0x8b, 0xe9, 0x56});
    install<&sim::Restaurant::purchase_factor>(0x47ab20, "purchase factor", {0x51, 0x56, 0x8b, 0xf1, 0x8b});
    install<&sim::Restaurant::courtesy_bonus>(0x47aba0, "courtesy bonus", {0x56, 0x8b, 0xf1, 0x8b, 0x8e});
    install<&sim::Restaurant::speed_factor>(0x47ac10, "speed factor", {0x51, 0x56, 0x8b, 0xf1, 0x8b});
    install<&sim::Restaurant::pressure_effect>(0x47aca0, "pressure effect", {0x56, 0x8b, 0xf1, 0x8b, 0x8e});
    install<&sim::Restaurant::baking_steps>(0x47acf0, "baking steps", {0x83, 0xec, 0x10, 0x56, 0x8b});
    install<&sim::Restaurant::heaters_needed>(0x47c830, "heaters needed", {0x56, 0x57, 0x8b, 0xf9, 0x6a});
    install<&sim::Restaurant::mean_grade>(0x47c8a0, "mean grade", {0x83, 0xec, 0x34, 0x33, 0xc0});
    install<&sim::Restaurant::mean_condition>(0x47c9a0, "mean condition", {0x83, 0xec, 0x08, 0x55, 0x8b});
    install<&sim::Restaurant::mean_grade_of>(0x47ca80, "mean grade of", {0x83, 0xec, 0x0c, 0x55, 0x8b});
    install<&sim::Restaurant::mean_oven_size>(0x47cb70, "mean oven size", {0x83, 0xec, 0x0c, 0x8b, 0x81});
    install<&sim::Restaurant::count_furniture>(0x47cc10, "count furniture", {0x51, 0x56, 0x57, 0x8b, 0xf9});
    install<&sim::Restaurant::count_same>(0x47cc70, "count same", {0x55, 0x56, 0x57, 0x8b, 0xf9});
    install<&sim::Restaurant::count_group>(0x47ccd0, "count group", {0x51, 0x56, 0x57, 0x8b, 0xf9});
    install<&sim::Restaurant::furniture_at>(0x47cd30, "furniture at", {0x53, 0x55, 0x8b, 0xe9, 0x56});
    install<&sim::Restaurant::most_common>(0x47cd80, "most common", {0x83, 0xec, 0x0c, 0x53, 0x55});
    install<&sim::Restaurant::baking_rating>(0x47d910, "baking rating", {0x83, 0xec, 0x0c, 0x53, 0x55});
    install<&sim::Restaurant::is_on_shift>(0x477120, "is on shift", {0x55, 0x8b, 0xa9, 0x14, 0x15});
}
} // namespace pc2::port
