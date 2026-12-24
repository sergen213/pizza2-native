#pragma once
#include "sim/list.h"
#include "sim/map.h"
#include "sim/person.h"
#include "sim/stream.h"

namespace pc2::sim {
struct Advertising;
struct City;
struct Company;

// What a building is used for, named as in the game's texts.
enum class BuildingType : int32_t {
    Any = -1,
    Residence = 0, School = 1, DepartmentStore = 2, Dock = 3, Cinema = 4, Playground = 5, Pavilion = 6, OtherResidence = 7, Pub = 8,
    University = 9, Office = 0x0a, SpecialBuilding = 0x0b, Factory = 0x0c, Bank = 0x0d, Hotel = 0x0e, Restaurant = 0x0f, Warehouse = 0x10,
    Police = 0x11, Church = 0x12, Supplier = 0x13, EmptyRestaurant = 0x14, EmptyRestaurant2 = 0x15, EmptyRestaurant3 = 0x16,
    Jail = 0x17, Stadium = 0x18, Administration = 0x19, BuildingSite = 0x1a, Poster = 0x1b, Headquarters = 0x1c,
    EmptyWarehouse = 0x1d, EmptyWarehouse2 = 0x1e, EmptyWarehouse3 = 0x1f, UndergroundStation = 0x20, Opera = 0x21, TrainStation = 0x22, Ruin = 0x23,
};

// Numbers of the pictures in the map's library. Each stands for four, one for every direction in which a building can face; the
// buildings with a size have such a group of four for every size.
namespace building_sprite {
constexpr int32_t kDirections = 4;
constexpr int32_t kHeadquartersSite = 0x7e4, kSite = 0x7fc, kWarehouseSite = 0x800, kRestaurantSite = 0x80c, kPoliceSite = 0x818,
    kHeadquarters = 0x81c, kWarehouse = 0x834, kEmptyWarehouse = 0x840, kEmptyRestaurant = 0x84c, kRestaurant = 0x858, kRuin = 0x864, kSupplier = 0x959, kPolice = 0x975, kPoliceClosed = 0x979;
constexpr int32_t of_size(int32_t smallest, int32_t size) { return smallest + size * kDirections; }
}

struct Building : Object {
    static constexpr uint32_t kBytes = 0x9c;
    BuildingType& type() { return field<BuildingType>(0x04); }
    int32_t& company() { return field<int32_t>(0x08); }             // number of the owner or -1
    int32_t& station() { return field<int32_t>(0x0c); }             // police: number of the station; of any other building a mark or -1
    Rect& area() { return field<Rect>(0x10); }                      // of the picture, on the map
    int32_t& sprite() { return field<int32_t>(0x20); }
    int32_t& place() { return field<int32_t>(0x24); }               // cell of the map
    int32_t& city() { return field<int32_t>(0x28); }                // id
    int32_t& premises() { return field<int32_t>(0x2c); }            // id of the restaurant or warehouse in here or -1
    BuildingType& next_type() { return field<BuildingType>(0x30); } // these two from when the building work is done
    int32_t& next_sprite() { return field<int32_t>(0x34); }
    int32_t& hours_of_work() { return field<int32_t>(0x38); }       // that are left
    int32_t& price() { return field<int32_t>(0x3c); }               // before the location counts
    int32_t& entrance_x() { return field<int32_t>(0x40); }          // from the middle
    int32_t& entrance_y() { return field<int32_t>(0x44); }
    int32_t& facing() { return field<int32_t>(0x48); }              // 0..3, -1: not an address where anybody goes
    int32_t& for_rent() { return field<int32_t>(0x4c); }
    int32_t& for_sale() { return field<int32_t>(0x50); }
    int32_t& door() { return field<int32_t>(0x54); }                // node of the footpaths or -1
    List& more_doors() { return field<List>(0x58); }                // nodes, of large buildings
    Ptr<Advertising>& advertising() { return field<Ptr<Advertising>>(0x74); }
    List& visitors() { return field<List>(0x78); }                  // ids of people
    int32_t& destroyed() { return field<int32_t>(0x94); }           // or about to be
    int32_t& counter() { return field<int32_t>(0x98); }             // for work

