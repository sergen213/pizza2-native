#include "compare_rivals.h"
#include "sim/rival_mind.h"

// A mind that is absent changes nothing: the computer players do the same as without one, to the last byte and random number.
using namespace pc2;
using namespace pc2::live;
namespace {
struct Absent final : sim::RivalMind {
    State state(int32_t) override { return State::Absent; }
    void look(sim::MindView&&) override { std::abort(); }
    sim::Move take(int32_t) override { std::abort(); }
    void tell(int32_t, sim::MoveResult&&) override { std::abort(); }
    void forget_everything() override {}
} g_absent;
struct MindCompare : Compare, testing::WithParamInterface<const char*> {};
INSTANTIATE_TEST_SUITE_P(Saves, MindCompare, testing::Values("third-quarter.piz", "campaign-london.piz"),
                         [](const auto& i) { std::string s = i.param; s.resize(s.size() - 4); std::ranges::replace(s, '-', '_'); return s; });
} // namespace

TEST_P(MindCompare, AbsentIsTheSameAsNobody) {
    const Installed native([] { port::install_recipes(); port::install_restaurant(); port::install_city(); port::install_rivals_ports(); install_all(port::rivals_functions()); });
    ASSERT_NO_FATAL_FAILURE(load(GetParam()));
    on_guest([&] {
        port::map_ports();
        int different = 0;
        for (uint32_t seed = 1; seed <= 15; ++seed) {
            const auto play = [&](sim::RivalMind* mind, int turns) {
                GameStandsStill::forget_other_threads();
                native.use();
                vary(seed);
                sim::set_rival_mind(mind);
                for (int i = 0; i < turns; ++i) for (const uint32_t p : players()) if (rivals().rival(int32_t(p)).is_computer()) {
                    rivals().notice_state(int32_t(p));
                    rivals().take_turn(int32_t(p));
                }
                return 0u;
            };
            const GameStandsStill lock;
            const Comparison c = live::compare([&] { return play(nullptr, 8); }, [&] { return play(&g_absent, 8); }, with_native_neighbours());
            EXPECT_TRUE(c) << "seed " << seed << ": " << c;
            different += live::compare([&] { return play(nullptr, 8); }, [&] { return play(nullptr, 4); }, with_native_neighbours()).outcome == Comparison::Outcome::Different;
        }
        EXPECT_EQ(different, 15) << "the turns do too little to prove anything";
    });
}
