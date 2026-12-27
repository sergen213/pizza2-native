// Restaurants.
#include "sim/restaurant.h"
#include "game/internal.h"
#include "port/guest_io.h"
#include "port/internal.h"
#include "port/port.h"
#include "port/replacement.h"
#include "sim/game.h"
#include "sim/host.h"

namespace pc2::port {
using namespace guest;
namespace {
struct Ports final : sim::RestaurantPorts {
    sim::Hit& picked() override { return ref<sim::Hit>(0x57c618); }
} g_ports;

sim::Restaurant& restaurant_of(const Call& c) { return ref<sim::Restaurant>(c.r.ecx); }
void create(Call& c) {
    restaurant_of(c).construct(int(c.args[0]), int(c.args[1]), int(c.args[2]));
    c.r.eax = c.r.ecx;
}
void create_from_save(Call& c) {
    FileReader stream(c.args[0]);
    restaurant_of(c).construct(stream, ref<sim::Company>(c.args[1]));
    c.r.eax = c.r.ecx;
}
void load(Call& c) {
    FileReader stream(c.args[0]);
    restaurant_of(c).load(stream, ref<sim::Company>(c.args[1]));
}
void save(Call& c) {
    FileWriter stream(c.args[0]);
    restaurant_of(c).save(stream);
}
constexpr Replacement kFunctions[] = {
    native<&sim::Restaurant::account>                 (0x477c20, "account",                  {0x53, 0x55, 0x8b, 0xa9, 0xf8}),
    native<&sim::Restaurant::earn>                    (0x477c80, "earn",                     {0x8b, 0x44, 0x24, 0x0c, 0x83}),
    native<&sim::Restaurant::spend>                   (0x477e40, "spend",                    {0x8a, 0x44, 0x24, 0x0c, 0x83}),
    native<&sim::Restaurant::sales>                   (0x477f50, "sales",                    {0x83, 0xec, 0x08, 0x8b, 0x81}),
    native<&sim::Restaurant::income>                  (0x477fe0, "income",                   {0x83, 0xec, 0x08, 0x8b, 0x81}),
    native<&sim::Restaurant::expenses>                (0x478090, "expenses",                 {0x83, 0xec, 0x08, 0x8b, 0x81}),
    native<&sim::Restaurant::guests>                  (0x47a430, "guests",                   {0x8b, 0x15, 0x70, 0xc6, 0x57}),
    native<&sim::Restaurant::most_guests_of_a_day>    (0x47a4a0, "most guests of a day",     {0x8b, 0x15, 0x70, 0xc6, 0x57}),
    native<&sim::Restaurant::guests_of_yesterday>     (0x47a4f0, "guests of yesterday",      {0x53, 0x8b, 0x5c, 0x24, 0x08}),
    native<&sim::Restaurant::guests_of_today>         (0x47a540, "guests of today",          {0x53, 0x8b, 0x5c, 0x24, 0x08}),
    native<&sim::Restaurant::most_guests_of_yesterday>(0x47a590, "most guests of yesterday", {0x53, 0x55, 0x8b, 0x6c, 0x24}),
    native<&sim::Restaurant::sales_of_yesterday>      (0x47a5d0, "sales of yesterday",       {0xd9, 0x05, 0xe4, 0xc2, 0x55}),
    native<&sim::Restaurant::best_sales_of_yesterday> (0x47a620, "best sales of yesterday",  {0x51, 0x56, 0x57, 0xc7, 0x44}),
    native<&sim::Restaurant::expense_group>           (0x47a670, "expense group",            {0x51, 0xd9, 0x05, 0xe4, 0xc2}),
    native<&sim::Restaurant::highest_expense_group>   (0x47a7b0, "highest expense group",    {0x51, 0xa1, 0x70, 0xc6, 0x57}),
    native<&sim::Restaurant::lost_guests>             (0x47a820, "lost guests",              {0x56, 0x8b, 0x74, 0x24, 0x08}),
    native<&sim::Restaurant::statistic>               (0x47a850, "statistic",                {0x8b, 0x44, 0x24, 0x04, 0x83}),
    native<&sim::Restaurant::highest_statistic>       (0x47a8e0, "highest statistic",        {0x56, 0x33, 0xc0, 0x81, 0xc1}),

    native<&sim::Restaurant::temperature>         (0x478140, "temperature",          {0x56, 0x57, 0x8b, 0xf9, 0x6a}),
    native<&sim::Restaurant::cleanliness>         (0x4781b0, "cleanliness",          {0x8b, 0x81, 0xf4, 0x19, 0x00}),
    native<&sim::Restaurant::stock_level>         (0x4781e0, "stock level",          {0x53, 0x56, 0x8b, 0xb1, 0xac}),
    native<&sim::Restaurant::mean_motivation>     (0x478250, "mean motivation",      {0x53, 0x8b, 0x99, 0x14, 0x15}),
    native<&sim::Restaurant::job_load>            (0x4782a0, "job load",             {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&sim::Restaurant::menu_rating>         (0x478320, "menu rating",          {0x56, 0x57, 0x8b, 0xf9, 0x33}),
    native<&sim::Restaurant::price_rating>        (0x4783c0, "price rating",         {0x56, 0x57, 0x8b, 0xf9, 0x33}),
    native<&sim::Restaurant::advertising_rating>  (0x478420, "advertising rating",   {0x56, 0x8b, 0xf1, 0x8b, 0x0d}),
    native<&sim::Restaurant::rate_menu>           (0x4784e0, "rate menu",            {0x83, 0xec, 0x7c, 0x53, 0x55}),
    native<&sim::Restaurant::staff_rating>        (0x4787f0, "staff rating",         {0x8b, 0x44, 0x24, 0x04, 0x56}),
    native<&sim::Restaurant::rate_staff>          (0x478880, "rate staff",           {0x83, 0xec, 0x24, 0x53, 0x55}),
    native<&sim::rate_employee>                   (0x478ae0, "rate employee",        {0x83, 0xec, 0x14, 0x53, 0x33}),
    native<&sim::Restaurant::room_rating>         (0x478be0, "room rating",          {0x83, 0xec, 0x08, 0x53, 0x8b}),
    native<&sim::Restaurant::rate_room>           (0x478db0, "rate room",            {0xb8, 0x00, 0xc8, 0x00, 0x00}),
    native<&sim::Restaurant::rate_style>          (0x478eb0, "rate style",           {0x53, 0x56, 0x8b, 0xf1, 0x57}),
    native<&sim::Restaurant::rate_layout>         (0x478f60, "rate layout",          {0x81, 0xec, 0xe0, 0x00, 0x00}),
    native<&sim::Restaurant::measure_styles>      (0x479120, "measure styles",       {0x83, 0xec, 0x18, 0x33, 0xc0}),
    native<&sim::Restaurant::measure_uniformity>  (0x4791e0, "measure uniformity",   {0x83, 0xec, 0x08, 0x53, 0x56}),
    native<&sim::Restaurant::measure_style_purity>(0x479290, "measure style purity", {0x83, 0xec, 0x20, 0x33, 0xc0}),
    native<&sim::Restaurant::measure_fullness>    (0x4793b0, "measure fullness",     {0x83, 0xec, 0x0c, 0x8b, 0x44}),
    native<&sim::Restaurant::is_seat>             (0x479460, "is seat",              {0x8b, 0x89, 0xe0, 0x14, 0x00}),
    native<&sim::Restaurant::count_seats>         (0x479530, "count seats",          {0x83, 0xec, 0x0c, 0x8b, 0x44}),
    native<&sim::Restaurant::measure_chairs>      (0x4795e0, "measure chairs",       {0x8b, 0x44, 0x24, 0x04, 0x56}),
    native<&sim::Restaurant::measure_evenness>    (0x479620, "measure evenness",     {0x83, 0xec, 0x1c, 0x89, 0x4c}),
    native<&sim::count_free_sides>                (0x479750, "count free sides",     {0x8b, 0x4c, 0x24, 0x04, 0x8b}),
    native<&sim::Restaurant::measure_free_sides>  (0x479960, "measure free sides",   {0x83, 0xec, 0x0c, 0x8b, 0x44}),
    native<&sim::Restaurant::measure_decoration>  (0x479a40, "measure decoration",   {0x56, 0x57, 0x8b, 0xf1, 0x6a}),
    native<&sim::Restaurant::measure_extras>      (0x479ab0, "measure extras",       {0x56, 0x8b, 0xf1, 0x6a, 0x03}),
    native<&sim::Restaurant::measure_ovens>       (0x479ae0, "measure ovens",        {0x56, 0x8b, 0xf1, 0x6a, 0x05}),
    native<&sim::count_crowding>                  (0x479b00, "count crowding",       {0x81, 0xec, 0x00, 0x05, 0x00}),
    native<&sim::Restaurant::is_cold>             (0x479c20, "is cold",              {0x56, 0x8b, 0xf1, 0x8b, 0x0d}),
    native<&sim::Restaurant::measure_faults>      (0x479ca0, "measure faults",       {0x51, 0x53, 0x56, 0x57, 0x8b}),
    native<&sim::Restaurant::condition>           (0x479db0, "condition",            {0x81, 0xec, 0xa4, 0x00, 0x00}),
    native<&sim::Restaurant::rate_comfort>        (0x479ef0, "rate comfort",         {0x83, 0xec, 0x40, 0x53, 0x55}),
    native<&sim::Restaurant::people_bonus>        (0x47a000, "people bonus",         {0x81, 0xec, 0xec, 0x00, 0x00}),
    native<&sim::Restaurant::rating>              (0x47a3b0, "rating",               {0x53, 0x55, 0x56, 0x57, 0x8b}),
    native<&sim::Restaurant::count_staff>         (0x47aac0, "count staff",          {0x51, 0x55, 0x8b, 0xe9, 0x56}),
    native<&sim::Restaurant::purchase_factor>     (0x47ab20, "purchase factor",      {0x51, 0x56, 0x8b, 0xf1, 0x8b}),
    native<&sim::Restaurant::courtesy_bonus>      (0x47aba0, "courtesy bonus",       {0x56, 0x8b, 0xf1, 0x8b, 0x8e}),
    native<&sim::Restaurant::speed_factor>        (0x47ac10, "speed factor",         {0x51, 0x56, 0x8b, 0xf1, 0x8b}),
    native<&sim::Restaurant::pressure_effect>     (0x47aca0, "pressure effect",      {0x56, 0x8b, 0xf1, 0x8b, 0x8e}),
    native<&sim::Restaurant::baking_steps>        (0x47acf0, "baking steps",         {0x83, 0xec, 0x10, 0x56, 0x8b}),
    native<&sim::Restaurant::heaters_needed>      (0x47c830, "heaters needed",       {0x56, 0x57, 0x8b, 0xf9, 0x6a}),
    native<&sim::Restaurant::mean_grade>          (0x47c8a0, "mean grade",           {0x83, 0xec, 0x34, 0x33, 0xc0}),
    native<&sim::Restaurant::mean_condition>      (0x47c9a0, "mean condition",       {0x83, 0xec, 0x08, 0x55, 0x8b}),
    native<&sim::Restaurant::mean_grade_of>       (0x47ca80, "mean grade of",        {0x83, 0xec, 0x0c, 0x55, 0x8b}),
    native<&sim::Restaurant::mean_oven_size>      (0x47cb70, "mean oven size",       {0x83, 0xec, 0x0c, 0x8b, 0x81}),
    native<&sim::Restaurant::count_furniture>     (0x47cc10, "count furniture",      {0x51, 0x56, 0x57, 0x8b, 0xf9}),
    native<&sim::Restaurant::count_same>          (0x47cc70, "count same",           {0x55, 0x56, 0x57, 0x8b, 0xf9}),
    native<&sim::Restaurant::count_group>         (0x47ccd0, "count group",          {0x51, 0x56, 0x57, 0x8b, 0xf9}),
    native<&sim::Restaurant::furniture_at>        (0x47cd30, "furniture at",         {0x53, 0x55, 0x8b, 0xe9, 0x56}),
    native<&sim::Restaurant::most_common>         (0x47cd80, "most common",          {0x83, 0xec, 0x0c, 0x53, 0x55}),
    native<&sim::Restaurant::baking_rating>       (0x47d910, "baking rating",        {0x83, 0xec, 0x0c, 0x53, 0x55}),

    native<&sim::Restaurant::is_on_shift>     (0x477120, "is on shift",      {0x55, 0x8b, 0xa9, 0x14, 0x15}),
    native<&sim::Restaurant::remove_own_pizza>(0x477b80, "remove own pizza", {0x56, 0x8b, 0xf1, 0x8b, 0x46}),
    native<&sim::Restaurant::set_own_pizza>   (0x477bd0, "set own pizza",    {0x8b, 0x44, 0x24, 0x04, 0x56}),
    native<&sim::Restaurant::dismiss>         (0x47a9d0, "dismiss",          {0x51, 0x8b, 0x44, 0x24, 0x08}),
    native<&sim::Restaurant::shift_of>        (0x47c370, "shift of",         {0x53, 0x55, 0x8b, 0x6c, 0x24}),
    native<&sim::Restaurant::hire>            (0x47c3e0, "hire",             {0x83, 0xec, 0x0c, 0x53, 0x55}),
    native<&sim::Restaurant::baking_time>     (0x47d340, "baking time",      {0x83, 0xec, 0x0c, 0x53, 0x55}),
    native<&sim::Restaurant::count_present>   (0x47e400, "count present",    {0x51, 0x56, 0x57, 0x8b, 0xb9}),
    native<&sim::Restaurant::is_open>         (0x47e470, "is open",          {0x83, 0xec, 0x08, 0x56, 0x8b}),
    native<&sim::Restaurant::check_staff>     (0x47ec70, "check staff",      {0x53, 0x8b, 0xd9, 0x8b, 0x0d}),
    native<&sim::Restaurant::check_stock>     (0x47ed20, "check stock",      {0x83, 0xec, 0x08, 0x53, 0x55}),
    native<&sim::Restaurant::check_menu>      (0x47edc0, "check menu",       {0x53, 0x56, 0x8b, 0xf1, 0x57}),
    native<&sim::Restaurant::menu_changed>    (0x47ee50, "menu changed",     {0xc7, 0x81, 0x14, 0x17, 0x00}),
    native<&sim::Restaurant::check_equipment> (0x47f100, "check equipment",  {0x53, 0x55, 0x56, 0x8b, 0xf1}),
    native<&sim::Restaurant::check_all>       (0x47fb70, "check all",        {0x56, 0x8b, 0xf1, 0x83, 0x7e}),
    native<&sim::Restaurant::staff_changed>   (0x4805d0, "staff changed",    {0x51, 0x53, 0x55, 0x8b, 0xe9}),
    native<&sim::Restaurant::update_speeds>   (0x480690, "update speeds",    {0x55, 0x8b, 0xec, 0x83, 0xe4}),
    native<&sim::Restaurant::add_pressure>    (0x480740, "add pressure",     {0x8b, 0x81, 0xd4, 0x14, 0x00}),
    native<&sim::Restaurant::motivation_loss> (0x480760, "motivation loss",  {0x83, 0xec, 0x08, 0x8b, 0x81}),

    native<&sim::Restaurant::drop_litter>        (0x477190, "drop litter",         {0x64, 0xa1, 0x00, 0x00, 0x00}),
    native<&sim::Restaurant::remove_furniture>   (0x47c5b0, "remove furniture",    {0x8b, 0x44, 0x24, 0x04, 0x56}),
    native<&sim::Restaurant::clear_room>         (0x47c5e0, "clear room",          {0x83, 0xec, 0x08, 0x55, 0x56}),
    native<&sim::Restaurant::remove_all_litter>  (0x47c730, "remove all litter",   {0x57, 0x8b, 0xf9, 0xe8, 0x18}),
    native<&sim::Restaurant::start_furnishing>   (0x47c7b0, "start furnishing",    {0x8b, 0x44, 0x24, 0x04, 0x89}),
    native<&sim::Restaurant::finish_furnishing>  (0x47c7d0, "finish furnishing",   {0x56, 0x8b, 0xf1, 0xd9, 0x86}),
    native<&sim::Restaurant::stands_at_table>    (0x47ce50, "stands at table",     {0x53, 0x55, 0x56, 0x57, 0x8b}),
    native<&sim::Restaurant::count_usable_chairs>(0x47d010, "count usable chairs", {0x51, 0x53, 0x8b, 0xd9, 0x57}),
    native<&sim::Restaurant::find_free_chair>    (0x47d080, "find free chair",     {0x81, 0xec, 0xd4, 0x07, 0x00}),
    native<&sim::Restaurant::furniture_of>       (0x47d270, "furniture of",        {0x6a, 0xff, 0x68, 0xab, 0x7f}),
    native<&sim::Restaurant::add_furniture>      (0x47e0e0, "add furniture",       {0x56, 0x57, 0x8b, 0x7c, 0x24}),
    native<&sim::Restaurant::furniture_at>       (0x47e130, "furniture at",        {0x53, 0x8b, 0xd9, 0x55, 0x56}),
    native<&sim::Restaurant::furniture_on>       (0x47e180, "furniture on",        {0x53, 0x8b, 0xd9, 0x55, 0x56}),
    native<&sim::Restaurant::litter_on>          (0x47e1d0, "litter on",           {0x53, 0x55, 0x56, 0x57, 0x8b}),
    native<&sim::Restaurant::wear_out>           (0x47f180, "wear out",            {0x83, 0xec, 0x14, 0x53, 0x33}),
    native<&sim::Restaurant::repair_by_manager>  (0x47f210, "repair by manager",   {0x51, 0x8b, 0x81, 0xc4, 0x14}),
    native<&sim::Restaurant::repair_price>       (0x47f230, "repair price",        {0x8b, 0x41, 0x30, 0x8b, 0x0d}),
    native<&sim::Restaurant::repair_all>         (0x47f2e0, "repair all",          {0x83, 0xec, 0x08, 0x53, 0x55}),
    native<&sim::Restaurant::remove_litter>      (0x4803c0, "remove litter",       {0x83, 0xec, 0x14, 0x56, 0x57}),
    native<&sim::Restaurant::nearest_litter>     (0x480460, "nearest litter",      {0x81, 0xec, 0x2c, 0x03, 0x00}),
    native<&sim::Restaurant::repair>             (0x480a70, "repair",              {0x56, 0x57, 0x8b, 0x7c, 0x24}),
    native<&sim::Restaurant::sell>               (0x480ab0, "sell",                {0x53, 0x8b, 0x5c, 0x24, 0x08}),
    native<&sim::Restaurant::owns>               (0x480bf0, "owns",                {0x53, 0x8b, 0xd9, 0x55, 0x56}),
    native<&sim::Restaurant::sell_from_room>     (0x481050, "sell and rejoin",     {0x53, 0x8b, 0x5c, 0x24, 0x08}),

    native<&sim::Restaurant::bake>              (0x47d4a0, "bake",               {0x55, 0x8b, 0xec, 0x83, 0xe4}),
    native<&sim::Restaurant::create_stocks>     (0x47e6e0, "create stocks",      {0x81, 0xec, 0x80, 0x02, 0x00}),
    native<&sim::Restaurant::choose_empty_stock>(0x47e750, "choose empty stock", {0x81, 0xec, 0xa8, 0x01, 0x00}),
    native<&sim::Restaurant::beside_stock>      (0x47e860, "beside stock",       {0x56, 0x8b, 0x74, 0x24, 0x08}),
    native<&sim::Restaurant::clear_stock>       (0x47e8c0, "clear stock",        {0x56, 0x57, 0x8b, 0x7c, 0x24}),
    native<&sim::Restaurant::deliver>           (0x47e930, "deliver",            {0x6a, 0xff, 0x68, 0x7b, 0x80}),
    native<&sim::Restaurant::stocks_changed>    (0x47ea30, "stocks changed",     {0x53, 0x8b, 0xd9, 0x55, 0x57}),
    native<&sim::Restaurant::remove_stock>      (0x47eab0, "remove stock",       {0x53, 0x55, 0x8b, 0x6c, 0x24}),
    native<&sim::Restaurant::throw_away>        (0x47eb30, "throw away",         {0x8b, 0x44, 0x24, 0x04, 0x56}),
    native<&sim::Restaurant::add_served>        (0x47eba0, "add served",         {0x8b, 0x44, 0x24, 0x04, 0x81}),
    native<&sim::Restaurant::order_of>          (0x47ebc0, "order of",           {0x53, 0x55, 0x8b, 0xa9, 0xd8}),
    native<&sim::Restaurant::remove_served>     (0x47ec00, "remove served",      {0x8b, 0x44, 0x24, 0x04, 0x56}),
    native<&sim::Restaurant::mean_freshness>    (0x47ee60, "mean freshness",     {0x51, 0x53, 0x55, 0x8b, 0xa9}),
    native<&sim::Restaurant::throw_away_stale>  (0x47eed0, "throw away stale",   {0x56, 0x57, 0x8b, 0xf9, 0x33}),
    native<&sim::Restaurant::stock>             (0x47f400, "stock",              {0x8b, 0x44, 0x24, 0x04, 0x6a}),
    native<&sim::Restaurant::remove_all_stocks> (0x47fd20, "remove all stocks",  {0x56, 0x8b, 0xf1, 0x8b, 0x86}),
    native<&sim::Restaurant::ingredient_factor> (0x47fd90, "ingredient factor",  {0x55, 0x56, 0x8b, 0xf1, 0x33}),
    native<&sim::Restaurant::choose_full_stock> (0x480c40, "choose full stock",  {0x6a, 0xff, 0x68, 0xd8, 0x80}),

    native<&sim::Restaurant::pass_hour>      (0x4773a0, "pass hour",       {0x83, 0xec, 0x0c, 0x55, 0x8b}),
    native<&sim::Restaurant::pass_day>       (0x477850, "pass day",        {0x6a, 0xff, 0x68, 0x2b, 0x7f}),
    native<&sim::Restaurant::close_books>    (0x47a920, "close books",     {0x56, 0x8b, 0xf1, 0x8b, 0x0d}),
    native<&sim::Restaurant::copy_reports>   (0x47c3c0, "copy reports",    {0x56, 0x57, 0x8b, 0x7c, 0x24}),
    native<&sim::Restaurant::forget_reports> (0x47c590, "forget reports",  {0x8d, 0x81, 0x4e, 0x15, 0x00}),
    native<&sim::Restaurant::count_guest>    (0x47db10, "count guest",     {0x8b, 0x44, 0x24, 0x08, 0x8b}),
    native<&sim::Restaurant::pass_slot>      (0x47ef30, "pass slot",       {0x51, 0x53, 0x55, 0x8b, 0xe9}),
    native<&sim::Restaurant::update_stars>   (0x47fbd0, "update stars",    {0x51, 0x53, 0x55, 0x56, 0x8b}),
    native<&sim::Restaurant::guest_came>     (0x47fd50, "guest came",      {0x8b, 0x44, 0x24, 0x04, 0x66}),
    native<&sim::Restaurant::hygiene_problem>(0x47ff10, "hygiene problem", {0x53, 0x8b, 0xd9, 0x56, 0x57}),
    native<&sim::Restaurant::staff_problem>  (0x47ffb0, "staff problem",   {0x53, 0x55, 0x56, 0x57, 0x8b}),
    native<&sim::Restaurant::crime_problem>  (0x480010, "crime problem",   {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&sim::Restaurant::is_warm_enough> (0x480b40, "is warm enough",  {0x83, 0xec, 0x20, 0xb8, 0x14}),
    native<&sim::Restaurant::add_victim>     (0x480fb0, "add victim",      {0x56, 0x8b, 0xf1, 0x8b, 0x86}),

    native<&sim::Restaurant::cleaner>                (0x477360, "cleaner",                 {0x56, 0x57, 0x8b, 0xf9, 0x33}),
    native<&sim::Restaurant::nearest_waiting_guest>  (0x47d150, "nearest waiting guest",   {0x83, 0xec, 0x08, 0x56, 0x8b}),
    native<&sim::Restaurant::add_order>              (0x47d210, "add order",               {0x8b, 0x44, 0x24, 0x04, 0x81}),
    native<&sim::Restaurant::add_meal>               (0x47d230, "add meal",                {0x8b, 0x44, 0x24, 0x04, 0x81}),
    native<&sim::Restaurant::add_delivery>           (0x47d250, "add delivery",            {0x8b, 0x44, 0x24, 0x04, 0x81}),
    native<&sim::Restaurant::request_change>         (0x47f420, "request change",          {0x8b, 0x44, 0x24, 0x04, 0x55}),
    native<&sim::Restaurant::do_pending_change>      (0x47f470, "do pending change",       {0x53, 0x56, 0x8b, 0xf1, 0x57}),
    native<&sim::Restaurant::expel>                  (0x47f5c0, "expel",                   {0x8b, 0x89, 0xf0, 0x16, 0x00}),
    native<&sim::Restaurant::expel_intruders>        (0x47f5f0, "expel intruders",         {0x55, 0x8b, 0xe9, 0x56, 0x57}),
    native<&sim::Restaurant::remove_graffiti>        (0x47f670, "remove stink bombs",      {0x51, 0xa1, 0x70, 0xc6, 0x57}),
    native<&sim::Restaurant::wait_for_empty_room>    (0x47fa40, "wait for empty room",     {0x55, 0x56, 0x57, 0x8b, 0xf9}),
    native<&sim::Restaurant::finish_rebuilding>      (0x47fb40, "finish rebuilding",       {0x56, 0x8b, 0xf1, 0x8b, 0x0d}),
    native<&sim::Restaurant::belongs_to_user>        (0x47fd70, "belongs to user",         {0x56, 0x8b, 0xf1, 0x8b, 0x0d}),
    native<&sim::Restaurant::switch_off>             (0x47fe10, "switch off",              {0x8b, 0x44, 0x24, 0x04, 0x53}),
    native<&sim::Restaurant::switch_on>              (0x47fe70, "switch on",               {0x8b, 0x44, 0x24, 0x04, 0x53}),
    native<&sim::Restaurant::count_vermin>           (0x47fed0, "count vermin",            {0x56, 0x8b, 0xb1, 0xf0, 0x16}),
    native<&sim::Restaurant::count_guards>           (0x480060, "count guards",            {0x8b, 0x89, 0xf0, 0x16, 0x00}),
    native<&sim::Restaurant::count_litter>           (0x480050, "count litter",            {0x8b, 0x81, 0xf4, 0x19, 0x00}),
    native<&sim::Restaurant::count_waiting_gangsters>(0x480070, "count waiting gangsters", {0x53, 0x56, 0x57, 0x8b, 0xf9}),
    native<&sim::Restaurant::count_police>           (0x4800c0, "count police",            {0x8b, 0x89, 0xf0, 0x16, 0x00}),
    native<&sim::Restaurant::count_attackers>        (0x4800d0, "count attackers",         {0x53, 0x56, 0x57, 0x8b, 0xf9}),
    native<&sim::Restaurant::count_suspects>         (0x480130, "count suspects",          {0x53, 0x8b, 0xd9, 0x55, 0x56}),
    native<&sim::Restaurant::frighten_guests>        (0x480200, "frighten guests",         {0x83, 0xec, 0x08, 0x53, 0x55}),
    native<&sim::Restaurant::is_locked>              (0x480880, "is locked",               {0x8b, 0x81, 0xf0, 0x16, 0x00}),
    native<&sim::Restaurant::set_locked>             (0x4808a0, "set locked",              {0x8b, 0x81, 0xf0, 0x16, 0x00}),
    native<&sim::Restaurant::furnish_as>             (0x4808c0, "furnish as",              {0x8b, 0x44, 0x24, 0x04, 0x8b}),
    native<&sim::Restaurant::breed_vermin>           (0x480900, "breed vermin",            {0x6a, 0xff, 0x68, 0xb8, 0x80}),
    native<&sim::Restaurant::count_guests>           (0x480ba0, "count guests",            {0x53, 0x56, 0x8b, 0xb1, 0xf0}),
    native<&sim::Restaurant::is_seat_taken>          (0x480d20, "is seat taken",           {0x53, 0x55, 0x56, 0x57, 0x8b}),
    native<&sim::Restaurant::lose_chair>             (0x480d80, "lose chair",              {0x53, 0x55, 0x57, 0x8b, 0xf9}),
    native<&sim::Restaurant::update_company_sign>    (0x480e30, "update company sign",     {0x56, 0x57, 0x8b, 0xb9, 0xf0}),
    native<&sim::Restaurant::nearest_vermin>         (0x480e80, "nearest vermin",          {0x83, 0xec, 0x14, 0x8b, 0x44}),
    native<&sim::Restaurant::rename>                 (0x481010, "rename",                  {0x53, 0x56, 0x8b, 0xd1, 0x57}),
    native<&sim::Restaurant::set_pending_change>     (0x4810a0, "set pending change",      {0x8b, 0x44, 0x24, 0x04, 0x85}),
    native<&sim::Restaurant::forget_rivals>          (0x4810e0, "forget rivals",           {0x57, 0x8b, 0xf9, 0x8b, 0x87}),
    native<&sim::Restaurant::count_rivals>           (0x481140, "count rivals",            {0x56, 0x8b, 0xf1, 0x8b, 0x86}),

    {0x476b60, "create restaurant",             {0x6a, 0xff, 0x68, 0x5a, 0x7e}, create, 12, true},
    {0x477000, "create restaurant from a save", {0x6a, 0xff, 0x68, 0xee, 0x7e}, create_from_save, 8, true},
    {0x47b000, "load restaurant",               {0x64, 0xa1, 0x00, 0x00, 0x00}, load, 8, true},
    {0x47b9e0, "save restaurant",               {0x83, 0xec, 0x14, 0x53, 0x55}, save, 4, true},
    native<&sim::Restaurant::destroy_and_release>(0x476fe0, "destroy and release", {0x56, 0x8b, 0xf1, 0xe8, 0x38}),
    native<&sim::Restaurant::choose_name>        (0x477aa0, "choose name",         {0x83, 0xec, 0x0c, 0x53, 0x55}),
    native<&sim::Restaurant::move_into>          (0x47c2b0, "move into",           {0x64, 0xa1, 0x00, 0x00, 0x00}),
    native<&sim::Restaurant::destroy>            (0x47e220, "destroy",             {0x6a, 0xff, 0x68, 0x5e, 0x80}),
    native<&sim::Restaurant::show_flooring>      (0x47e5e0, "show flooring",       {0x81, 0xec, 0xa0, 0x00, 0x00}),
    native<&sim::Restaurant::show_style>         (0x47e6a0, "show walls",          {0x56, 0x8b, 0xf1, 0x57, 0x8b}),
    native<&sim::Restaurant::enlarge>            (0x47f780, "enlarge",             {0x6a, 0xff, 0x68, 0xa6, 0x80}),
    native<&sim::release_all>                    (0x47ec30, "release all",         {0x53, 0x56, 0x57, 0x8b, 0x7c}),

    native<&sim::Restaurant::pick_people>   (0x47db30, "pick people",    {0x83, 0xec, 0x24, 0xa1, 0x70}),
    native<&sim::Restaurant::pick_furniture>(0x47dd00, "pick furniture", {0x83, 0xec, 0x34, 0x56, 0x8b}),
    native<&sim::Restaurant::pick>          (0x47de40, "pick",           {0x6a, 0xff, 0x68, 0xcb, 0x7f}),
};
} // namespace

void connect_restaurant() { sim::set_restaurant_ports(g_ports); }
void install_restaurant() {
    install(kFunctions);
}
} // namespace pc2::port
