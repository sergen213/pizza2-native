#pragma once
#include <vector>
#include "sim/figure.h"
#include "sim/list.h"
#include "sim/sprite.h"
#include "sim/sprite_library.h"

namespace pc2::sim {
// One of the animations of the picture on a cell, such as leaves of a tree.
struct CellAnimation {
    int32_t animation;                              // place in the animation set
    int32_t runs;
    Ptr<SpriteAnimation> kind;
};
static_assert(sizeof(CellAnimation) == 0xc);
struct Layer {
    int32_t sprite;                                 // index in the library; -1 = nothing, -2 = nothing, but taken by furniture beside it
    int32_t animation_count;
    Ptr<CellAnimation> animations;
};
constexpr int32_t kNoSprite = -1, kTaken = -2;

struct CellState {
    int32_t number;                                 // row * columns + column
    Layer ground, object;
    Layer& layer(int32_t i) { return (&ground)[i]; }
    int32_t marks;                                  // of a chair: from its type and direction; of a building: bits, the signs above it; -1 = none
    Ptr<Figure> figures;                            // that are drawn with this cell, back to front
    int16_t node;                                   // of the footpaths, rooms only; -1 = none
    uint16_t padding_26;
    int32_t walkable;                               // rooms only
    uint8_t flags[4];                               // [0]: progress of a telephone call; [1]: windows are lit at night; [2]: 1 = nobody is inside, 2 = somebody
    int32_t cars;                                   // -1 = no road
    int32_t people;                                 // on a road
    int32_t claimed;                                // by a car
};
static_assert(sizeof(CellState) == 0x3c);
struct Cell {
    int32_t x, y;                                   // of the upper left corner on the map
    Ptr<CellState> state;                           // null outside of the visible part
};
static_assert(sizeof(Cell) == 0xc);

// A point where figures can turn, with links along the eight directions of the grid.
struct Node {
    static constexpr int kLinks = 8;
    uint8_t flags;                                  // kClosed: a room's floor that nobody can reach
    uint8_t padding_01;
    uint16_t id;                                    // in files and saved games
    uint16_t index;
    uint8_t kind;
    uint8_t padding_07;
    int32_t cell;
    int32_t x, y;                                   // on the map
    int16_t links[kLinks];                          // indices; -1 = unused
    uint8_t unused_24, padding_25[3];               // the first is only saved

