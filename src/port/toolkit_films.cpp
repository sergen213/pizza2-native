// The film library for the elements of windows, through the imports of the original: see src/port/films.cpp.
#include "port/guest_io.h"
#include "port/toolkit.h"
#include "sim/archives.h"
#include "sim/films.h"

namespace pc2::port {
using namespace guest;
namespace {
struct ImportedFilms final : sim::Films {
    static uint32_t bink(addr import, std::initializer_list<uint32_t> arguments) { return call(ref<addr>(import), arguments); }
    uint32_t open(sim::Archives& archives, const char* file) override {
        constexpr uint32_t kFileHandle = 0x800000;
        return bink(0x55c2c0, {archives.open_handle(file), kFileHandle});
    }
    void close(uint32_t film) override { bink(0x55c2b8, {film}); }
    sim::Size size(uint32_t film) override { return ref<sim::Size>(film); }
    bool frame_is_due(uint32_t film) override { return !bink(0x55c2ac, {film}); }
    void rewind(uint32_t film) override { bink(0x55c2b4, {film, 1, 0}); }
} g_films;
} // namespace

void connect_films() { sim::set_films(g_films); }
} // namespace pc2::port
