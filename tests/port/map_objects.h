#pragma once
// Maps, figures and animations of a loaded game, for the comparisons of the map functions.
#include "compare.h"
#include <random>
#include "port/map.h"
#include "port/port.h"
#include "sim/map.h"

namespace pc2::live {
constexpr uint32_t kFrozenMs = 100'000'000;             // the time in the copies of compare()
struct FrozenPorts final : port::MapPorts {
    uint32_t game_ms() override { return kFrozenMs; }
};

class MapCompare : public Compare {
public:
    static inline FrozenPorts* ports;
protected:
    void SetUp() override {
        Compare::SetUp();
        if (IsSkipped() || HasFatalFailure()) return;
        port::map_ports();                              // its memory is there before the copies are made
        ports = new FrozenPorts;
        sim::set_map_ports(*ports);
    }
    // The game stands still afterwards: people, cars and planes that a test has found stay where they are.
    void load(const std::string& save) {
        Compare::load(save);
        if (IsSkipped() || HasFatalFailure()) return;
        ref<uint32_t>(Game::object() + 0x1508) = 1;
        Game::pause(500);
    }
};
inline guest::addr at(const void* p) { return guest::to_guest(p); }
inline uint32_t arg(int32_t v) { return uint32_t(v); }
inline sim::SpriteLibrary& library() { return ref<sim::SpriteLibrary>(ref<uint32_t>(0x57c5cc)); }
inline std::vector<sim::Map*> all_maps() {
    std::vector<sim::Map*> out;
    sim::List& list = library().maps();
    for (int32_t i = 0; i < list.live; ++i) out.push_back(list.at<sim::Map>(i));
    return out;
}
inline std::vector<sim::Figure*> figures_of(sim::Map& map) {
    std::vector<sim::Figure*> out;
    for (sim::Figure* f = map.figures().get(); f; f = f->next().get()) out.push_back(f);
    return out;
}
struct Moving { sim::AnimationSet* set; int32_t index; };
inline std::vector<Moving> all_animations() {           // of figures and of objects on the maps
    std::vector<Moving> out;
    for (sim::Map* m : all_maps()) {
        for (sim::Figure* f : figures_of(*m)) out.push_back({f->animations().get(), f->animation()});
        for (int32_t i = 0; i < m->cell_count(); ++i) {
            const sim::CellState* s = m->cell(i)->state.get();
            for (int32_t k = 0; s && k < s->object.animation_count; ++k) out.push_back({s->object.animations[k].kind->set.get(), s->object.animations[k].animation});
        }
    }
    return out;
}
struct Hash { // of results that are not in the game's memory
    uint32_t value = 2166136261u;
    template <class T> Hash& operator<<(const T& v) {
        const auto* p = reinterpret_cast<const uint8_t*>(&v);
        for (size_t i = 0; i < sizeof v; ++i) value = (value ^ p[i]) * 16777619;
        return *this;
    }
};
// Compares the original with the native function, and then with itself while everything of install_map() is in place: that
// tests the bridge between both worlds, and the native functions together with the rest of the original.
inline void expect_same(const std::string& what, const std::function<uint32_t()>& original, const std::function<uint32_t()>& native, CompareOptions o = {}) {
    for (const port::MapPorts* p : {static_cast<port::MapPorts*>(MapCompare::ports), &port::map_ports()}) {
        o.ignore.emplace_back(p->scratch(), p->kScratchBytes);  // the original has these things on its stack
        o.ignore.emplace_back(p->stream_buffer(), 1u << 16);
    }
    o.ignore.emplace_back(0x58073c, 16);                        // the original also stores the limits of the view here, where nobody reads them
    // Other threads of the game still draw. The copies begin with all locks in the hands of this thread, so nobody is missing who has to
    // give one back.
    std::vector<sim::Lock*> locks{&ref<sim::Lock>(0x5842a0), &ref<sim::Lock>(0x584248), &sim::host().list_lock()};
    if (Game::object()) locks.insert(locks.begin(), {&ref<sim::Lock>(ref<uint32_t>(Game::object() + 0x240)), &ref<sim::Lock>(ref<uint32_t>(Game::object() + 0x248))});
    for (sim::Lock* l : locks) l->enter();
    const Comparison c = compare(original, native, o);
    EXPECT_TRUE(c) << what << ": " << c;
    const Comparison installed = compare(original, [&] {
        port::install_map();
        sim::set_map_ports(*MapCompare::ports);
        return original();
    }, o);
    EXPECT_TRUE(installed) << what << ", installed: " << installed;
    for (sim::Lock* l : locks) l->leave();
}
inline void expect_effect(const std::string& what, const std::function<uint32_t()>& native) {
    const Comparison c = compare([] { return 0u; }, native);
    EXPECT_EQ(c.outcome, Comparison::Outcome::Different) << what << " did nothing";
}
} // namespace pc2::live
