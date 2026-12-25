#pragma once
#include "sim/list.h"
#include "sim/stream.h"

namespace pc2::sim {
struct Building;
struct City;
struct Company;
struct Restaurant;

// A pile of ingredients in a store room.
struct Stock {
    static constexpr int32_t kFull = 200'000;
    int32_t grams;
    int32_t freshness;              // tenths of a percent
    int32_t fresh_when_bought;      // restaurants only
    int32_t keeping;                // how slowly it ages
    float price;                    // factor on the price of the ingredients
    int32_t column, row;
    int32_t delivered;
};
static_assert(sizeof(Stock) == 0x20);

struct Supplier {                                                   // of ingredients
    int32_t freshness;                                              // tenths of a percent
    int32_t quality;                                                // percent
    float rise_per_warehouse;                                       // of the price
    float price;                                                    // factor
    int32_t place;                                                  // of the building, on the map
    int32_t delivered_today[6], delivered_yesterday[6];             // by company
    char name[28];
};
static_assert(sizeof(Supplier) == 0x60);

struct Warehouse : Object {
    static constexpr int32_t kNone = -1, kCustomers = 20;
    static constexpr uint32_t kNameBytes = 30;
    struct Customer { int32_t used, restaurant, deliveries; };      // restaurant: id
    enum class Cost : int32_t { Rent = 0, Delivery = 14 };          // kinds of expenses in the books

    char* name() { return &field<char>(0x04); }
    int32_t& company() { return field<int32_t>(0x24); }
    int32_t& city() { return field<int32_t>(0x28); }                // id
    int32_t& level() { return field<int32_t>(0x2c); }               // size, 0..2
    int32_t& supplier() { return field<int32_t>(0x30); }            // 0..4 or kNone
    Ptr<Building>& building() { return field<Ptr<Building>>(0x34); }
    int32_t& unknown_38() { return field<int32_t>(0x38); }
    uint8_t& is_built() { return field<uint8_t>(0x3c); }            // built, not leased
    int32_t& rent() { return field<int32_t>(0x40); }                // for a day
    List& stock() { return field<List>(0x44); }                     // of Stock
    Customer* customers() { return &field<Customer>(0x60); }

    void create();
    void load(Reader&);                                             // stock() exists and is empty
    void save(Writer&);
    void destroy();

    // --- Stock
    int32_t capacity() { return level() * 15 + 36; }                // piles
    int32_t fill_percent();
    int32_t freshness();                                            // percent, on average
    void age(int32_t hour);
    void restock();                                                 // the supplier's people have arrived
    void order_if_empty();                                          // a third or less is left
    void choose_supplier(int32_t);
    Stock* take(int32_t restaurant);                                // the oldest pile; nullptr: empty
    void sell_stock();                                              // when the company gives the warehouse up

    // --- Restaurants that get their ingredients here
    int32_t customer_index(int32_t restaurant);                     // kNone: is none
    bool add_customer(int32_t restaurant);                          // false: is one already, or there is no room
    void remove_customer(Restaurant&);
    bool supplies(int32_t restaurant) { return customer_index(restaurant) != kNone; }
    int32_t count_customers();
    int32_t share_of(int32_t restaurant);                           // of all deliveries, percent
    void charge(float amount, Cost);                                // equally to all customers, or to the company
    void pay_rent() { if (!is_built()) charge(float(rent()), Cost::Rent); }
};

class WarehousePorts {
public:
    enum class Notice { Stock, Supplier };
    virtual void notify(Notice) = 0;                                // redraws a view that is open
    virtual Supplier* supplier(City&, int32_t index) = 0;           // nullptr for kNone
    virtual float stock_price(Company&, City&, Supplier&) = 0;
    virtual double value_of(Stock&, Company&) = 0;                  // empties the pile
    virtual void pay(Restaurant&, Warehouse::Cost, float amount) = 0;
    virtual void pay(Company&, Warehouse::Cost, float amount) = 0;
    virtual void earn_from_stock(Company&, float amount) = 0;
    virtual bool is_delivery_on_its_way(Building& to) = 0;
    virtual void send_suppliers(City&, Warehouse&, int32_t from_place) = 0;
protected:
    ~WarehousePorts() = default;
};
void set_warehouse_ports(WarehousePorts&);
} // namespace pc2::sim
