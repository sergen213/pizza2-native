#pragma once
#include "sim/object.h"

namespace pc2::sim {
struct Figure;
struct Map;
struct Person : Object {
    Ptr<Map>& map() { return field<Ptr<Map>>(0xc4); }
    Ptr<Figure>& figure() { return field<Ptr<Figure>>(0xc8); }
};
} // namespace pc2::sim
