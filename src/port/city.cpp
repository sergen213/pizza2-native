// The towns.
#include "sim/archives.h"
#include "sim/city.h"
#include "sim/city_work_ports.h"
#include "sim/settings.h"
#include "sim/stream.h"
#include "core/log.h"
#include "port/guest_io.h"
#include "port/internal.h"
#include "port/port.h"
#include "port/replacement.h"

namespace pc2::port {
using namespace guest;
namespace {
using namespace sim;

constexpr addr kSettings = 0x57bb20;

struct Ports final : CityWorkPorts {
    GameSettings& settings() override { return ref<GameSettings>(kSettings); }
    void report_unknown_word(const char* word) override { log::warn(log::Cat::App, "unknown word in the file of a city: {}", word); }
} g_ports;

void save(Call& c) {
    FileWriter to(c.args[0]);
    ref<City>(c.r.ecx).save(to);
}
void read_file(Call& c) { c.r.eax = to_guest(load_city_file(ref<Archives>(c.args[0]), ptr<char>(c.args[1]))); }
constexpr Replacement kFunctions[] = {
    native<&City::destroy>                                         (0x4d73c0, "destroy city",              {0x6a, 0xff, 0x68, 0xcc, 0x90}),
    native<&City::random_building>                                 (0x4d74c0, "random building",           {0x81, 0xec, 0x04, 0x04, 0x00}),
    native<&City::id_of>                                           (0x4d75b0, "id of building",            {0x8b, 0x44, 0x24, 0x04, 0x81}),
    native<&City::building>                                        (0x4d75d0, "building by id",            {0x8b, 0x44, 0x24, 0x04, 0x56}),
    native<&City::building_at>                                     (0x4d7600, "building at place",         {0x53, 0x55, 0x8b, 0xe9, 0x56}),
    native<&City::appeal>                                          (0x4d7640, "appeal of ingredient",      {0x83, 0xec, 0x08, 0x8b, 0x44}),
    native<&City::start_work>                                      (0x4d77b0, "start building work",       {0x83, 0xec, 0x0c, 0x53, 0x55}),
    native<&City::guests_by_day>                                   (0x4d7d60, "guests by day",             {0x83, 0xec, 0x18, 0x55, 0x8b}),
    native<&City::position_of>                                     (0x4d7e90, "position of building",      {0x53, 0x8b, 0x99, 0xc0, 0x0f}),
    native<&City::advertised_restaurants>                          (0x4d7ed0, "advertised restaurants",    {0x6a, 0xff, 0x68, 0xeb, 0x90}),
    native<&City::best_sponsor>                                    (0x4d8090, "best sponsor",              {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&City::smallest_sponsor>                                (0x4d80e0, "smallest sponsor",          {0x53, 0x55, 0x56, 0x57, 0x83}),
    native<&City::applicant>                                       (0x4d8120, "applicant",                 {0x8b, 0x44, 0x24, 0x08, 0x8b}),
    native<&best_restaurant>                                       (0x4d8140, "best restaurant",           {0x83, 0xec, 0x10, 0x53, 0x55}),
    native<&best_room>                                             (0x4d8220, "best room",                 {0x83, 0xec, 0x08, 0x53, 0x55}),
    native<&favourite_of>                                          (0x4d82b0, "favourite restaurant",      {0x53, 0x55, 0x8b, 0x6c, 0x24}),
    native<&City::guests_near>                                     (0x4d8320, "guests near",               {0x83, 0xec, 0x08, 0x8b, 0x44}),
    native<&City::buildings_near>                                  (0x4d8470, "buildings near",            {0x6a, 0xff, 0x68, 0x0b, 0x91}),
    native<&City::add_applicant>                                   (0x4d8610, "add applicant",             {0x56, 0x8b, 0xf1, 0x6a, 0x08}),
    native<&City::create_suppliers>                                (0x4d8650, "create suppliers",          {0x83, 0xec, 0x0c, 0x53, 0x55}),
    native<&City::count>                                           (0x4d8780, "count buildings",           {0x51, 0x53, 0x8b, 0xd9, 0x56}),
    native<&City::list_places>                                     (0x4d87f0, "list places",               {0x6a, 0xff, 0x68, 0x74, 0x91}),
    native<&City::nearest_department_store>                        (0x4d8be0, "nearest department store",  {0x51, 0x8b, 0x44, 0x24, 0x08}),
    native<&City::add_people>                                      (0x4d8c80, "add people",                {0x64, 0xa1, 0x00, 0x00, 0x00}),
    native<&City::station_built>                                   (0x4d8d30, "station built",             {0x8b, 0x44, 0x24, 0x04, 0x8d}),
    native<&City::work_hour>                                       (0x4d8d50, "hour of a city",            {0x6a, 0xff, 0x68, 0xcc, 0x91}),
    native<&City::award_medals>                                    (0x4d9780, "award medals",              {0x64, 0xa1, 0x00, 0x00, 0x00}),
    native<&City::finish_inspection>                               (0x4d9a10, "finish inspection",         {0x51, 0x53, 0x8b, 0x5c, 0x24}),
    native<&City::send_police>                                     (0x4d9c00, "send police",               {0x6a, 0xff, 0x68, 0x0b, 0x92}),
    native<&City::raid_for_gangsters>                              (0x4d9de0, "raid for gangsters",        {0x83, 0xec, 0x0c, 0x53, 0x8b}),
    native<&City::raid_stockroom>                                  (0x4d9ef0, "raid stock room",           {0x83, 0xec, 0x0c, 0x53, 0x8b}),
    native<&City::raid>                                            (0x4da000, "raid",                      {0x83, 0xec, 0x0c, 0x53, 0x8b}),
    native<&City::send_official>                                   (0x4da110, "send official",             {0x81, 0xec, 0xa8, 0x0f, 0x00}),
    native<&City::donate_to_mayor>                                 (0x4da200, "donate to mayor",           {0x8b, 0x44, 0x24, 0x04, 0x53}),
    native<&City::pay_police_donations>                            (0x4da2a0, "pay police donations",      {0x51, 0x53, 0x8b, 0xd9, 0x56}),
    native<&City::pay_mayor_donations>                             (0x4da300, "pay mayor donations",       {0x83, 0xec, 0x08, 0x53, 0x55}),
    native<&City::update_mayor_favour>                             (0x4da390, "update mayor favour",       {0x51, 0x53, 0x55, 0x56, 0x57}),
    native<&City::work_day>                                        (0x4da480, "day of a city",             {0x51, 0x53, 0x55, 0x56, 0x8b}),
    native<&City::send_mayor>                                      (0x4da550, "send mayor",                {0x53, 0x56, 0x8b, 0xd9, 0x57}),
    native<&City::supplier>                                        (0x4da630, "supplier",                  {0x8b, 0x44, 0x24, 0x04, 0x85}),
    native<&collect_customers>                                     (0x4da650, "customers of supplier",     {0x53, 0x56, 0x57, 0x8b, 0x7c}),
    native<&City::index_of>                                        (0x4da690, "index of supplier",         {0x8b, 0x54, 0x24, 0x04, 0x33}),
    native<&uses_supplier>                                         (0x4da6b0, "company uses supplier",     {0x8b, 0x44, 0x24, 0x08, 0x8b}),
    native<&City::inspection_share>                                (0x4da700, "inspection share",          {0x53, 0x55, 0x8b, 0xe9, 0x56}),
    native<&City::police_share>                                    (0x4da760, "police share",              {0x53, 0x55, 0x8b, 0xe9, 0x56}),
    native<&City::adopt_favourites>                                (0x4da7c0, "adopt favourites",          {0x51, 0x8b, 0x44, 0x24, 0x08}),
    native<&City::raise_favourite>                                 (0x4da810, "raise favourite",           {0x51, 0x53, 0x55, 0x56, 0x8b}),
    native<&City::missing_type>                                    (0x4da880, "missing building type",     {0x81, 0xec, 0x90, 0x00, 0x00}),
    native<&City::develop>                                         (0x4daaf0, "develop city",              {0x8b, 0x44, 0x24, 0x04, 0x83}),
    native<&City::open_stations>                                   (0x4dae90, "open police stations",      {0x83, 0xec, 0x14, 0x33, 0xd2}),
    native<&City::set_police_donation>                             (0x4db010, "police donation",           {0x8b, 0x54, 0x24, 0x04, 0x8b}),
    native<&City::police_strength>                                 (0x4db030, "police strength",           {0x55, 0x56, 0x33, 0xd2, 0x8d}),
    native<&City::trend_appeal>                                    (0x4db170, "trend appeal",              {0x8b, 0x44, 0x24, 0x04, 0x8b}),
    native<&City::new_trend>                                       (0x4db1d0, "new trend",                 {0x8b, 0x44, 0x24, 0x04, 0x53}),
    native<&City::new_kind_taste>                                  (0x4db260, "new taste for ingredients", {0x53, 0x55, 0x56, 0x57, 0x33}),
    native<&City::police_attention_now>                            (0x4dbf50, "police attention",          {0x8b, 0x44, 0x24, 0x04, 0x53}),
    native<&City::kind_appeal>                                     (0x4dbfc0, "appeal of kind",            {0x8b, 0x44, 0x24, 0x04, 0x8b}),
    native<&City::style_taste>                                     (0x4dbff0, "taste for style",           {0x8b, 0x44, 0x24, 0x08, 0x83}),
    native<&City::propose_settings>                                (0x4dc080, "propose settings",          {0x8b, 0x81, 0x44, 0x03, 0x00}),
    native<&City::start_rival>                                     (0x4dc0f0, "start rival",               {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&City::send_suppliers>                                  (0x4dc1a0, "send suppliers",            {0x6a, 0xff, 0x68, 0x2b, 0x92}),
    native<&City::end_raid>                                        (0x4dc330, "end raid",                  {0x51, 0x53, 0x55, 0x8b, 0xe9}),
    native<&City::show_signs>                                      (0x4dc420, "show signs",                {0x51, 0xa1, 0x70, 0xc6, 0x57}),
    native<&City::show_poster>                                     (0x4dc540, "show poster",               {0x51, 0xa1, 0x70, 0xc6, 0x57}),
    native<&City::event_count>                                     (0x4dc660, "event count",               {0x53, 0x56, 0x8b, 0x74, 0x24}),
    native<&City::temperature>                                     (0x4dc6a0, "temperature",               {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&City::set_owner>                                       (0x4dc720, "set owner",                 {0x53, 0x8b, 0x5c, 0x24, 0x08}),
    native<&City::start_plane>                                     (0x4dc760, "start plane",               {0x83, 0xec, 0x18, 0xa1, 0xcc}),
    native<&City::rebuild_as>                                      (0x4dc9a0, "rebuild",                   {0x53, 0x8b, 0x5c, 0x24, 0x0c}),
    native<&City::plan_event>                                      (0x4dca00, "plan event",                {0x56, 0x8b, 0xf1, 0x57, 0x8b}),
    native<&City::event_name>                                      (0x4dca70, "event name",                {0x8b, 0x81, 0xbc, 0x10, 0x00}),
    native<&City::start_event>                                     (0x4dca80, "start event",               {0x83, 0xec, 0x20, 0x53, 0x55}),
    native<&City::headquarters_finished>                           (0x4dcb30, "headquarters finished",     {0x8b, 0x44, 0x24, 0x04, 0x56}),
    native<&City::swap_style_taste>                                (0x4dcb70, "swap taste for style",      {0x53, 0x8b, 0x5c, 0x24, 0x0c}),
    native<&City::change_fashion>                                  (0x4dcc20, "change fashion",            {0x51, 0x53, 0x56, 0x57, 0x33}),
    native<&City::move_guests>                                     (0x4dcd00, "move guests",               {0x83, 0xec, 0x08, 0x53, 0x8b}),
    native<static_cast<void (City::*)(Person&)>(&City::strike_off)>(0x4dd050, "strike off person",         {0x56, 0x57, 0x8b, 0xb9, 0xc0}),
    native<&City::list_visitors>                                   (0x4dd090, "list visitors",             {0x51, 0x8b, 0x81, 0xc0, 0x0f}),
    native<&City::posters_from>                                    (0x4dd130, "distances of posters",      {0x6a, 0xff, 0x68, 0x6b, 0x92}),
    native<&City::start_contest>                                   (0x4dce00, "start contest",             {0x53, 0x56, 0x57, 0x83, 0xcf}),
    native<&City::finish_contest>                                  (0x4dce70, "finish contest",            {0x6a, 0xff, 0x68, 0x4e, 0x92}),
    {0x4d7090, "save city",      {0x83, 0xec, 0x14, 0x53, 0x56}, save, 4, true},
    {0x4db430, "read city file", {0xb8, 0xb4, 0x17, 0x00, 0x00}, read_file, 0, true},
};
} // namespace

void connect_city() { set_city_work_ports(g_ports); }
void install_city() {
    install(kFunctions);
}
} // namespace pc2::port
