// Sets of animations: their frames, the drawing of one, and the time that passes in it.
#include "sim/animation.h"
#include <algorithm>
#include <cstring>
#include <mutex>
#include "sim/archives.h"
#include "sim/drawing_ports.h"
#include "sim/host.h"
#include "sim/map_ports.h"

namespace pc2::sim {
namespace {
MapPorts* g_ports;
constexpr int32_t kMorePlaces = 20;
constexpr int8_t kEndless = -1;                 // as a number of repeats: the animation stops there
} // namespace
void set_map_ports(MapPorts& p) { g_ports = &p; }
MapPorts& map_ports() { return *g_ports; }

// ---- pictures ------------------------------------------------------------------------------------------------
void AnimationSet::load_frames() {
    if (!loads_late()) return;
    const Locked lock(map_ports().frames_lock());
    if (loaded()) return;
    auto* data = static_cast<uint8_t*>(host().allocate(frames_size()));
    Archives& archives = *from_address<Archives>(container());
    if (OpenFile* const f = archives.open(file().get())) {
        f->seek(int32_t(frames_offset()), OpenFile::From::Begin);
        archives.read(data, frames_size(), *f);
        archives.close(*f);
    }
    for (int32_t i = 0; i < frame_count(); ++i) {
        frames()[i] = frame_bytes()[i] ? data : nullptr;
        data += frame_bytes()[i];
    }
    loaded() = 1;
}
void AnimationSet::drop_frames() {
    if (!loads_late()) return;
    const Locked lock(map_ports().frames_lock());
    if (!loaded()) return;
    // All frames lie in one block, which begins with the first frame that has a picture.
    bool released = false;
    for (int32_t i = 0; i < frame_count(); ++i) {
        if (frames()[i] && !released) {
            released = true;
            host().release(frames()[i].get());
        }
        frames()[i] = nullptr;
    }
    loaded() = 0;
}
AnimationSet::Bounds AnimationSet::bounds() {
    if (bounds_left() == kUnknown) {
        bool any = false;
        for (int32_t i = 0; i < frame_count(); ++i) {
            if (!frame_widths()[i] || !frame_heights()[i]) continue;
            const int32_t width = bits_per_pixel() == 8 ? frame_widths()[i] : frame_widths()[i] / 2;
            const int32_t left = frame_lefts()[i], top = frame_tops()[i], right = left + width, bottom = top + frame_heights()[i];
            bounds_left() = any ? std::min(bounds_left(), left) : left;
            bounds_top() = any ? std::min(bounds_top(), top) : top;
            bounds_right() = any ? std::max(bounds_right(), right) : right;
            bounds_bottom() = any ? std::max(bounds_bottom(), bottom) : bottom;
            any = true;
        }
        if (!any) return {0, 0, 0, 0};
    }
    return {bounds_left(), bounds_top(), bounds_right() - bounds_left(), bounds_bottom() - bounds_top()};
}

// ---- places --------------------------------------------------------------------------------------------------
// Whoever changes an entry has this. The original has a lock only in add(), advance() and preview(): what another thread changes while add() copies the
// table, or before preview() puts back what it has tried, is lost there. Then somebody stands at the corner of the map, or walks off it.
static std::recursive_mutex g_changes;
int32_t AnimationSet::add(int32_t index) {
    const Locked lock(map_ports().animation_lock());
    const std::lock_guard change(g_changes);
    if (index == -1)
        for (index = 0; index < capacity() && animations()[index].sequence != Animation::kFree;) ++index;
    if (index >= capacity()) {
        const int32_t room = index + kMorePlaces, used = animations() ? capacity() : 0;
        auto* more = static_cast<Animation*>(host().allocate(uint32_t(room) * sizeof(Animation)));
        if (used) std::memcpy(more, animations().get(), size_t(used) * sizeof(Animation));
        for (int32_t i = used; i < room; ++i) more[i].sequence = Animation::kFree;
        if (animations()) host().release_later(animations().get());
        shared(animations().value) = address_of(more);
        shared(capacity()) = room;
    }
    Animation& a = animations()[index];
    std::memset(&a, 0, sizeof a);
    a.direction = 1;
    a.speed = 1;
    return index;
}
void AnimationSet::remove(int32_t index) {
    const std::lock_guard change(g_changes);
    if (index >= 0 && index < capacity()) animations()[index].sequence = Animation::kFree;
}

// ---- position ------------------------------------------------------------------------------------------------
bool AnimationSet::set_position(int32_t index, double x, double y) {
    const std::lock_guard change(g_changes);
    if (!valid(index)) return false;
    animations()[index].x = x;
    animations()[index].y = y;
    return true;
}
bool AnimationSet::set_target(int32_t index, double x, double y) {
    const std::lock_guard change(g_changes);
    if (index < 0 || index >= capacity()) return false;
    animations()[index].target_x = x;
    animations()[index].target_y = y;
    return true;
}
bool AnimationSet::position(int32_t index, int32_t& x, int32_t& y) { return valid(index) && any_position(index, x, y); }
bool AnimationSet::any_position(int32_t index, int32_t& x, int32_t& y) {
    if (index < 0 || index >= capacity()) return false;
    x = whole(animations()[index].x);
    y = whole(animations()[index].y);
    return true;
}
AnimationSet::FrameBox AnimationSet::frame_box(int32_t index) {
    const int32_t frame = animations()[index].frame;
    return {frame_widths()[frame], frame_heights()[frame], frame_lefts()[frame], frame_tops()[frame]};
}
void AnimationSet::frame_corner(int32_t index, int32_t& x, int32_t& y) {
    const Animation& a = animations()[index];
    const Sequence& s = sequences()[a.sequence];
    x = frame_lefts()[a.frame] + whole(s.offset_x);
    y = frame_tops()[a.frame] + whole(s.offset_y);
}
void AnimationSet::add_frame_corner(int32_t index, int32_t& x, int32_t& y) {
    if (!valid(index)) return;
    const Animation& a = animations()[index];
    const Sequence& s = sequences()[a.sequence];
    x = whole(x + s.offset_x) + (frame_widths()[a.frame] >> 2) + frame_lefts()[a.frame];
    y = whole(y + s.offset_y) + frame_tops()[a.frame];
}
void AnimationSet::set_frame(int32_t index, int32_t frame) {
    const std::lock_guard change(g_changes);
    if (valid(index) && frame >= 0 && frame < frame_count()) animations()[index].frame = int16_t(frame);
}

// ---- sequences -----------------------------------------------------------------------------------------------
uint16_t AnimationSet::interval(const Animation& a) {
    return uint16_t(whole(1000.0 / (sequences()[a.sequence].frames_per_second * a.speed * speed())));
}
void AnimationSet::set_speed(int32_t index, double speed) {
    const std::lock_guard change(g_changes);
    animations()[index].speed = speed;
    animations()[index].interval_ms = interval(animations()[index]);
}
int32_t AnimationSet::named_sequence(int32_t index) {
    if (index < 0 || index >= capacity()) return -1;
    const int32_t sequence = animations()[index].sequence;
    return sequences()[sequence].name[0] ? sequence : -1;
}
void AnimationSet::set_sequence(int32_t index, int32_t sequence) {
    const std::lock_guard change(g_changes);
    if (sequence < 0 || sequence >= sequence_count() || !sequences()[sequence].name[0]) return;
    const bool ran = animations()[index].running;
    if (ran) stop(index);
    animations()[index].sequence = sequence;
    if (ran) start(index, -1);
}
void AnimationSet::stop(int32_t index) {
    const std::lock_guard change(g_changes);
    if (valid(index)) animations()[index].running = animations()[index].timed = 0;
}
void AnimationSet::restart_clock(int32_t index) {
    const std::lock_guard change(g_changes);
    if (index < 0 || index >= capacity()) return;
    animations()[index].timed = 0;
    animations()[index].steps_left = 0;
}
bool AnimationSet::start(int32_t index, int32_t sequence) {
    const std::lock_guard change(g_changes);
    const Animation& a = animations()[index];
    if (a.running == 1 && a.sequence == sequence) return true;
    if (sequence != -1) set_sequence(index, sequence);
    return start_segment(index, 0, false);
}
bool AnimationSet::start_segment(int32_t index, int32_t segment, bool only_this_one) {
    const std::lock_guard change(g_changes);
    if (!valid(index) || segment < 0 || segment >= Sequence::kSegments) return false;
    Animation& a = animations()[index];
    if (sequences()[a.sequence].segments[segment].first == -1) return false;
    a.running = 1;
    a.timed = a.one_segment = a.resting = a.no_other_segment = 0;
    enter_segment(index, segment);
    a.one_segment = only_this_one;
    return true;
}
void AnimationSet::enter_segment(int32_t index, int32_t segment) {
    Animation& a = animations()[index];
    const Segment& s = sequences()[a.sequence].segments[segment];
    if (s.repeats == kEndless) { stop(index); return; }
    a.frame = s.first;
    a.repeat = 0;
    a.segment = int16_t(segment);
    a.interval_ms = interval(a);
    a.direction = uint16_t(s.first) > uint16_t(s.last) ? -1 : 1;
}

// ---- time ----------------------------------------------------------------------------------------------------
void AnimationSet::next_frame(Animation& a) {
    if (a.direction > 0) a.frame = a.frame + 1 < frame_count() ? int16_t(a.frame + 1) : int16_t(0);
    else a.frame = int16_t((a.frame < 1 ? frame_count() : a.frame) - 1);
}
bool AnimationSet::finish_segment(int32_t index, int32_t& steps) {
    Animation& a = animations()[index];
    const Sequence& sequence = sequences()[a.sequence];
    const Segment& done = sequence.segments[a.segment];
    if (a.one_segment) { stop(index); return false; }
    int next = a.segment;
    if (!a.no_other_segment) {
        do next = (next + 1) % Sequence::kSegments;
        while (sequence.segments[next].first == -1 && next != a.segment);
        if (sequence.segments[next].first == -1) { stop(index); return false; }
    } else if (done.last == done.first && sequence.step_x == 0 && sequence.step_y == 0) {
        a.resting = 1;
        steps = 1;
    }
    if (next == a.segment) a.no_other_segment = 1;
    enter_segment(index, next);
    return true;
}
bool AnimationSet::advance(int32_t index, uint32_t now, double& x, double& y, bool* arrived) {
    if (arrived) *arrived = false;
    Animation& animation = animations()[index];
    if (!animation.running) return false;
    int32_t steps = animation.steps_left;
    const uint16_t interval_ms = animation.interval_ms;
    animation.steps_left = 0;
    if (!animation.timed) {
        animation.next_step = now + interval_ms;
        animation.timed = 1;
    } else {
        if (animation.resting) return false;
        for (; animation.next_step <= now; ++steps) animation.next_step += interval_ms;
    }
    for (; steps > 0; --steps) {
        const Segment& s = sequences()[animation.sequence].segments[animation.segment];
        const bool way_back = s.there_and_back && (animation.repeat & 1);
        if (animation.frame != (way_back ? s.first : s.last)) next_frame(animation);
        else if (++animation.repeat < s.repeats) {
            if (s.there_and_back) {
                animation.direction = int8_t(-animation.direction);
                next_frame(animation);
            } else animation.frame = s.first;
        } else if (!finish_segment(index, steps)) return true;

        const Sequence& sequence = sequences()[animation.sequence];
        x += sequence.step_x;
        y += sequence.step_y;
        if (!arrived) continue;
        const auto reached = [](double step, double at, double target) { return step == 0 || (step > 0 ? at >= target : at <= target); };
        if (reached(sequence.step_x, x, animation.target_x) && reached(sequence.step_y, y, animation.target_y)) {
            animation.steps_left = int16_t(steps - 1);
            *arrived = true;
            x = animation.target_x;
            y = animation.target_y;
            break;
        }
    }
    return true;
}
bool AnimationSet::advance(int32_t index, uint32_t now, Position* reached, bool* arrived) {
    if (!valid(index)) return false;
    const Locked lock(map_ports().animation_lock());
    const std::lock_guard change(g_changes);
    Animation& a = animations()[index];
    const bool ran = advance(index, now, a.x, a.y, arrived);
    if (reached) *reached = {a.x, a.y};
    return ran;
}
void AnimationSet::preview(int32_t index, uint32_t now, Position& reached, bool& arrived) {
    if (!valid(index)) return;
    const Locked lock(map_ports().animation_lock());
    const std::lock_guard change(g_changes);
    Animation& a = animations()[index];
    const Animation before = a;
    advance(index, now, a.x, a.y, &arrived);
    reached = {a.x, a.y};
    a = before;
}

// ---- drawing ---------------------------------------------------------------------------------------------------
Point AnimationSet::show_frame(int32_t index, double x, double y) {
    if (!loaded()) load_frames();
    const Animation& a = animations()[index];
    row_bytes() = frame_widths()[a.frame];
    rows() = frame_heights()[a.frame];
    left() = int16_t(frame_lefts()[a.frame]);
    top() = int16_t(frame_tops()[a.frame]);
    const Sequence& s = sequences()[a.sequence];
    return {whole(x + s.offset_x), whole(y + s.offset_y)};
}
void AnimationSet::draw(Surface& s, int32_t index, double x, double y) {
    if (index < 0 || index >= capacity()) return;
    const Locked lock(map_ports().animation_lock());
    const Animation& a = animations()[index];
    if (a.sequence == Animation::kFree || a.frame < 0 || a.frame >= frame_count()) return;
    const Point at = show_frame(index, x, y);
    drawing_ports().draw(*this, s, frames()[a.frame].get(), colours().get(), at.x, at.y, row_bytes(), rows());
}
void AnimationSet::draw_in_view(Surface& s, ChangedArea& changed, int32_t index, double x, double y, Figure way, uint32_t outline) {
    if (index < 0 || index >= capacity()) return;
    const Locked lock(map_ports().animation_lock());
    if (animations()[index].sequence == Animation::kFree) return;
    const Point at = show_frame(index, x, y);
    const uint8_t* const data = frames()[animations()[index].frame].get();
    if (!data) return;
    if (flags() & kCoverage || way == Figure::Shadow || bits_per_pixel() != 8)
        drawing_ports().draw_in_view(*this, s, changed, data, colours().get(), at.x, at.y, uint8_t(drawing_ports().daylight()));
    else if (way < Figure::Mark) drawing_ports().draw_figure(*this, s, data, colours().get(), at.x, at.y, Figure::Plain, 0);
    else drawing_ports().draw_figure(*this, s, data, colours().get(), at.x, at.y, way, outline);
}
void AnimationSet::light_up(Surface& s, ChangedArea& changed, int32_t index, double x, double y) {
    if (index < 0 || index >= capacity()) return;
    const Locked lock(map_ports().animation_lock());
    if (animations()[index].sequence == Animation::kFree) return;
    const Point at = show_frame(index, x, y);
    light_up(s, changed, frames()[animations()[index].frame].get(), at.x, at.y);
}
bool AnimationSet::covers(int32_t index, int32_t x, int32_t y) {
    if (!valid(index)) return false;
    const Point at = show_frame(index, animations()[index].x, animations()[index].y);
    return pixel(frames()[animations()[index].frame].get(), x - at.x, y - at.y, nullptr);
}

void convert_sequence(const OldSequence& from, Sequence& to) {
    std::strcpy(to.name, from.name);
    to.step_x = from.step_x;
    to.step_y = from.step_y;
    to.frames_per_second = uint8_t(whole(from.frames_per_ms * 1000));
    to.offset_x = from.offset_x;
    to.offset_y = from.offset_y;
    for (int i = 0; i < OldSequence::kSegments; ++i) {
        const auto& s = from.segments[i];
        to.segments[i] = {int16_t(s.first), int16_t(s.last), int8_t(s.repeats), s.there_and_back == 1};
    }
    std::fill(to.segments + OldSequence::kSegments, to.segments + Sequence::kSegments, Segment{-1, 0, 0, 0});
}
} // namespace pc2::sim
