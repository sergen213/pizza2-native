#pragma once
#include "sim/figure.h"
#include "sim/stream.h"

namespace pc2::sim {
struct City;

struct Car : Object {
    static constexpr uint32_t kBytes = 0x14;
    static constexpr int32_t kModels = 45, kNone = -1;
    Ptr<Map>& map() { return field<Ptr<Map>>(0x04); }
    Ptr<Figure>& figure() { return field<Ptr<Figure>>(0x08); }
    int32_t& model() { return field<int32_t>(0x0c); }
    int32_t& lights() { return field<int32_t>(0x10); }      // place in the model's second set of animations, or kNone

    void create(City&);
    void load(Reader&);                                     // into new memory
    void save(Writer&);
    void destroy();
    void create_figure();
    void put_at(Node&);
    void put_somewhere();                                   // on a road without another car
    void move_somewhere();                                  // when it is stuck
    void drive_somewhere();
    void drive(Node& from, Node& to);
    uint8_t moves();
    void forget_picture();
};

class CarPorts {
public:
    virtual Map* map(int32_t number) = 0;
    virtual int32_t number_of(Map&) = 0;
    virtual AnimationSet* pictures(int32_t model) = 0;      // these two may be missing: nullptr
    virtual AnimationSet* lights(int32_t model) = 0;
    virtual int32_t add_animation(AnimationSet&) = 0;
    virtual void remove_animation(AnimationSet&, int32_t) = 0;
    virtual void stop_animation(AnimationSet&, int32_t) = 0;
    virtual void move_animation(AnimationSet&, int32_t, int32_t x, int32_t y) = 0;
    virtual uint8_t animation_runs(AnimationSet&, int32_t) = 0;
    virtual void add_figure(Map&, Figure&) = 0;
    virtual void load_figure(Map&, Reader&, Figure&) = 0;
    virtual void save_figure(Map&, Writer&, Figure&) = 0;
    virtual void redraw_screen(const Rect&) = 0;
    virtual Node* random_road_node(Map&) = 0;
    virtual bool is_free_road(Map&, Node&) = 0;
    virtual void claim_road(Map&, Node&, Figure&) = 0;
    virtual void find_way(Map&, Figure&, Node& from, Node& to) = 0;
    virtual void start(Map&, Figure&) = 0;
protected:
    ~CarPorts() = default;
};
void set_car_ports(CarPorts&);
} // namespace pc2::sim
