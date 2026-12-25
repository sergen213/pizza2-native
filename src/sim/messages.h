#pragma once
#include "sim/list.h"
#include "sim/object.h"
#include "sim/stream.h"

namespace pc2::sim {
struct Building;
struct Messages;
struct Sound;
// What the game tells the user: a small letter at the lower edge of the city, which opens when he clicks it.
enum class MessageKind : int32_t { General, Mission, Branch, Town, Attack, Warning, Victory };
struct Message {
    static constexpr int32_t kNoElement = -1, kNoBuilding = -1;
    static constexpr size_t kTitle = 64;
    int32_t bytes;                                  // with the text
    MessageKind kind;
    int32_t element;                                // of the window; kNoElement: not shown
    int32_t target_x;
    int32_t was_read;
    int32_t stays;                                  // is not thrown away for a new one
    Ptr<Messages> owner;
    float x, speed;                                 // it slides to its place; speed in pixels per second
    int32_t values[2];                              // what the button in the letter leads to
    int32_t statement;                              // of the adviser
    int32_t building;                               // number in the current city
    int32_t tag;                                    // set by whoever wants to find the message again
    char title[kTitle];
    char text[1];                                   // as long as it is
};
static_assert(offsetof(Message, text) == 0x78);

class MessagePorts {
public:
    virtual Sound& sound() = 0;
    virtual bool has_element(uint32_t window, int32_t id) = 0;
    virtual void add_button(uint32_t window, int32_t id, int32_t x, int32_t y, const char* picture) = 0;
    virtual void remove_element(uint32_t window, int32_t id) = 0;
    virtual void set_hint(uint32_t window, int32_t id, const char* title) = 0;      // in lines that are not too long
    virtual void slide(uint32_t window, int32_t id, Message&) = 0;                  // from now on Messages::move() is called for every picture
    virtual void move_element(uint32_t element, int32_t x, int32_t y) = 0;
protected:
    ~MessagePorts() = default;
};
void set_message_ports(MessagePorts&);

struct Messages : Object {
    static constexpr int32_t kShown = 9;
    List& all() { return field<List>(0x04); }                           // the oldest first
    int32_t& first_x() { return field<int32_t>(0x20); }
    int32_t& y() { return field<int32_t>(0x24); }
    int32_t& distance() { return field<int32_t>(0x28); }                // from one to the next
    int32_t& first_element() { return field<int32_t>(0x2c); }
    int32_t& shown() { return field<int32_t>(0x30); }
    uint32_t& window() { return field<uint32_t>(0x34); }                // 0: none

    void create();
    void destroy();
    void clear();
    void save(Writer&);
    void load(Reader&);

    // Returns the id, or -1 when there is no room on the screen.
    int32_t add(int32_t statement, MessageKind, int32_t value, int32_t value_2, Building*, bool stays, const char* title, const char* text);
    int32_t tell(int32_t statement, MessageKind, int32_t value, int32_t value_2, Building*, bool stays, const char* title, const char* text); // the same with its sounds
    bool remove(int32_t number, bool even_if_it_stays);
    void mark_as_read(int32_t number);
    void set_tag(int32_t number, int32_t tag);
    Message* with_element(int32_t element, int32_t& number);            // number is only set when there is one
    Message* with_tag(int32_t tag);
    Message* with_tag(int32_t tag, Building*);                          // about this building

    bool show(uint32_t window, int32_t first_element);                  // false: they are shown already
    void hide(bool window_stays);
    void move(uint32_t element, uint32_t passed_ms, Message&);
private:
    void add_element(Message&, int32_t element, int32_t x);
    int32_t free_element(int32_t& x);
    bool remove_oldest();
};
} // namespace pc2::sim
