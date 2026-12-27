#pragma once
// Furniture and its types.
#include "sim/list.h"
#include "sim/object.h"

namespace pc2::sim {
struct Map;
struct Player;
struct Restaurant;
struct Player;
class Reader;
class Writer;

enum class FurnitureKind : uint8_t { None = 0, Chair = 1, Table = 2, Extra = 3, Fourth = 4, Oven = 5, IngredientBox = 7, Litter = 11 };
constexpr int kStyles = 4, kNoStyle = 4;            // furniture styles 0..3

struct FurnitureType : Object {
    enum Group : uint8_t { Chair = 1, Table = 2, Decoration = 3, Centrepiece = 4, Oven = 5, Heater = 6, Partition = 7 };
    static constexpr uint32_t kBytes = 0xe8, kRecord = 0x08;            // where the copy of a record of the table begins
    static constexpr int kVariants = 8, kDirections = 6, kSprites = 2500;
    static constexpr int32_t kEnd = 12;                     // kind of the record behind the last one
    static constexpr int32_t kChair = 1, kTable = 2;
    int32_t& kind() { return field<int32_t>(0x08); }
    int32_t& group() { return field<int32_t>(0x0c); }
    int32_t& style() { return field<int32_t>(0x10); }
    uint8_t& grade() { return field<uint8_t>(0x14); }
    char* name() { return &field<char>(0x18); }
    char* picture() { return &field<char>(0x40); }          // name of the file, without extension
    int32_t& width() { return field<int32_t>(0x68); }       // in cells
    int32_t& depth() { return field<int32_t>(0x6c); }
    double& oven_size() { return field<double>(0x70); }     // the price of all furniture grows with it, too
    int16_t* tiles(int32_t variant) { return &field<int16_t>(size_t(0x78 + variant * 12)); } // [6]: a sprite for every direction it can face
    int32_t direction_of(int32_t sprite, int32_t variant);  // -1 = none has this sprite
    int32_t chair_marks(int32_t sprite, int32_t variant);   // for CellState::marks

    // furniture_types.cpp
    double price(Player* buyer);                            // whole money
    void get_size(int32_t& wide, int32_t& high) { wide = width(); high = depth(); }
    int32_t variants();
    int32_t directions(int32_t variant);
};
FurnitureType* furniture_type_of(int32_t sprite);           // nullptr: no furniture
void create_furniture_types(List& to);                      // all, when the game begins

// One piece in a restaurant.
struct Furniture : Object {
    static constexpr uint32_t kBytes = 0x24;
    static constexpr int32_t kNew = 100;
    int32_t& type() { return field<int32_t>(0x04); }        // in the game's list
    int32_t& variant() { return field<int32_t>(0x08); }
    int32_t& condition() { return field<int32_t>(0x0c); }   // 0..100
    int32_t& taken_by() { return field<int32_t>(0x10); }    // id of a person, or 0
    int32_t& sprite() { return field<int32_t>(0x14); }      // before it broke
    int32_t& column() { return field<int32_t>(0x18); }
    int32_t& row() { return field<int32_t>(0x1c); }
    int32_t& tile() { return field<int32_t>(0x20); }        // number of the cell

    void create(int32_t type, int32_t variant);             // all fields but the vtable
    FurnitureType* type_of();                               // null when there is no such type
    uint8_t kind() { FurnitureType* const t = type_of(); return t ? uint8_t(t->kind()) : 0; }
    uint8_t group() { FurnitureType* const t = type_of(); return t ? uint8_t(t->group()) : 0; }
    uint32_t grade() { FurnitureType* const t = type_of(); return t ? t->grade() : ~0u; }
    double price(Player& buyer);                            // of a new piece; 0 when there is no such type
    struct Worth { int32_t value, repair; };                // now, and what it costs to repair it: a quarter of what it has lost
    Worth worth(Player& owner);
    void load(Reader&);
    void save(Writer&);
    void set_condition(uint8_t);
    void repair(Map&);
    void break_down(Restaurant&);
    void redraw(Map&);
};
} // namespace pc2::sim