    static constexpr uint8_t kClosed = 1;           // flags
    static constexpr uint8_t kAddress = 1, kStation = 2;   // kind
    bool is_station() const { return kind == kStation; } // linked with all other stations
    int32_t link_count() const;
    bool leads_to(int32_t index) const;
    void add_link(int32_t index);                   // nothing happens when all are used
    void remove_link(int32_t index);
};
static_assert(sizeof(Node) == 0x28);
enum class Graph : int32_t { Roads, Footpaths };

// Neighbours of a cell, in the grid. Not in the order of Heading.
enum class Side : int32_t { NextRow, NextColumn, PreviousRow, PreviousColumn, Below, Right, Above, Left };
Side side_of(Heading);

// A list of numbers, with their count in front.
struct NumberList { int32_t count, numbers[1]; };

struct Furniture;
struct FurnitureType;
struct Person;
struct Picture;
struct Surface;
struct Restaurant;
class Reader;
class Writer;

// A city or a room of a restaurant.
struct Map : Object {
    static constexpr uint32_t kBytes = 0x10178;
    Ptr<SpriteLibrary>& library() { return field<Ptr<SpriteLibrary>>(0x04); }
    Ptr<Surface>& canvas() { return field<Ptr<Surface>>(0x08); }    // only while something is drawn
    int32_t& cell_width() { return field<int32_t>(0x0c); }          // 64 in cities, 16 in rooms
    int32_t& cell_height() { return field<int32_t>(0x10); }         // 32 and 8
    int32_t& shown_columns() { return field<int32_t>(0x14); }       // of the middle part that the player can see
    int32_t& shown_rows() { return field<int32_t>(0x18); }
    int32_t& columns() { return field<int32_t>(0x1c); }
    int32_t& rows() { return field<int32_t>(0x20); }
    int32_t& view_x() { return field<int32_t>(0x24); }              // upper left corner of the view, on the map
    int32_t& view_y() { return field<int32_t>(0x28); }
    int32_t& view_min_x() { return field<int32_t>(0x2c); }
    int32_t& view_min_y() { return field<int32_t>(0x30); }
    int32_t& view_max_x() { return field<int32_t>(0x34); }
    int32_t& view_max_y() { return field<int32_t>(0x38); }
    int32_t& draws_ground() { return field<int32_t>(0x3c); }        // these four are always 1, 1, 0, 0
    int32_t& draws_objects() { return field<int32_t>(0x40); }
    int32_t& draws_footpaths() { return field<int32_t>(0x44); }     // the graphs, to look for mistakes in them
    int32_t& draws_roads() { return field<int32_t>(0x48); }
    Ptr<Cell>& cells() { return field<Ptr<Cell>>(0x4c); }
    Ptr<Cell>& ghost() { return field<Ptr<Cell>>(0x64); }           // copy of a cell with the sprite that the player is placing
    int32_t& ghost_sprite() { return field<int32_t>(0x68); }
    // Two more lists of cells and a place in each: always null and -1. Drawing could show the cell at 0x5c of the list at 0x54 alone, but nobody asks for it.
    Ptr<Object>& unused_50() { return field<Ptr<Object>>(0x50); }
    Ptr<Object>& unused_54() { return field<Ptr<Object>>(0x54); }
    int32_t& unused_58() { return field<int32_t>(0x58); }
    int32_t& unused_5c() { return field<int32_t>(0x5c); }
    int32_t& is_placing() { return field<int32_t>(0x60); }          // the player is placing furniture: its picture follows the mouse
    int32_t& has_picture() { return field<int32_t>(0x6c); }
    Ptr<Picture>& picture() { return field<Ptr<Picture>>(0x70); }     // ground of a city
    Ptr<Sprite>& ground() { return field<Ptr<Sprite>>(0x74); }      // ground of a room
    Ptr<Sprite>& floor() { return field<Ptr<Sprite>>(0x78); }       // of a room, over its ground. Null until the owner has chosen one
    char* picture_name() { return &field<char>(0x7c); }             // [30]
    static constexpr uint32_t kNameBytes = 30;
    Ptr<Node>& footpaths() { return field<Ptr<Node>>(0x9c); }
    Ptr<Node>& roads() { return field<Ptr<Node>>(0xa0); }
    int32_t& footpath_count() { return field<int32_t>(0xa4); }
    int32_t& road_count() { return field<int32_t>(0xa8); }
    int32_t& link_colour() { return field<int32_t>(0xac); }
    Ptr<Node>& pointed_at() { return field<Ptr<Node>>(0xb0); }      // a place for the end of a link that is being drawn
    Ptr<Node>& chosen_node() { return field<Ptr<Node>>(0xb4); }     // new nodes are linked with it
    uint8_t& hides_ghost() { return field<uint8_t>(0xb8); }         // always 0
    uint16_t& last_node_id() { return field<uint16_t>(0xba); }
    Ptr<Figure>& figures() { return field<Ptr<Figure>>(0xbc); }
    void* path_section() { return &field<uint32_t>(0xc0); }
    int32_t& two_cells_wide() { return field<int32_t>(0xd8); }
    int32_t& two_cells_wide_again() { return field<int32_t>(0xdc); }
    int32_t& two_cells_high() { return field<int32_t>(0xe0); }
    int32_t& three_cells_high() { return field<int32_t>(0xe4); }
    int32_t& wanted_view_x() { return field<int32_t>(0xe8); }
    int32_t& wanted_view_y() { return field<int32_t>(0xec); }
    int32_t& unused_f0() { return field<int32_t>(0xf0); }           // from the file, and only saved again
    int32_t& changed() { return field<int32_t>(0xf4); }             // has to be drawn again as a whole
    int32_t& feet_x() { return field<int32_t>(0xf8); }              // from a person's position to its feet
    int32_t& feet_y() { return field<int32_t>(0xfc); }
    int32_t& stock_column() { return field<int32_t>(0x100); }       // corners of a room, with some distance
    int32_t& stock_row() { return field<int32_t>(0x104); }
    int32_t& guests_end_column() { return field<int32_t>(0x108); }
    int32_t& kitchen_end_row() { return field<int32_t>(0x10c); }
    Ptr<NumberList>& entrances() { return field<Ptr<NumberList>>(0x110); }  // nodes
    Ptr<NumberList>& exits() { return field<Ptr<NumberList>>(0x114); }      // nodes
    Ptr<NumberList>& kitchen() { return field<Ptr<NumberList>>(0x118); }    // cells
    List& stations() { return field<List>(0x11c); }                         // nodes
    Ptr<CellState>& states() { return field<Ptr<CellState>>(0x138); }
    int32_t& state_count() { return field<int32_t>(0x13c); }
    List& changed_parts() { return field<List>(0x140); }                    // rectangles of the ground to draw again
    uint8_t (&shades())[256][256] { return field<uint8_t[256][256]>(0x15c); } // [light][index]: the index of the darker colour
    int32_t& shown() { return field<int32_t>(0x1015c); }                    // 0 once shadows are in the picture
    int32_t& picture_end_x() { return field<int32_t>(0x10160); }
    int32_t& picture_end_y() { return field<int32_t>(0x10164); }
    int32_t& view_margin_right() { return field<int32_t>(0x10168); }
    int32_t& view_margin_left() { return field<int32_t>(0x1016c); }
    int32_t& view_margin_bottom() { return field<int32_t>(0x10170); }
    int32_t& view_margin_top() { return field<int32_t>(0x10174); }

