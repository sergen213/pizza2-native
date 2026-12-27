#pragma once
// Cars in the streets.
#include "sim/map.h"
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
    bool moves() { return figure() && figure()->moves(); }
    void forget_picture();
private:
    AnimationSet* light_set();                              // nullptr: this model has none
};

} // namespace pc2::sim
