#pragma once
#include "sim/image.h"

namespace pc2::sim {
struct Archives;
struct Palette;
// A run of frames; first > last plays backwards.
struct Segment {
    int16_t first, last;                        // first = -1: unused
    int8_t repeats;
    uint8_t there_and_back;
};
// One direction or action of a figure.
struct Sequence {
    static constexpr int kSegments = 16;
    Segment segments[kSegments];
    double step_x, step_y;                      // movement on the map per frame
    double offset_x, offset_y;                  // where the figure stands relative to the frame's own position
    char name[16];                              // empty: the sequence does not exist
    uint8_t frames_per_second;
    uint8_t reserved[7];
};
static_assert(sizeof(Sequence) == 0x98);

// The state of one figure or object that is animated with a set.
struct Animation {
    static constexpr int32_t kFree = -1;
    int32_t sequence;                           // kFree: this place is not used
    uint32_t next_step;                         // game time in ms
    double x, y;
    double target_x, target_y;
    double speed;
    int16_t steps_left;                         // steps that were due when the target was reached
    int16_t frame;
    int16_t segment, repeat;
    int8_t direction;                           // 1 or -1, order of frames
    uint8_t reserved_39;
    uint16_t interval_ms;                       // between steps
    uint8_t timed;                              // next_step is valid
    uint8_t one_segment;                        // stop after the first segment
    uint8_t running;
    uint8_t no_other_segment;                   // the sequence has only one
    uint8_t resting;                            // reached a picture that never changes again
    uint8_t reserved_41[7];
};
static_assert(sizeof(Animation) == 0x48);

// An animation file and everything that is animated with it.
// As an image it is the frame that was drawn last.
struct AnimationSet : Image {
    static constexpr uint32_t kBytes = 0x98;
    Ptr<int16_t>& frame_widths() { return field<Ptr<int16_t>>(0x20); } // in bytes
    Ptr<int16_t>& frame_heights() { return field<Ptr<int16_t>>(0x24); }
    Ptr<uint16_t>& frame_lefts() { return field<Ptr<uint16_t>>(0x28); }
    Ptr<uint16_t>& frame_tops() { return field<Ptr<uint16_t>>(0x2c); }
    Ptr<uint32_t>& frame_bytes() { return field<Ptr<uint32_t>>(0x30); }
    uint8_t& loads_late() { return field<uint8_t>(0x34); }              // frames are loaded when first needed
    uint8_t& loaded() { return field<uint8_t>(0x35); }
    Ptr<char>& file() { return field<Ptr<char>>(0x38); }
    uint32_t& frames_offset() { return field<uint32_t>(0x3c); }
    uint32_t& frames_size() { return field<uint32_t>(0x40); }
    uint32_t& container() { return field<uint32_t>(0x44); }
    int32_t& capacity() { return field<int32_t>(0x48); }
    Ptr<Animation>& animations() { return field<Ptr<Animation>>(0x4c); }
    Ptr<Sequence>& sequences() { return field<Ptr<Sequence>>(0x50); }
    int32_t& bounds_left() { return field<int32_t>(0x54); }             // of all frames; kUnknown until asked for
    int32_t& bounds_top() { return field<int32_t>(0x58); }
    int32_t& bounds_right() { return field<int32_t>(0x5c); }
    int32_t& bounds_bottom() { return field<int32_t>(0x60); }
    int32_t& sequence_count() { return field<int32_t>(0x64); }
    int32_t& frame_count() { return field<int32_t>(0x68); }
    uint32_t& version() { return field<uint32_t>(0x70); }               // with a mark in front, see animation_file.cpp
    Ptr<Palette>& palette() { return field<Ptr<Palette>>(0x78); }       // its own; null with 16-bit frames
    Ptr<uint16_t>& colours() { return field<Ptr<uint16_t>>(0x7c); }
    Ptr<Ptr<uint8_t>>& frames() { return field<Ptr<Ptr<uint8_t>>>(0x80); }
    int32_t& has_own_sizes() { return field<int32_t>(0x88); }           // frame_bytes() is not a part of the file's data
    double& speed() { return field<double>(0x90); }