    static constexpr int32_t kRoomCell = 16, kCityCell = 64;
    // The position of a car is the corner of a picture; its wheels are here. People have feet_x and feet_y.
    static constexpr int32_t kWheelsX = 160, kWheelsY = 208;
    bool is_room() { return cell_width() == kRoomCell; }

    // ---- cells (map_cells.cpp)
    int32_t cell_count() { return columns() * rows(); }
    Cell* cell(int32_t column, int32_t row);        // null outside
    Cell* cell(int32_t number) { return cells().get() + number; }
    // The cell whose middle is nearest. Positions are in the view, or on the map.
    enum class From { View, Map };
    Cell* cell_at(int32_t x, int32_t y, From, bool even = false); // even: first of a block of 2 x 2
    Cell* neighbour(Cell*, Side);
    Cell* beside_seat(int32_t cell, int32_t sequence); // where somebody with this sitting sequence gets up
    Point middle(const Cell&);
    Point place_in_view(const Cell&, Sprite&);      // where a sprite of the cell is drawn
    Point place_in_view(const Cell&, AnimationSet&);
    Sprite* largest_sprite(const Cell&, Size&);     // of both layers; returns the object
    void put_sprite(Cell&, int32_t sprite, int32_t layer); // -1 = the layer where the sprite belongs
    void set_ghost(const Cell&);
    bool move_view(int32_t x, int32_t y);           // only wanted_view; true when it changed
    Point corner_of_view(Point middle);             // where the view has to be to show this in its middle
    // The cells in two corners of an area on the map, for drawing: the walk begins and ends there. The first one may make the area smaller,
    // until its corner lies on a cell. The wide view replaces both, because they need cells that exist only near the buildings.
    void left_corner(Rect& area, int32_t& column, int32_t& row);
    void right_corner(const Rect& area, int32_t& column, int32_t& row);
    void set_view_margins();
    void set_cell_sizes();
    void find_view_limits(Size view, Size view_cells); // view_min and view_max, and moves the view between them
    void choose_empty_sprites();                    // the library's, for this kind of map
    void drop_hidden_cells(Size view_cells);        // after loading

    // ---- drawing (map_drawing.cpp)
    void draw(const Rect& clip);                    // the view, onto the library's target
    void draw_sprite(const Cell&, Sprite*);         // null is allowed
    void light_up(const Cell&, Sprite*);
    enum class Depth : int32_t { BehindPeople = 1, BeforePeople = 2, All = 3 }; // compared with the middle of the cell
    void draw_layer(Cell&, int32_t layer, Depth);   // also goes on with its animations
    void draw_lights(const Cell&);                  // windows and lamps, at night
    enum class Task { Draw, Collect };              // Collect: adds the place to the changed area
    void draw_marks(const Cell&, Task);             // what stands on a table, or the signs above a building
    void draw_dirt(const Cell&);
    void draw_figures(Cell&, Image::Figure);
    void collect_figures(Cell&);
    void forget_figures(Cell& c) { c.state->figures = nullptr; }
    void put_figures_on_cells(bool keep_places);    // for drawing; keep_places: of where they were last drawn
    void collect_changes();
    struct Walk;                                    // the cells of an area from the back to the front (map_walk.h)
    Walk walk(Rect& area);                          // changes the area when its corner is outside of the map
    void draw_range(int32_t x, int32_t y, int32_t radius, int32_t colour); // a ring of dots around a place on the map
    void draw_graph(Graph);
    void draw_links(Graph, const Node&);
    void draw_cross(int32_t x, int32_t y, uint32_t colour);

