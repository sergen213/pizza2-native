#pragma once
#include "sim/animation.h"
#include "sim/changed_area.h"
#include "sim/pointer_list.h"

namespace pc2::sim {
struct Node;
struct Person;

// Directions on the screen. Added to a figure's first sequence they give the sequence that walks there.
enum class Heading : int32_t { DownLeft, Down, DownRight, Right, UpRight, Up, UpLeft, Left };

// A person or a car on a map. It follows a path of nodes, one after the other.
struct Figure : Object {
    static constexpr uint32_t kBytes = 0x7c;
    int32_t& animation() { return field<int32_t>(0x00); }           // place in animations()
    int32_t& person() { return field<int32_t>(0x04); }              // kCar, or something else for a person
    int16_t& bubble() { return field<int16_t>(0x08); }              // picture above the head, -1 = none
    int16_t& second_bubble() { return field<int16_t>(0x0a); }
    uint8_t& flags() { return field<uint8_t>(0x10); }
    static constexpr uint8_t kHidden = 1;                           // in a building
    int32_t& sequence() { return field<int32_t>(0x0c); }
    PointerList<Node>& path() { return field<PointerList<Node>>(0x14); }
    Ptr<Node>& node() { return field<Ptr<Node>>(0x20); }            // the last one it reached
    Ptr<Node>& previous_node() { return field<Ptr<Node>>(0x24); }
    int16_t& path_position() { return field<int16_t>(0x28); }       // kNoPath, or the node it comes from
    int32_t& first_sequence() { return field<int32_t>(0x2c); }
    int32_t& cell() { return field<int32_t>(0x30); }                // numbers of cells on which it counts; -1 = none
    int32_t& next_cell() { return field<int32_t>(0x34); }
    int32_t& awaited_cell() { return field<int32_t>(0x38); }        // it waits until other traffic has left them
    int32_t& awaited_next_cell() { return field<int32_t>(0x3c); }
    int32_t& waiting_side() { return field<int32_t>(0x40); }        // -1 = not waiting
    int32_t& claimed_cell() { return field<int32_t>(0x44); }        // no other car may enter
    int32_t& claimed_next_cell() { return field<int32_t>(0x48); }
    int32_t& blocked_cell() { return field<int32_t>(0x4c); }        // claimed by another car
    int32_t& blocked_next_cell() { return field<int32_t>(0x50); }
    int32_t& times_waited() { return field<int32_t>(0x54); }
    Ptr<AnimationSet>& animations() { return field<Ptr<AnimationSet>>(0x58); }
    static constexpr Rect kDrawnNowhere{0xffff, 0xffff, -1, -1};
    Rect& drawn() { return field<Rect>(0x5c); }                     // where it was last drawn, on the map
    Ptr<Figure>& next_on_cell() { return field<Ptr<Figure>>(0x6c); }
    Ptr<Figure>& next() { return field<Ptr<Figure>>(0x70); }        // on the same map
    Ptr<Person>& owner() { return field<Ptr<Person>>(0x74); }       // whose figure it is; null: a car, see car()
    Ptr<Object>& car() { return field<Ptr<Object>>(0x78); }

    static constexpr int32_t kCar = -1;
    static constexpr int16_t kNoPath = -1;
    bool is_car() const { return const_cast<Figure*>(this)->person() == kCar; }
    Heading heading() { return Heading(sequence() & 7); }
    Node* path_node(int32_t ahead) { return path().at(path_position() + ahead); } // null behind the end
    bool moves() {
        const int32_t i = animation();
        return i >= 0 && i < animations()->capacity() && animations()->animations()[i].running;
    }
    void stop() { animations()->stop(animation()); }
    void go_on() { animations()->start(animation(), sequence()); }
};
} // namespace pc2::sim
