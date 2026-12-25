// Charts about a restaurant that several pages show.
#include "sim/branch_views.h"
#include "sim/font.h"
#include "sim/game.h"
#include "sim/gui_canvas.h"
#include "sim/restaurant.h"
#include "sim/rounding.h"
#include "sim/texts.h"

namespace pc2::sim {
static constexpr gui::Colour kBlack = 0;

// How busy the restaurant was on the day before, by three hours.
void draw_capacity(gui::Window& w, int32_t id, gui::Font& font, Restaurant* r, const int32_t* shows) {
    struct Curve { int32_t statistic; gui::Colour colour; };
    constexpr Curve kCurves[] = {{Restaurant::KitchenLoad, 0xff0000}, {Restaurant::NoSeat, 0x0000ff}, {Restaurant::ServiceLoad, 0x00a000}, {Restaurant::Served, 0x00ffff}};
    constexpr int32_t kMargin = 3, kPen = 3;
    Game& g = game();
    Company& company = *g.company(g.own_company());
    auto& canvas = *gui::pointer<gui::Canvas>(w.tell(id, gui::Kind::Canvas, gui::Message::GetContent));
    canvas.clear();
    if (!g.clock().days) {
        const auto size = canvas.size();
        auto& f = reinterpret_cast<Font&>(font);
        f.set_place_on_baseline(size.width / 2, size.height / 2, Font::Align::Middle);
        f.colour() = kBlack;
        gui::drawing().draw(font, *canvas.context, texts()[296]);
        canvas.redraw();
        return;
    }
    const float most = float(branch_ports().most_use_of_capacity(company, r));
    const int32_t width = canvas.size().width - kMargin, height = canvas.size().height - kMargin;
    const float step = float(width * 0.125), scale = most > 0 ? float(height / double(most)) : 0.0f;
    gui::Brush* const unused = canvas.round_brush(kBlack, kPen);
    for (int32_t i = 0; i < 4; ++i) {
        if (!shows[i]) continue;
        const auto load = [&](int32_t slot) { return branch_ports().use_of_capacity(company, kCurves[i].statistic, slot, r); };
        float x = 0, last_x = 0, last_y = float(height - load(kSlots) * double(scale));
        for (int32_t slot = 0; slot < kSlots; ++slot) {
            x = float(double(x) + step);
            const int32_t y = height - truncate(load(slot) * double(scale));
            canvas.line(truncate(last_x) + 1, truncate(last_y) + 2, truncate(x) + 1, y + 2, kBlack);    // the shadow
            canvas.line(truncate(last_x) + 1, truncate(last_y) + 1, truncate(x) + 1, y + 1, kCurves[i].colour);
            last_x = float(double(last_x) + step);
            last_y = float(y);
        }
    }
    canvas.redraw();
    gui::Canvas::delete_brush(unused);
}
void show_guests(gui::Window& w, int32_t id, int32_t company, Restaurant* r) {
    if (!r) return;
    int32_t guests[kGuestGroups][8] = {};
    for (int32_t group = 0; group < kGuestGroups; ++group) {
        guests[group][company] = r->guests_by_sex()[group][0] + r->guests_by_sex()[group][1];
        for (int32_t c = 0; c < kCompanies; ++c) if (c != company) guests[group][c] = r->guests_lost_to()[group][c];
    }
    branch_ports().show_guests(w, id, company, guests);
}
} // namespace pc2::sim
