#pragma once
#include "sim/furniture.h"
#include "sim/list.h"
#include "sim/map.h"
#include "sim/restaurant.h"

namespace pc2::sim {
// Rooms are planned on a grid whose first cell is the room's corner, see Map::stock_column() and stock_row().
constexpr int kRoomCells = 80;

// What rate_room() of a restaurant needs to know about every cell.
struct RoomCell {
    enum Kind : int16_t { Nothing = -1, Floor = 0, Kitchen = -2, Stock = -3, Wall = 9 };    // or the kind of the furniture
    Ptr<FurnitureType> furniture;
    int16_t kind;
    int16_t reserved;                               // not set
};
static_assert(sizeof(RoomCell) == 8);
using RoomCells = RoomCell[kRoomCells][kRoomCells];
void describe_room(Map&, RoomCells&);
struct MapPosition { int32_t column, row; };
MapPosition map_position(Map&, int32_t column, int32_t row);    // of a cell of the grid

// Furnishes a room as computer players do: tables on all the free floor, ovens along the kitchen's walls, some decoration.
class Furnisher {
public:
    struct Look {
        int32_t grade = 2, oven_grade = 2;          // -1: any
        bool only_essentials = false;               // the user wants to choose the rest himself
        int32_t furniture_colour = 0, wall_colour = 0;  // furniture -1: different ones
    };
    Furnisher(Restaurant&, const Look&, uint32_t expected_pieces);
    bool plan_room();                               // false: there is no floor for guests
    void add_ovens(int32_t count);
    struct Costs { int32_t essential, all; };
    Costs costs();
    void put_in_place(bool all);                    // or only the essentials. Ends the plan
    void drop_plan();
private:
    struct Piece {
        int32_t sprite, price, grade, type, variant;
        int16_t column, row;                        // on the map
        uint8_t layer, reserved[3];                 // 2: objects, 1: ground
        int32_t essential;
        int32_t is_furniture;
    };
    static_assert(sizeof(Piece) == 0x24);
    struct Choice { int32_t type, variants, sprite; };
    struct Sprites { int32_t first, last; };        // of one type and variant, by direction
    struct Found { int32_t type, variant; };
    enum Corner { TopLeft, BottomRight, LeftBottom, RightBottom };   // which way comes first: along rows, or along columns
    struct Position { int32_t row, column; };

    char cell(int32_t row, int32_t column) const;
    bool all(int32_t row, int32_t column, int32_t rows, int32_t columns, char) const;
    void read_room();
    bool find_corner(Corner, Position&) const;
    bool lay_tables();
    int32_t free_strips(Position, Corner) const;
    void leave_out(Position, Corner);
    void lay(Position&, Corner, const char* pattern, int32_t width, int32_t lines, int32_t& strips);
    int32_t count_table_cells() const;

    FurnitureType& type(int32_t position) const;
    bool choose(FurnitureType::Group, int32_t style, Choice&, int32_t width = -1, int32_t depth = -1) const;
    int32_t choose_oven() const;
    Sprites sprites_of(const Choice&) const;        // of a random variant
    void find_type(int32_t sprite, Found&) const;
    void add_piece(int32_t sprite, int32_t column, int32_t row, bool essential);
    void add_tables_and_chairs();
    int32_t direction_of_chair(int32_t row, int32_t column) const;
    void add_heaters(int32_t count);
    void add_partitions();
    void add_decoration();
    enum class Where { FirstWall, AnyWall, Anywhere };
    bool place(int32_t width, int32_t depth, const char* pattern, const Sprites* letters, Where, bool in_kitchen);

    Restaurant& restaurant_;
    Map& map_;
    Look look_;
    List* pieces_;
    char grid_[kRoomCells][kRoomCells];
};
} // namespace pc2::sim
