#pragma once
#include <cstddef>
#include "sim/object.h"

namespace pc2::sim {
struct FurnitureType;

// The tables of the kinds of furniture.
class FurniturePorts {
public:
    virtual const std::byte* records() = 0;                                     // see FurnitureType
    virtual Ptr<FurnitureType>* by_sprite() = 0;
protected:
    ~FurniturePorts() = default;
};
void set_furniture_ports(FurniturePorts&);
} // namespace pc2::sim