    // ---- the shadows in the picture of a city (map_ground.cpp)
    void bake_ground(const Rect* part);             // null: all of it, for the first time
    void draw_shadows();                            // of the objects, on a canvas of 8 bits
    void darken_ground(Picture& shadows);           // with what draw_shadows() has drawn for this view

    // ---- nodes (map_nodes.cpp)
    Node* node(Graph, int32_t index);
    int32_t& node_count(Graph g) { return g == Graph::Footpaths ? footpath_count() : road_count(); }
    Ptr<Node>& nodes(Graph g) { return g == Graph::Footpaths ? footpaths() : roads(); }
    Node* node_with_id(Graph, int32_t id);
    Node* node_at(Graph, int32_t x, int32_t y);     // position in the view, exactly
    Node* add_node(Graph, int32_t x, int32_t y);    // makes room for it
    Node* append_node(Graph, int32_t x, int32_t y); // the room is there
    Node* choose_node(Graph, int32_t x, int32_t y, bool* existed); // adds it when it is missing, and links it with the last one
    // Links along the grid only; other pairs stay as they are. Footpaths work in both directions.
    void link(Graph, Node&, Node&);
    void open_nodes(Graph);
    void close_isolated_nodes();
    Node* random_node(Graph);
    Node* random_plain_node(Graph);
    Node* random_entrance() { return random_of(entrances().get()); }
    Node* random_exit() { return random_of(exits().get()); }
    enum class Place { Outside = 1, BehindGuests = 2 };
    Node* random_place(Place);                      // null when there is none
    void nodes_near(List& to, const Node&, int32_t most, int32_t distance);
    Node* connect_door(int32_t x, int32_t y, int32_t side); // a new node before a house, linked with the nearest footpath
    void build_footpaths();                         // of a room, from its cells
    void find_special_places(bool entrances, bool kitchen, bool exits);
    void find_room_corners();
    void redraw_ground(const Rect&);                // the baked ground of a city, later
    void block(const List& cells);                  // furniture stands on them now
    void unblock(const List& cells);

    // ---- furniture (map_rooms.cpp)
    List* cells_under(Furniture&);                  // a new list on the game's heap
    List* cells_under(FurnitureType&, int32_t column, int32_t row); // if a piece stood there
    void mark_furniture(Restaurant&);               // in the object layer: every cell that a piece takes
    // A free place in the kitchen where no employee stands or goes to. Points into kitchen(). Does not return without one.
    int32_t* random_kitchen_cell(Restaurant&);
    bool somebody_goes_to(Restaurant&, const Cell&);

    // ---- files (map_files.cpp)
    void create(SpriteLibrary&, Reader&);           // from a saved game; all fields but the vtable
    void create(SpriteLibrary&, const char* file);  // from Isokarten
    enum class RoomSize : int32_t { Small, Middle, Large, One };
    enum class Style : int32_t { Simple, Rusty, Modern, Noble, Bare };
    void apply_style(RoomSize, Style);              // walls and ground of a room
    void destroy();                                 // the fields keep their values
    void load(Reader&);                             // also a file of Isokarten
    void save(Writer&);
    void load_figure(Reader&, Figure&);
    void save_figure(Writer&, Figure&);
    void load_animations(Layer&, int32_t sprite);

    // ---- paths (map_paths.cpp)
    int32_t step_cost(const Node&, const Node&);
    // Fills previous[] and distance[] from the start; both are by index.
    struct Reached { uint32_t distance; uint16_t previous; };
    std::vector<Reached> reach(Graph, const Node& from);
    static constexpr int32_t kLongestPath = 400;
    // Footpaths. Without a buffer: the length, 0 = no way. With one: the number of nodes, from the target back.
    int32_t distance(const Node& from, const Node& to, uint16_t* path);
    bool find_path(const Node& from, const Node& to, Figure&, Graph);
    bool plan_path(Graph, Figure&, Node& from, Node& to); // keeps the path that a figure has

