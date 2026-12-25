#pragma once
#include "sim/list.h"
#include "sim/object.h"

namespace pc2::sim {
struct Employee;
// Faces of employees, put together from four pictures.
class PortraitPorts {
public:
    struct Element { bool found, shared; uint32_t sprite; };            // shared: also other elements use this sprite
    struct Pixels { uint32_t at; int32_t row_bytes, rows; };
    virtual uint32_t load_sprite(const char* file) = 0;                 // 0: there is no such file
    virtual uint32_t create_sprite(int32_t width, int32_t height) = 0;
    virtual void delete_sprite(uint32_t) = 0;
    virtual void size(uint32_t sprite, int32_t& width, int32_t& height) = 0;
    virtual Pixels pixels(uint32_t sprite) = 0;                         // loads them if necessary
    virtual uint32_t create_surface() = 0;
    virtual void aim(uint32_t surface, const Pixels&) = 0;              // it draws there from now on
    virtual void delete_surface(uint32_t) = 0;
    virtual void draw(uint32_t sprite, uint32_t surface) = 0;
    virtual Element element(uint32_t window, int32_t id) = 0;
    virtual void place(uint32_t window, int32_t id, int32_t& x, int32_t& y) = 0;
    virtual void remove_element(uint32_t window, int32_t id) = 0;
    virtual void add_element(uint32_t window, int32_t id, int32_t x, int32_t y, uint32_t sprite) = 0; // owns the sprite
    virtual void redraw(uint32_t window, int32_t id) = 0;
    virtual int32_t& count(int part) = 0;                               // how many pictures of a part both sexes have
protected:
    ~PortraitPorts() = default;
};
void set_portrait_ports(PortraitPorts&);

struct Portraits : Object {
    enum Part : int { Hair, Eyes, Mouth, Head, kParts };                // as in Employee
    List& pictures(Part p, bool woman) {
        constexpr size_t kAt[] = {0x74, 0x3c, 0xac, 0x04};
        return field<List>(kAt[p] + (woman ? sizeof(List) : 0));
    }
    void create();
    void destroy();
    void draw(uint32_t surface, bool woman, const int32_t (&numbers)[kParts]);
    // Into a picture of a window. False: there is no such picture.
    bool show(uint32_t window, int32_t id, bool woman, const int32_t (&numbers)[kParts]);
    bool show(uint32_t window, int32_t id, Employee&);
};
} // namespace pc2::sim