    static constexpr int32_t kUnknown = -999;
    struct Bounds { int32_t left, top, width, height; };
    struct Position { double x, y; };

    // ---- files (animation_file.cpp)
    bool create(Surface& display, Archives&, const char* name, bool late); // late: frames are loaded when first needed. false: no such file
    void destroy();

    void load_frames();
    void drop_frames();                         // frees memory; the next use loads them again
    Bounds bounds();

    int32_t add(int32_t index);                 // -1 = any free place; returns the place
    void remove(int32_t index);
    bool valid(int32_t index) { return index >= 0 && index < capacity() && animations()[index].sequence != Animation::kFree; }

    bool set_position(int32_t index, double x, double y);
    bool set_target(int32_t index, double x, double y);
    Position target(int32_t index) { return {animations()[index].target_x, animations()[index].target_y}; }
    bool position(int32_t index, int32_t& x, int32_t& y);               // whole pixels, towards zero
    bool any_position(int32_t index, int32_t& x, int32_t& y);           // the same, also for a free place
    void set_speed(int32_t index, double speed);
    void set_frame(int32_t index, int32_t frame);
    int32_t frame(int32_t index) { return valid(index) ? animations()[index].frame : 0; }
    int32_t named_sequence(int32_t index);      // -1 when it has no name
    void set_sequence(int32_t index, int32_t sequence);

    void stop(int32_t index);
    void restart_clock(int32_t index);          // the time until now does not count
    bool start(int32_t index, int32_t sequence); // -1 = the present one. Nothing changes when it already runs
    bool start_segment(int32_t index, int32_t segment, bool only_this_one);
    // Does every step that is due and moves x and y. With arrived != nullptr it also looks for the target and stays there.
    bool advance(int32_t index, uint32_t now, double& x, double& y, bool* arrived);
    bool advance(int32_t index, uint32_t now, Position* reached = nullptr, bool* arrived = nullptr); // its own position, locked
    void preview(int32_t index, uint32_t now, Position& reached, bool& arrived); // where advance() would lead

    struct FrameBox { int32_t width, height, left, top; };
    FrameBox frame_box(int32_t index);
    void frame_corner(int32_t index, int32_t& x, int32_t& y);       // of the present frame, relative to the figure
    void add_frame_corner(int32_t index, int32_t& x, int32_t& y);   // the same added to a place, plus a quarter of the frame's width

    // ---- drawing. x and y are added to the offset of the sequence
    void draw(Surface&, int32_t index, double x, double y);
    // In the view of a map. Pictures with coverage, and all with Figure::Shadow, are lit like the things around them; other ones are always bright.
    void draw_in_view(Surface&, ChangedArea&, int32_t index, double x, double y, Figure, uint32_t outline);
    void light_up(Surface&, ChangedArea&, int32_t index, double x, double y);
    bool covers(int32_t index, int32_t x, int32_t y); // whether a pixel is visible there, for a figure at its own position
    using Image::draw;
    using Image::draw_in_view;
    using Image::light_up;

private:
    Point show_frame(int32_t index, double x, double y); // makes this the image of the present frame, and returns its place
    void enter_segment(int32_t index, int32_t segment);
    void next_frame(Animation&);
    bool finish_segment(int32_t index, int32_t& steps); // false: the animation has ended
    void convert_frames();                      // of 16 bits, to the pixels of the screen
    uint16_t interval(const Animation&);
};

struct OldSequence {                            // in files from before version 1
    static constexpr int kSegments = 6;
    char name[16];
    struct { int32_t first, last, there_and_back, repeats; } segments[kSegments];
    double step_x, step_y;
    double frames_per_ms;
    double offset_x, offset_y;
};
static_assert(sizeof(OldSequence) == 0x98);
// On the game's heap
AnimationSet* new_animations(Surface& display, Archives&, const char* file); // frames are loaded late
AnimationSet* load_animations(Surface& display, Archives&, const char* file); // all of it; null: no such file
void delete_animations(AnimationSet*);          // null is allowed
void convert_sequence(const OldSequence&, Sequence&);
// The original's conversion to whole numbers: towards zero, and the low 32 bits of numbers that are too large.
inline int32_t whole(double v) { return int32_t(int64_t(v)); }
} // namespace pc2::sim