    // ---- figures (map_figures.cpp)
    void add_figure(Figure&);
    bool remove_figure(Figure&);
    void restart_clocks();
    void move_figures();                            // and planes, up to the present time
    void move_figure(Figure&, uint32_t now);
    void put_in_drawing_order(Cell&, Figure&);
    int32_t baseline(Figure&);                              // the lowest line of its feet or wheels, on the map
    // Cars and people do not enter a cell with the other kind on it. Cars also claim the cell they are on and the next one.
    void leave_cells(Figure&);
    void enter_cells(Figure&, int32_t x, int32_t y);        // with the figure's position there
    bool way_is_blocked(Figure&, int32_t x, int32_t y);     // notes what it has to wait for
    bool must_wait(Figure&);                                // starts the animation again when the way is free
    void claim(Cell&, int32_t& number);
    bool car_can_start(const Node&);                        // from the end of a road
    void claim_start(const Node&, Figure&);                 // for a car that is put there
    void end_way(Figure&);                                  // it stands still and waits for nothing
    bool is_lost(Figure&);                                  // in a city: it goes on without a way, or is not where its way is
    void give_up_claims(Figure&);
    bool claimed_by_other(Cell&, const Figure&, int32_t& number, bool* taken_over = nullptr); // a car that waited long takes it over

    // ---- requests of people, buildings and views (map_requests.cpp)
    // Floor of a room where somebody can stand: that of the guests, and more on demand. Null when there is none.
    Node* random_floor(bool only_clean, bool also_kitchen, bool also_store);
    Node* random_store_floor();
    // For somebody who wants to break it. The tile is that of the furniture, the direction leads there.
    Node* beside_nearest_furniture(Person&, Restaurant&, int32_t& tile, int32_t& direction);
    static constexpr int32_t kMostStorePlaces = 81;
    int32_t store_places(Point* to);                // for boxes: columns and rows; returns how many
    void load_floor(const char* file);
    void show_colour(int32_t place, uint8_t colour);        // of the company in a building, 0: none
    void show_lights(int32_t place, uint8_t lights);        // 1: nobody is inside, 2: somebody
    Rect object_area(const Cell&);                  // that the picture on the cell covers, in the view
    void redraw_object(const Cell&);
    void redraw_ghost();
    void redraw_table(const Cell&);
    Rect visible_part();                            // of the map
private:
    template <class Test> std::vector<Node*> walkable_nodes(Test);
    void begin(SpriteLibrary&);
    template <class Visit> void for_cells(Rect& area, int32_t lines, Visit&&);
    Rect view_area();                               // with a border for large pictures
    int32_t lines_in(const Rect&);
    Point place_in_picture(int32_t x, int32_t y);   // of a point of the map, in the picture of a city
    bool shows_ghost_on(const Cell&);
    void draw_planes();
    void draw_ground(const Rect& clip);
    Rect place_of(Figure&);                         // with the lights of a car
    void collect(const Rect& on_map);
    void leave_out_lines();
    void add_bubble(Figure&, Rect& place);
    void make_shades();
    void restore_picture(const Rect& part);
    void show_after_loading();
    Size picture_size();                            // with its distance from the corner of the map
    void load_nodes(Reader&);
    void clear_cells();
    void load_cell(Reader&, CellState&, bool names);
    int32_t distance_to_cell(int32_t x, int32_t y, int32_t cell);
    Node* fill_node(Graph, Node&, int32_t x, int32_t y);
    Node* random_of(const NumberList*);
    Cell* first_cell_of_way(const Node& end);       // behind the end of a road
    Cell* standing_on(const Figure&, int32_t x, int32_t y);
    bool walk_on(Figure&, uint32_t now, bool& arrived); // false when the way is blocked
    void ride_to_next_station(Figure&);
    void turn_to_next_node(Figure&, const Node& from, const Node& to);
    void end_path(Figure&);
    void move_planes();
};

void draw_only_seen_lines(bool);            // of the smaller views; off: the hidden buffer behind a view is the same as in the original, too
void drop_animations(Layer&);
void clear_marks(Cell&);
int32_t map_distance(int32_t x1, int32_t y1, int32_t x2, int32_t y2); // rows count more than columns
// Kinds of cells in rooms, by their ground sprite.
bool is_floor(int32_t sprite);
bool is_kitchen(int32_t sprite);
bool is_stock(int32_t sprite);
bool is_for_guests(int32_t sprite);
bool can_walk_over(int32_t object_sprite);
} // namespace pc2::sim
