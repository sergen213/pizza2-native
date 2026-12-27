#pragma once
// Photos of people.
#include "sim/list.h"
#include "sim/object.h"

namespace pc2::sim {
struct Employee;
struct Person;
struct Surface;
struct Archives;
class PortraitPorts {
public:
    virtual int32_t& count(int part) = 0;                               // how many pictures of a part both sexes have
protected:
    ~PortraitPorts() = default;
};
void set_portrait_ports(PortraitPorts&);
int32_t portrait_count(int part);
// Guards have no personal file and so no face: the original shows an empty frame where they are hired. Off unless the program turns it on.
void let_guards_have_faces(bool);
bool guards_have_faces();

// Faces of employees, put together from four pictures.
struct Portraits : Object {
    enum Part : int { Hair, Eyes, Mouth, Head, kParts };                // as in Employee
    List& pictures(Part p, bool woman) {
        constexpr size_t kAt[] = {0x74, 0x3c, 0xac, 0x04};
        return field<List>(kAt[p] + (woman ? sizeof(List) : 0));
    }
    void create(Surface& display, Archives&);
    void destroy();
    void draw(Surface&, bool woman, const int32_t (&numbers)[kParts]);
    // Into a picture of a window. False: there is no such picture.
    bool show(uint32_t window, int32_t id, bool woman, const int32_t (&numbers)[kParts]);
    bool show(uint32_t window, int32_t id, Employee&);
    bool show_guard(uint32_t window, int32_t id, Person&);              // the same face whenever he is shown
};
} // namespace pc2::sim
