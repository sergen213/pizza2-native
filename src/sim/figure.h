#pragma once
#include "sim/map.h"

namespace pc2::sim {
struct Car;
struct AnimationSet;

// A person or a car on a map. It follows a path of nodes, one after the other.
struct Figure : Object {
    static constexpr uint32_t kBytes = 0x7c;
    struct Path { Ptr<Ptr<Node>> nodes; int32_t count, capacity; };
    int32_t& animation() { return field<int32_t>(0x00); }           // place in animations()
    int32_t& person() { return field<int32_t>(0x04); }              // kCar, or something else for a person
    uint16_t& field_08() { return field<uint16_t>(0x08); }
    uint16_t& field_0a() { return field<uint16_t>(0x0a); }
    int32_t& sequence() { return field<int32_t>(0x0c); }
    uint8_t& field_10() { return field<uint8_t>(0x10); }
    Path& path() { return field<Path>(0x14); }
    Ptr<Node>& node() { return field<Ptr<Node>>(0x20); }            // the last one it reached
    Ptr<Node>& previous_node() { return field<Ptr<Node>>(0x24); }
    int16_t& path_position() { return field<int16_t>(0x28); }       // kNoPath, or the node it comes from
    int32_t& first_sequence() { return field<int32_t>(0x2c); }
    static constexpr int kCells = 10;
    int32_t* cells() { return &field<int32_t>(0x30); }              // numbers for the traffic rules; -1 = none
    Ptr<AnimationSet>& animations() { return field<Ptr<AnimationSet>>(0x58); }
    Rect& drawn() { return field<Rect>(0x5c); }                     // where it was last drawn, on the map
    Ptr<Figure>& next_on_cell() { return field<Ptr<Figure>>(0x6c); }
    Ptr<Figure>& next() { return field<Ptr<Figure>>(0x70); }        // on the same map
    int32_t& field_74() { return field<int32_t>(0x74); }
    Ptr<Car>& car() { return field<Ptr<Car>>(0x78); }

    static constexpr int32_t kCar = -1;
    static constexpr int16_t kNoPath = -1;
};
} // namespace pc2::sim