    // The pictures of a group have another order than the directions.
    int32_t direction_in_sprites() {
        constexpr int32_t kOrder[building_sprite::kDirections] = {3, 0, 1, 2};
        return facing() < 0 || facing() >= building_sprite::kDirections ? facing() : kOrder[facing()];
    }
    int32_t sprite_from(int32_t group) { return group + direction_in_sprites(); }

    void create();
    void load(Reader&);                                             // into new memory
    void save(Writer&);
    void destroy();
    void create_advertising(int32_t);
    void set_door(Node&);
    void set_sprite(int32_t);                                       // also what follows from the picture
    void set_price();                                               // by type; decides whether the building can be had at all
    void change_to(BuildingType, int32_t sprite);                   // on the map, too
    void set_owner(Map&, int32_t new_company);                      // -1: nobody

    City* home();
    int32_t x();                                                    // the middle, on the map
    int32_t y();
    int32_t middle_x(Map& m) { return cell(m)->x + (m.cell_width() >> 1); }
    int32_t middle_y(Map& m) { return cell(m)->y + (m.cell_height() >> 1) + m.cell_height(); }
    void set_area(Map&, Cell&);
    void update_lights(Map&);
    Node* any_door();
    void show();                                                    // moves the view of the map
    bool is_inside_city();                                          // wholly on the visible part of the map
    bool can_be_bought();                                           // not the last one of its type
    bool looks_like_empty_restaurant();
    bool looks_like_empty_warehouse();
    int32_t size_by_sprite();                                       // 0..2, headquarters 0..3; -1: a building without sizes

    void enter(Person&);
    bool leave(Person&, bool keeps_place);
    bool strike_off(Person&);                                       // from the list only
    Person* visitor(int32_t position);
    Person* visitor_with(Role);
    int32_t count_visitors(Role);                                   // who are alive
    void evict();                                                   // everybody goes elsewhere, now and in his plans

    // Signs above the building, bits. kPhone: somebody calls.
    static constexpr int32_t kPhone = 1, kAllSigns = -1;
    void show_signs(Map&, int32_t signs);
    void hide_signs(Map&, int32_t signs);
    bool has_signs(Map&, int32_t signs);
    void set_phone_progress(Map&, uint8_t);
private:
    Cell* cell(Map& m) { return &m.cells()[place()]; }
};

class BuildingPorts {
public:
    virtual int32_t number_of(Map&) = 0;
    virtual Advertising* new_advertising(int32_t) = 0;
    virtual Advertising* load_advertising(Reader&) = 0;
    virtual void save_advertising(Advertising&, Writer&) = 0;
    virtual void delete_advertising(Advertising&) = 0;
    virtual int32_t colour_of(Company&) = 0;
    virtual void show_colour(Map&, int32_t place, int32_t colour) = 0; // 0: none
    virtual void show_company_sign(City&, Building&, Company&, bool on) = 0;
    virtual void light(Map&, int32_t place, uint8_t lights) = 0;    // 1: nobody is inside, 2: somebody
    virtual void redraw(Map&, Cell&) = 0;
    virtual void redraw(Map&, const Rect&) = 0;
    virtual void drop_animations(Map&, Layer&) = 0;
    virtual void load_animations(Map&, int32_t sprite, Layer&) = 0;
    virtual Rect cell_area(Map&, Cell&) = 0;                        // three areas on the screen
    virtual Rect object_area(Map&, Cell&) = 0;                      // of the cell's largest picture
    virtual bool sprite_area(Map&, Cell&, int32_t sprite, Rect&) = 0; // of the painted part; false: no such picture
    virtual Rect visible_part(Map&) = 0;                            // of the map
    virtual void show_place(Map&, int32_t x, int32_t y) = 0;
    virtual void update_label(Building&) = 0;
    virtual bool is_gone(Person*) = 0;
    virtual void set_bubble(Person&, Bubble) = 0;
    virtual void end_search(Person&) = 0;
    virtual void follow_plan(Person&, Building*) = 0;
    virtual void replace_in_plans(Building&) = 0;                   // by another one of the type
    virtual void send_visitors_away(Building&) = 0;
protected:
    ~BuildingPorts() = default;
};
void set_building_ports(BuildingPorts&);
} // namespace pc2::sim
