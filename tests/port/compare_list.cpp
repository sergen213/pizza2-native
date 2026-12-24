#include "compare.h"
#include <random>
#include "sim/list.h"

using namespace pc2;
using namespace pc2::live;
namespace {
class ListCompare : public Compare {};
enum Operation { Create, Add, AddWithId, Remove, RemoveItem, Find, FindOther, PositionOf, IdOf, ToPosition, Clear, Destroy };
struct Step { Operation what; uint32_t a = 0, b = 0; };

uint32_t original(guest::addr list, guest::addr out, const Step& s) {
    using guest::thiscall;
    switch (s.what) {
    case Create: return thiscall(0x4013a0, list, {s.a});
    case Add: return thiscall(0x4014b0, list, {s.a});
    case AddWithId: return thiscall(0x4015b0, list, {s.a, s.b});
    case Remove: return thiscall(0x4016b0, list, {s.a});
    case RemoveItem: return thiscall(0x401790, list, {s.a});
    case Find: return thiscall(0x4017f0, list, {s.a, 0});
    case FindOther: guest::ref<uint32_t>(out) = 77; return thiscall(0x4017f0, list, {s.a, out}) * 31 + guest::ref<uint32_t>(out);
    case PositionOf: return thiscall(0x401900, list, {s.a});
    case IdOf: return thiscall(0x401930, list, {s.a});
    case ToPosition: guest::ref<uint32_t>(out) = s.a; thiscall(0x4018c0, list, {out}); return guest::ref<uint32_t>(out);
    case Clear: thiscall(0x401440, list); return 0;
    case Destroy: thiscall(0x401480, list); return 0;
    }
    return 0;
}
uint32_t native(guest::addr list, guest::addr out, const Step& s) {
    auto& l = guest::ref<sim::List>(list);
    auto& value = guest::ref<int32_t>(out);
    switch (s.what) {
    case Create: l.create(s.a); return list;
    case Add: return uint32_t(l.add(s.a));
    case AddWithId: return uint32_t(l.add(s.a, int32_t(s.b)));
    case Remove: return l.remove(int32_t(s.a));
    case RemoveItem: return l.remove_item(s.a);
    case Find: return l.find(int32_t(s.a));
    case FindOther: { value = 77; const uint32_t r = l.find(int32_t(s.a), &value); return r * 31 + uint32_t(value); }
    case PositionOf: return uint32_t(l.position_of(s.a));
    case IdOf: return uint32_t(l.id_of(s.a));
    case ToPosition: value = int32_t(s.a); l.to_position(value); return uint32_t(value);
    case Clear: l.clear(); return 0;
    case Destroy: l.destroy(); return 0;
    }
    return 0;
}
template <class Run> uint32_t play(const std::vector<Step>& steps, guest::addr list, guest::addr out, Run run) {
    uint32_t hash = 0;
    for (const Step& s : steps) hash = hash * 16777619 ^ run(list, out, s);
    return hash;
}
} // namespace

TEST_F(ListCompare, SameResultsAndMemory) {
    on_guest([&] {
        const guest::addr list = guest::alloc(sizeof(sim::List)), out = guest::alloc(4);
        std::mt19937 engine(7);
        const auto random = [&] { return uint32_t(engine()); };
        for (const uint32_t room : {0u, 1u, 5u, 30u}) {
            std::vector<Step> steps{{Create, room}};
            for (int i = 0; i < 4000; ++i) {
                const uint32_t dice = random() % 100, item = 1 + random() % 90;
                const uint32_t key = random() % 2 ? random() % 70 : 100'000 + random() % 1500; // a position or an id
                steps.push_back(dice < 34 ? Step{Add, item} : dice < 38 ? Step{AddWithId, item, 100'000 + random() % 1500} : dice < 50 ? Step{RemoveItem, item} :
                                dice < 64 ? Step{Find, key} : dice < 76 ? Step{FindOther, key} : dice < 84 ? Step{PositionOf, item} : dice < 92 ? Step{IdOf, item} :
                                dice < 99 ? Step{ToPosition, key} : Step{Clear});
                if (i % 9 == 0) steps.push_back({Remove, 100'000 + random() % 1500});
            }
            // Positions in and just behind the list, and values that no list accepts.
            for (int i = 0; i < 30; ++i) steps.push_back({Add, uint32_t(i)});
            for (const uint32_t at : {29u, 0u, 12u, uint32_t(-1), 99'999u}) { steps.push_back({Remove, at}); steps.push_back({FindOther, at}); }
            const Comparison c = compare([&] { return play(steps, list, out, original); }, [&] { return play(steps, list, out, native); });
            EXPECT_TRUE(c) << room << ": " << c;
            steps.push_back({Destroy});
            const Comparison d = compare([&] { return play(steps, list, out, original); }, [&] { return play(steps, list, out, native); });
            EXPECT_TRUE(d) << room << ", destroyed: " << d;
        }
        // The comparison itself has to notice one wrong byte.
        const Comparison wrong = compare([&] { return 0u; }, [&] { ++guest::ref<uint8_t>(out); return 0u; });
        EXPECT_EQ(wrong.outcome, Comparison::Outcome::Different);
        EXPECT_EQ(wrong.different_bytes, 1u);
    });
}
