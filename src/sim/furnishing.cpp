// Furnishes a restaurant as a decorator does: walls, kitchen, tables, music and decoration.
#include "sim/furnishing.h"
#include <algorithm>
#include <cstring>
#include <vector>
#include "sim/company.h"
#include "sim/furniture.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/restaurant_internal.h"
#include "sim/rounding.h"

namespace pc2::sim {
namespace {
enum WallSide : uint8_t { WallAbove, WallRight, WallBelow, WallLeft };          // of a room; furniture stands with its back to it
// Marks on the grid. Letters of the tables' patterns: s chair, t table.
constexpr char kOutside = '@', kForGuests = '.', kKitchen = '-', kStock = '+', kFree = ' ', kWallOfGuests = 'W', kWallOfOthers = '1', kUsed = 'x';
constexpr char kChair = 's', kTable = 't';
constexpr int32_t kFitsAllGrades = 4, kVariants = 8;   // of types of furniture
constexpr int kChairCells = 2;                      // in both directions

// Which cells a piece of furniture takes around the one where its sprite stands. Other sizes than 1 to 4 keep the span of the
// piece before.
struct Span {
    int32_t before = 0, after = 0;
    void set(int32_t size) {
        switch (size) {
        case 1: before = after = 0; break;
        case 2: before = 0; after = 1; break;
        case 3: before = after = 1; break;
        case 4: before = 2; after = 1; break;
        default: break;
        }
    }
};
struct Bounds { int32_t column, end_column, row, end_row; };
Bounds bounds(Map& m) { return {m.stock_column(), m.guests_end_column(), m.stock_row(), m.kitchen_end_row()}; }

// Calls floor(row, column, sprite) for every cell of the room that has a floor or walls.
template <class Visit> void for_each_cell(Map& m, Visit visit) {
    const Bounds b = bounds(m);
    for (int32_t row = b.row; row < b.end_row; ++row) for (int32_t column = b.column; column < b.end_column; ++column) {
        Cell* const c = m.cell(column, row);
        visit(row - b.row, column - b.column, c ? c->state.get() : nullptr);
    }
}
FurnitureType* furniture_on(CellState* s) { return s && s->object.sprite != kNoSprite ? furniture_type_of(s->object.sprite) : nullptr; }
template <class Visit> void for_neighbours(int32_t row, int32_t column, Visit visit) {
    constexpr int32_t kLast = kRoomCells - 1;
    if (column < kLast) visit(row, column + 1);
    if (column > 0) visit(row, column - 1);
    if (row < kLast) visit(row + 1, column);
    if (row > 0) visit(row - 1, column);
}
} // namespace

void describe_room(Map& m, RoomCells& cells) {
    for (auto& row : cells) for (RoomCell& c : row) { c.furniture = nullptr; c.kind = RoomCell::Nothing; }
    for_each_cell(m, [&](int32_t row, int32_t column, CellState* s) {
        if (!s) return;
        const int32_t ground = s->ground.sprite;
        int16_t& kind = cells[row][column].kind;
        if (is_for_guests(ground)) kind = RoomCell::Floor;
        else if (is_kitchen(ground)) kind = RoomCell::Kitchen;
        else if (is_stock(ground)) kind = RoomCell::Stock;
        else if (is_floor(ground)) kind = RoomCell::Floor;
    });
    Span width, depth;
    for_each_cell(m, [&](int32_t row, int32_t column, CellState* s) {
        if (const int16_t kind = cells[row][column].kind; kind == RoomCell::Floor || kind == RoomCell::Kitchen || kind == RoomCell::Stock)
            for_neighbours(row, column, [&](int32_t r, int32_t c) { if (cells[r][c].kind == RoomCell::Nothing) cells[r][c].kind = RoomCell::Wall; });
        FurnitureType* const type = furniture_on(s);
        if (!type) return;
        width.set(type->width());
        depth.set(type->depth());
        for (int32_t r = row - depth.before; r <= row + depth.after; ++r) for (int32_t c = column - width.before; c <= column + width.after; ++c) {
            cells[r][c].furniture = type;
            cells[r][c].kind = int16_t(type->kind());
        }
    });
}
MapPosition map_position(Map& m, int32_t column, int32_t row) { return {m.stock_column() + column, m.stock_row() + row}; }

Furnisher::Furnisher(Restaurant& r, const Look& look, uint32_t expected_pieces) : restaurant_(r), map_(*r.map()), look_(look) {
    pieces_ = static_cast<List*>(host().allocate(sizeof(List)));
    pieces_->create(expected_pieces);
    read_room();
}
char Furnisher::cell(int32_t row, int32_t column) const {
    return row < 0 || row >= kRoomCells || column < 0 || column >= kRoomCells ? kOutside : grid_[row][column];
}
bool Furnisher::all(int32_t row, int32_t column, int32_t rows, int32_t columns, char wanted) const {
    for (int32_t r = row; r < row + rows; ++r) for (int32_t c = column; c < column + columns; ++c) if (cell(r, c) != wanted) return false;
    return true;
}
void Furnisher::read_room() {
    std::memset(grid_, kOutside, sizeof grid_);
    for_each_cell(map_, [&](int32_t row, int32_t column, CellState* s) {
        if (!s) return;
        const int32_t ground = s->ground.sprite;
        char& mark = grid_[row][column];
        if (is_for_guests(ground)) mark = kForGuests;
        else if (is_kitchen(ground)) mark = kKitchen;
        else if (is_stock(ground)) mark = kStock;
        else if (is_floor(ground)) mark = kFree;
    });
    Span width, depth;
    for_each_cell(map_, [&](int32_t row, int32_t column, CellState* s) {
        if (const char mark = grid_[row][column]; mark == kForGuests || mark == kKitchen || mark == kStock)
            for_neighbours(row, column, [&](int32_t r, int32_t c) {
                if (grid_[r][c] == kOutside) grid_[r][c] = mark == kForGuests ? kWallOfGuests : kWallOfOthers;
            });
        FurnitureType* const type = furniture_on(s);
        if (!type) return;
        width.set(type->width());
        depth.set(type->depth());
        for (int32_t r = row - depth.before; r <= row + depth.after; ++r) for (int32_t c = column - width.before; c <= column + width.after; ++c)
            grid_[r][c] = kUsed;
    });
}

// --- Tables: the free floor is filled from random corners, with groups of tables and corridors between them

namespace {
constexpr int kStrip = 12;                          // cells: the length of a group of tables in both directions
constexpr int kGapWidth = 6;                        // only so much is marked. The rest of a corridor can get tables later
constexpr const char* kGroups[] = {                 // of four tables with chairs on four, three and two sides
    "            " "            " "     ss     " "     ss     " "    tttt    " "  ssttttss  "
    "  ssttttss  " "    tttt    " "     ss     " "     ss     " "            " "            ",
    "            " "            " "     ss     " "     ss     " "    tttt    " "    ttttss  "
    "    ttttss  " "    tttt    " "     ss     " "     ss     " "            " "            ",
    "            " "            " "     ss     " "     ss     " "    tttt    " "    tttt    "
    "    tttt    " "    tttt    " "     ss     " "     ss     " "            " "            ",
};
constexpr const char* kGap = "                        ";   // four lines
} // namespace

bool Furnisher::find_corner(Corner corner, Position& found) const {
    constexpr int32_t kLast = kRoomCells - 1;
    for (int32_t i = 0; i <= kLast; ++i) for (int32_t n = 0; n <= kLast; ++n) {
        Position p;
        switch (corner) {
        case TopLeft: p = {i, n}; break;
        case BottomRight: p = {kLast - i, kLast - n}; break;
        case LeftBottom: p = {kLast - n, i}; break;
        case RightBottom: p = {kLast - n, kLast - i}; break;
        }
        if (grid_[p.row][p.column] == kForGuests) { found = p; return true; }
    }
    return false;
}
namespace {
// The next strip of a group, and the next cell of a strip.
struct Direction { int32_t row, column; };
constexpr Direction kNextStrip[] = {{0, 1}, {0, -1}, {-1, 0}, {-1, 0}};
constexpr Direction kAlongStrip[] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
} // namespace

int32_t Furnisher::free_strips(Position p, Corner corner) const {
    const Direction next = kNextStrip[corner], along = kAlongStrip[corner];
    for (int32_t count = 0;; ++count, p.row += next.row, p.column += next.column)
        for (int32_t i = 0; i < kStrip; ++i) if (cell(p.row + i * along.row, p.column + i * along.column) != kForGuests) return count;
}
// Too narrow for tables.
void Furnisher::leave_out(Position p, Corner corner) {
    const Direction along = kAlongStrip[corner];
    for (int32_t i = 0; i < kStrip && cell(p.row, p.column) == kForGuests; ++i, p.row += along.row, p.column += along.column) grid_[p.row][p.column] = kFree;
}
void Furnisher::lay(Position& p, Corner corner, const char* pattern, int32_t width, int32_t lines, int32_t& strips) {
    const Direction next = kNextStrip[corner], along = kAlongStrip[corner];
    for (int32_t line = 0; line < lines; ++line) {
        for (int32_t i = 0; i < width; ++i) grid_[p.row + i * along.row][p.column + i * along.column] = *pattern++;
        p.row += next.row;
        p.column += next.column;
    }
    strips -= lines;
}
bool Furnisher::lay_tables() {
    constexpr int32_t kMostSpacing = 15;
    constexpr uint32_t kWideGap = 10, kWiderGap = 50;   // percent
    // How likely another empty strip follows, in the order of spacing. The number that is compared has only bits of 100: 0, 4, 32, 36...
    constexpr int32_t kEmptyStrip[kMostSpacing + 1] = {80, 40, 20, 10};
    Position p;
    if (!find_corner(TopLeft, p)) return false;
    int32_t spacing = 0;                            // since the last group
    for (;;) {
        const auto corner = Corner(random().next() & 3);
        if (!find_corner(corner, p)) return true;
        int32_t strips = free_strips(p, corner);
        if (!strips) leave_out(p, corner);
        while (strips > 0) {
            const auto gap = [&](int32_t lines) { lay(p, corner, kGap, kGapWidth, lines, strips); };
            const auto widen = [&](int32_t by) { spacing = std::min(spacing + by, kMostSpacing); };
            if (strips == 1) { gap(1); widen(1); }
            else if (strips == 2) { random().below(1); gap(2); widen(1); }
            else if (strips < kStrip) {
                const Direction next = kNextStrip[corner], along = kAlongStrip[corner];
                bool at_wall = true;                // hardly ever: the walls around guests have another mark
                for (int i = 0; i < 3; ++i) at_wall &= cell(p.row - along.row + i * next.row, p.column - along.column + i * next.column) == kOutside;
                if (random().below(100) < kWideGap) {
                    if (strips > 3 && random().below(100) < kWiderGap) { random().below(1); gap(4); widen(4); }
                    else { random().below(1); gap(3); widen(3); }
                } else {
                    random().below(1);
                    gap(3);
                    if (at_wall) spacing = 0;
                    else widen(3);
                }
            } else if ((random().next() & 100) < kEmptyStrip[spacing]) { gap(1); widen(1); }
            else { lay(p, corner, kGroups[random().below(3)], kStrip, kStrip, strips); spacing = 0; }
        }
    }
}
int32_t Furnisher::count_table_cells() const { return int32_t(std::count(&grid_[0][0], &grid_[0][0] + sizeof grid_, kTable)); }

bool Furnisher::plan_room() {
    constexpr int kAttempts = 20, kLeastTables = 10, kMorePerSize = 6;     // cells
    char empty[kRoomCells][kRoomCells];
    std::memcpy(empty, grid_, sizeof empty);
    for (int attempt = 0;;) {
        if (!lay_tables()) return false;
        if (count_table_cells() >= restaurant_.size() * kMorePerSize + kLeastTables || ++attempt == kAttempts) break;
        std::memcpy(grid_, empty, sizeof grid_);
    }
    add_ovens(restaurant_.size() == 2 ? 2 : 1);
    add_tables_and_chairs();
    add_heaters(restaurant_.heaters_needed());
    add_partitions();
    add_decoration();
    return true;
}

// --- Pieces

FurnitureType& Furnisher::type(int32_t position) const { return *game().furniture_types().at<FurnitureType>(position); }

// A random one of those that fit, or else the first with another grade. Nothing changes in the choice when there is none.
bool Furnisher::choose(FurnitureType::Group group, int32_t style, Choice& choice, int32_t width, int32_t depth) const {
    constexpr int kMost = 30;
    const List& types = game().furniture_types();
    FurnitureType *fitting[kMost], *first = nullptr;
    uint32_t count = 0;
    for (int32_t i = 0; i < types.count && count < kMost; ++i) {
        FurnitureType& t = *types.at<FurnitureType>(i);
        if (t.group() != group || (style != kNoStyle && t.style() != kNoStyle && t.style() != style)) continue;
        const auto fits = [](int32_t wanted, int32_t size) { return wanted == -1 || wanted == size; };
        if (!(fits(width, t.width()) && fits(depth, t.depth())) && !(fits(width, t.depth()) && fits(depth, t.width()))) continue;
        if (!first) first = &t;
        if (look_.grade == -1 || t.grade() == kFitsAllGrades || t.grade() == look_.grade) fitting[count++] = &t;
    }
    if (!count) {
        if (!first) return false;
        fitting[count++] = first;
    }
    FurnitureType& t = *fitting[random().below(count)];
    int32_t variants = 0;
    while (variants < kVariants && t.tiles(variants)[0] != -1) ++variants;
    choice.type = types.position_of(address_of(&t));
    choice.variants = variants;
    // A colour that does not exist leads to the end mark behind the variants: such pieces have no sprite and are not placed.
    int32_t variant = look_.furniture_colour;
    if (look_.only_essentials) variant = std::min(variants, kVariants - 1);
    else if (variant == -1) variant = int32_t(random().below(uint32_t(variants)));
    else variant = std::min(variant, variants);
    choice.sprite = t.tiles(variant)[0];
    return choice.sprite != -1;
}
int32_t Furnisher::choose_oven() const {
    const List& types = game().furniture_types();
    const int32_t style = restaurant_.style();
    int32_t found = -1;
    for (int32_t i = 0; i < types.count; ++i) {
        FurnitureType& t = type(i);
        if (t.group() != FurnitureType::Oven || (look_.only_essentials && t.grade()) || (style != kNoStyle && t.style() != style)) continue;
        found = i;
        if (look_.grade != -1 && t.grade() == look_.oven_grade) break;
    }
    return found;
}
Furnisher::Sprites Furnisher::sprites_of(const Choice& c) const {
    const int16_t* const tiles = type(c.type).tiles(int32_t(random().below(uint32_t(c.variants))));
    int count = 0;
    while (tiles[count] != -1) ++count;
    return {tiles[0], tiles[count - 1]};
}
// The variant stays as it was when the sprite does not belong to furniture.
void Furnisher::find_type(int32_t sprite, Found& found) const {
    constexpr int kDirections = 6;
    found.type = -1;
    FurnitureType* const t = furniture_type_of(sprite);
    if (!t) return;
    for (int32_t variant = 0; variant < kVariants && t->tiles(variant)[0] != -1; ++variant) {
        const int16_t* const tiles = t->tiles(variant);
        int count = 0;
        while (count < kDirections && tiles[count] != -1) ++count;
        if (sprite < tiles[0] || sprite > tiles[count - 1]) continue;
        const List& types = game().furniture_types();
        found.type = 0;
        while (found.type < types.count && types.at<FurnitureType>(found.type) != t) ++found.type;
        found.variant = variant;
    }
}
void Furnisher::add_piece(int32_t sprite, int32_t column, int32_t row, bool essential) {
    constexpr int kGrades = 3;
    constexpr int8_t kClasses[4][kGrades] = {{1, 1, 2}, {1, 2, 3}, {2, 3, 4}, {3, 4, 5}};  // by style
    auto* const p = static_cast<Piece*>(host().allocate(sizeof(Piece)));
    p->sprite = sprite;
    p->price = 0;
    p->column = int16_t(column);
    p->row = int16_t(row);
    p->layer = 2;
    p->essential = essential;
    p->is_furniture = 1;
    Found found{-1, p->variant};
    find_type(sprite, found);
    p->type = found.type;
    p->variant = found.variant;
    if (p->type > 0) {
        FurnitureType& t = type(p->type);
        if (t.group() == FurnitureType::Oven) p->grade = look_.oven_grade;
        else p->grade = uint32_t(t.style()) < std::size(kClasses) && t.grade() < kGrades ? kClasses[t.style()][t.grade()] : look_.grade;
        if (t.group() == FurnitureType::Oven || t.group() == FurnitureType::Heater) p->essential = 1;
        p->price = truncate(t.price(game().player(game().company_or_none(restaurant_.company())->player()).get()));
    }
    pieces_->add(p);
}

// 1: the next column, 0: the next row, 3 and 2: those before. Towards a table, or else away from a wall.
int32_t Furnisher::direction_of_chair(int32_t row, int32_t column) const {
    const char right = cell(row, column + kChairCells), below = cell(row + kChairCells, column), left = cell(row, column - 1), above = cell(row - 1, column);
    if (right == kTable) return 1;
    if (below == kTable) return 0;
    if (left == kTable) return 3;
    if (above == kTable || above == kWallOfGuests || above == kOutside) return 2;
    if (below == kWallOfGuests) return 0;
    if (right == kWallOfGuests) return 3;
    if (left == kWallOfGuests || left == kOutside) return 1;
    return random().next() & 3;
}
void Furnisher::add_tables_and_chairs() {
    const int32_t style = restaurant_.style();
    Choice chair{-1, 0, -1}, table = chair, oven = chair;
    choose(FurnitureType::Chair, style, chair);
    choose(FurnitureType::Table, style, table, 4, 4);
    choose(FurnitureType::Oven, style, oven);       // not used, but it takes random numbers
    const Bounds b = bounds(map_);
    Found found{-1, 0};
    for (int32_t row = 0; row < b.end_row - b.row; ++row) for (int32_t column = 0; column < b.end_column - b.column; ++column) {
        const char mark = grid_[row][column];
        const int32_t x = b.column + column, y = b.row + row;
        if (mark == kChair && all(row, column, kChairCells, kChairCells, kChair)) {
            const int32_t direction = direction_of_chair(row, column);
            find_type(chair.sprite, found);
            if (found.type >= 0) add_piece(type(found.type).tiles(found.variant)[direction], x, y, true);
        } else if (mark == kTable && cell(row - 2, column) == kTable && cell(row - 1, column) == kTable && cell(row + 1, column) == kTable
            && all(row, column - 2, 1, 4, kTable)) add_piece(table.sprite, x, y, true);
    }
}

void Furnisher::add_ovens(int32_t count) {
    const Choice oven{choose_oven(), 1, -1};
    const Sprites sprites = sprites_of(oven);
    const int32_t width = std::max(type(oven.type).width(), 1), depth = std::max(type(oven.type).depth(), 1);
    const std::vector<char> pattern(size_t(width * depth), 'a');
    while (count-- > 0) place(width, depth, pattern.data(), &sprites, Where::FirstWall, true);
}
void Furnisher::add_heaters(int32_t count) {
    Choice heater{-1, 0, -1};
    if (!count || !choose(FurnitureType::Heater, restaurant_.style(), heater)) return;
    const Sprites sprites = sprites_of(heater);
    while (count-- > 0) place(4, 4, " aa " " aa " "    " "    ", &sprites, Where::AnyWall, false);
}
// With plants on both sides.
void Furnisher::add_partitions() {
    constexpr const char* kPattern = "  bbaaaabb  " "  bbaaaabb  " "    aaaa    " "    aaaa    " "            " "            ";
    const int32_t style = restaurant_.style();
    Choice c{-1, 0, -1};
    Sprites letters[2];
    if (!choose(FurnitureType::Partition, style, c)) return;
    letters[0] = sprites_of(c);
    if (!choose(FurnitureType::Decoration, kNoStyle, c, 2, 2)) return;
    letters[1] = sprites_of(c);
    const uint32_t count = style == 3 ? random().in_range(0, 1) : random().in_range(1, 2);
    for (uint32_t i = 0; i < count; ++i) place(12, 6, kPattern, letters, Where::FirstWall, false);
}
void Furnisher::add_decoration() {
    constexpr const char* kPlant = "  aa  " "  aa  " "      " "      ";
    constexpr const char* kFountains[] = {
        "         " "         " "   bb    " "   bb    " "  aaa    " "  aaacc  " "  aaacc  " "  bb     " "  bb     " "         " "         ",
        "         " "         " "  cc     " "  cc     " "  aaa    " "  aaacc  " "  aaacc  " "   bb    " "   bb    " "         " "         ",
        "         " "         " "    bb   " "    bb   " "  ccaaa  " "  ccaaa  " "    aaa  " "    cc   " "    cc   " "         " "         ",
    };
    constexpr const char* kGroup = "           " "           " "  bbaaa    " "  bbaaabb  " "    aaabb  " "           " "           ";
    Choice c{-1, 0, -1};                            // stays the one before when there is nothing that fits
    Sprites letters[3];
    const auto next = [&](FurnitureType::Group group, int32_t style, int32_t size) {
        choose(group, style, c, size, size);
        return sprites_of(c);
    };
    constexpr uint32_t kPlants = 10;                        // always fewer
    switch (restaurant_.style()) {
    case 0:
        for (uint32_t i = random().below(kPlants); i > 0; --i) if (choose(FurnitureType::Decoration, kNoStyle, c, 2, 2)) {
            letters[0] = sprites_of(c);
            place(6, 4, kPlant, letters, Where::AnyWall, false);
        }
        break;
    case 2:
        for (int i = (random().next() & 1) + 1; i > 0; --i) {
            letters[0] = next(FurnitureType::Centrepiece, kNoStyle, 3);
            letters[1] = next(FurnitureType::Decoration, kNoStyle, 2);
            letters[2] = next(FurnitureType::Decoration, kNoStyle, 2);
            place(9, 11, kFountains[random().below(3)], letters, Where::Anywhere, false);
        }
        break;
    case 3:
        for (int i = (random().next() & 1) + 1; i > 0; --i) {
            letters[0] = next(FurnitureType::Centrepiece, 3, 3);
            letters[1] = next(FurnitureType::Decoration, kNoStyle, 2);
            place(11, 7, kGroup, letters, Where::Anywhere, false);
        }
        break;
    default: break;
    }
}

// Finds free places for a pattern of furniture and uses the first or a random one. The first line of the pattern is at the wall.
// The pattern as it lies in the room when it begins at this side.
static std::vector<char> turn_pattern(const char* pattern, int32_t width, int32_t depth, WallSide side) {
    const int32_t row_width = side == WallRight || side == WallLeft ? depth : width;
    std::vector<char> plan(size_t(width * depth));
    for (int32_t line = 0; line < depth; ++line) for (int32_t i = 0; i < width; ++i) {
        const char c = pattern[line * width + i];
        switch (side) {
        case WallAbove: plan[size_t(line * row_width + i)] = c; break;
        case WallBelow: plan[size_t((depth - 1 - line) * row_width + i)] = c; break;
        case WallLeft: plan[size_t(i * row_width + line)] = c; break;
        case WallRight: plan[size_t(i * row_width + depth - 1 - line)] = c; break;
        }
    }
    return plan;
}
// The letters a, b, c stand for the furniture; a rectangle of the same letter becomes one piece.
bool Furnisher::place(int32_t width, int32_t depth, const char* pattern, const Sprites* letters, Where where, bool in_kitchen) {
    constexpr int kMostPlaces = 30, kLargest = 10;
    struct Place { int32_t row, column; WallSide side; };
    Place places[kMostPlaces];
    int32_t count = 0;
    const char floor = in_kitchen ? kKitchen : kFree;
    const auto is_wall = [&](int32_t row, int32_t column) {
        const char c = cell(row, column);
        return c == '#' || c == (in_kitchen ? kWallOfOthers : kWallOfGuests);
    };
    const Bounds room = bounds(map_);
    const int32_t rows = room.end_row - room.row, columns = room.end_column - room.column;
    const auto add = [&](int32_t row, int32_t column, WallSide side) { places[count++] = {row, column, side}; return count < kMostPlaces; };
    // Both return false when there is no more room for places.
    const auto along_walls = [&](int32_t row, int32_t column) {
        if (!is_wall(row, column)) return true;
        int32_t run = 1;
        while (run < width && is_wall(row, column + run)) ++run;
        if (!in_kitchen && run >= width) {          // for the kitchen the original looks only at walls on the left
            if (all(row + 1, column, depth, width, floor) && !add(row + 1, column, WallAbove)) return false;
            if (all(row - depth, column, depth, width, floor) && !add(row - depth, column, WallBelow)) return false;
        }
        run = 1;
        while (run < width && is_wall(row + run, column)) ++run;
        if (run < width) return true;
        if (!in_kitchen && all(row, column - depth, width, depth, floor) && !add(row, column - depth, WallRight)) return false;
        return !all(row, column + 1, width, depth, floor) || add(row, column + 1, WallLeft);
    };
    for (int32_t row = 0; row < rows && count < kMostPlaces; ++row) for (int32_t column = 0; column < columns; ++column) {
        if (where != Where::Anywhere) {
            if (!along_walls(row, column)) break;
            continue;
        }
        if (all(row, column, depth, width, floor) && !add(row, column, random().next() & 1 ? WallAbove : WallBelow)) break;
        // The original also finds places for the turned pattern, but forgets to count them. The row ends here all the same.
        if (all(row, column, width, depth, floor)) { random().next(); break; }
    }
    if (!count) return false;
    const Place chosen = places[where == Where::FirstWall ? 0 : random().below(uint32_t(count))];

    const bool turned = chosen.side == WallRight || chosen.side == WallLeft;
    const int32_t plan_width = turned ? depth : width, plan_depth = turned ? width : depth;
    std::vector<char> plan = turn_pattern(pattern, width, depth, chosen.side);
    FurnitureType* type = nullptr;
    Found found{-1, 0};
    for (int32_t row = 0; row < plan_depth; ++row) for (int32_t column = 0; column < plan_width; ++column) {
        grid_[chosen.row + row][chosen.column + column] = kUsed;
        const char letter = plan[size_t(row * plan_width + column)];
        if (letter == ' ') continue;
        int32_t right = 0, down = 0;                // how far the letter goes
        while (column + right < plan_width && plan[size_t(row * plan_width + column + right)] == letter) ++right;
        while (row + down < plan_depth && plan[size_t((row + down) * plan_width + column)] == letter) ++down;
        const Sprites sprites = letters[letter - 'a'];
        const int32_t others = sprites.last - sprites.first;    // directions besides the first one
        int32_t sprite = sprites.first;
        switch (chosen.side) {
        case WallAbove: break;
        case WallRight: sprite += others > 2 ? 3 : others > 0 ? 1 : 0; break;
        case WallBelow: sprite += others > 1 ? 2 : 0; break;
        case WallLeft: sprite += others > 0 ? 1 : 0; break;
        }
        find_type(sprite, found);
        if (found.type > 0) type = &this->type(found.type);
        const int32_t wide = type->width(), deep = type->depth();
        if (!wide || wide > kLargest || !deep || deep > kLargest) break;
        if (wide > right || deep > down) continue;
        // The cell on which the sprite stands. Below a wall the original puts it one row higher than the cells it marked.
        const int32_t x = wide == 3 ? 1 : wide == 4 || wide == 5 ? 2 : 0;
        const int32_t y = (deep == 2 || deep == 3 ? 1 : deep == 4 ? 3 : deep == 5 ? 2 : 0) - (chosen.side == WallAbove && where != Where::Anywhere);
        add_piece(sprite, room.column + chosen.column + column + x, room.row + chosen.row + row + y, false);
        for (int32_t r = row; r < row + deep; ++r) for (int32_t c = column; c < column + wide; ++c) plan[size_t(r * plan_width + c)] = ' ';
    }
    return true;
}

// --- The end of the plan

Furnisher::Costs Furnisher::costs() {
    Costs sum{};
    for (int32_t i = 0; i < pieces_->count; ++i) {
        const Piece& p = *pieces_->at<Piece>(i);
        sum.all += p.price;
        if (p.essential) sum.essential += p.price;
    }
    return sum;
}
void Furnisher::put_in_place(bool all) {
    const int32_t style = restaurant_.style();
    restaurant_.remove_all_litter();
    for (int32_t i = 0, count = pieces_->count; i < count; ++i) {
        Piece* const p = pieces_->at<Piece>(i);
        if (all || p->essential) {
            Cell& c = *map_.cell(p->column, p->row);
            map_.put_sprite(c, p->sprite, p->layer - 1);
            if (p->is_furniture && p->type != -1) {
                Furniture* const f = new_furniture(p->type, p->variant);
                f->column() = p->column;
                f->row() = p->row;
                f->tile() = c.state->number;
                restaurant_.furniture().add(f);
            }
        }
        host().release(p);
    }
    pieces_->clear();
    if (!look_.only_essentials) {
        restaurant_.flooring() = style;
        restaurant_.style_of_room() = style;
        restaurant_.wallpaper() = look_.wall_colour;
        restaurant_.show_flooring(style, restaurant_.wallpaper());
        restaurant_.show_style(restaurant_.style_of_room());
    }
    delete_list(pieces_);
    restaurant_.room_rated() = 0;
}
void Furnisher::drop_plan() {
    for (int32_t i = 0, count = pieces_->count; i < count; ++i) host().release(pieces_->at<Piece>(i));
    delete_list(pieces_);
}
} // namespace pc2::sim
