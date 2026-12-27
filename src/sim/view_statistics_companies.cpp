// The statistics about the companies: their scores as a graph.
#include <algorithm>
#include <cstdio>
#include <numeric>
#include "sim/game_queries.h"
#include "sim/score.h"
#include "sim/text_numbers.h"
#include "sim/view_pages_town.h"
#include "sim/view_town_internal.h"

namespace pc2::sim {
namespace {
enum { kFirstCompany = 1018, kFirstText = 1025, kCanvas = 1043, kMost, kEnd, kHelp = 8000, kTotal };
constexpr int32_t kLogos[kCompanies] = {1017, 1011, 1012, 1015, 1016, 1010};
constexpr int32_t kEverything = -1, kSubjects = 8;
constexpr int32_t kSubjectButtons[kSubjects] = {1004, 1005, 1006, 1003, 1008, 1009, 1007, 1002};
constexpr Score::Points Score::* kPoints[kSubjects] = {&Score::building_points, &Score::mission_points, &Score::staff_points, &Score::finance_points,
                                                       &Score::advertising_points, &Score::recipe_points, &Score::crime_points, &Score::rating_points};
auto& state() { return town_view_state().companies; }
int32_t points(const Score& s) {
    if (state().subject == kEverything) return s.sums.total;
    const Score::Points& p = s.*kPoints[state().subject];
    return std::accumulate(std::begin(p), std::end(p), 0);
}
int32_t name_of(int32_t company) { return kFirstText + company * 3; } // then a sign and the score, as ids

void show_scores(Game& g, gui::Window& w) {
    for (int32_t i = 0; i < kCompanies; ++i) if (g.company_or_none(i)) show_number(w, name_of(i) + 2, state().scores[i]->sums.total);
}
void mark_subject(gui::Window& w) {
    if (state().subject == kEverything) w.press_text_button(kTotal, true);
    else w.press(kSubjectButtons[state().subject], true);
}
void draw_graph(Game& g, gui::Window& w) {
    constexpr int32_t kEdge = 3;
    gui::Canvas& c = canvas(w, kCanvas);
    c.clear();
    const int32_t played = g.clock().days;
    if (!played) return show_no_data(c, *state().font);
    gui::Brush* const unused = c.round_brush(0, 3);         // as in the original
    const int32_t width = c.size().width - kEdge, height = c.size().height - kEdge;
    int32_t most = 0;
    for (int32_t i = 0; i < kCompanies; ++i) if (Company* const company = g.company_or_none(i); company && state().shown[i])
        for (int32_t quarter = 0; quarter < played; ++quarter) most = std::max(most, points(*company->scores().at<Score>(quarter)));
    show_number(w, kMost, most);
    const float scale = most > 0 ? float(double(height) / float(most)) : 0, step = float(double(width) / played);
    print(w, kEnd, "%d/%d", g.clock().shown_quarter, g.clock().year);
    for (int32_t i = 0; i < kCompanies; ++i) if (Company* const company = g.company_or_none(i); company && state().shown[i] == 1)
        draw_curve(c, height, step, 1, float(height), 0, played, company->colour(), [&](int32_t quarter) {
            return points(*company->scores().at<Score>(quarter)) * double(scale);
        });
    c.redraw();
    gui::Canvas::delete_brush(unused);
}
void choose_subject(Game& g, gui::Window& w, int32_t subject) {
    for (const int32_t id : kSubjectButtons) w.press(id, false);
    w.press_text_button(kTotal, subject == kEverything);
    state().subject = subject;
    show_scores(g, w);
    draw_graph(g, w);
    mark_subject(w);
}
} // namespace

void fill_companies(gui::Window& w) {
    Game& g = game();
    count_best_scores(g, state().scores);
    town_view_ports().at_end(w, TownViewPorts::Page::Companies);
    load_graph_font(state().font);
    for (int32_t i = 0; i < kCompanies; ++i) {
        const int32_t name = name_of(i), sign = name + 1, score = name + 2;
        Company* const c = g.company_or_none(i);
        for (const int32_t id : {kFirstCompany + i, name, sign, score, kLogos[i]}) {
            if (c) w.show(id, true);
            else w.hide_now(id);
        }
        if (!c) {
            state().shown[i] = 0;
            continue;
        }
        char file[32];
        std::snprintf(file, sizeof file, "LOGOS__0%d.spr", c->logo() + 1);
        w.set_picture(kLogos[i], file);
        w.set_text(name, c->name());
        w.press(kFirstCompany + i, state().shown[i]);
        show_number(w, score, state().scores[i]->sums.total);
        for (const int32_t id : {name, sign, score}) w.set_text_colour(id, c->colour());
    }
    w.press_text_button(kTotal, true);
    for (const int32_t id : {int32_t(kMost), int32_t(kEnd)}) show_phrase(w, id, kBlank);
    draw_graph(g, w);
    mark_subject(w);
}
void end_companies() { release(state().font); }
void on_company_statistics_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    Game& g = game();
    if (note == gui::Note::WindowHide) {
        for (Ptr<Score>& s : state().scores) if (s) {
            host().release(s.get());
            s = nullptr;
        }
        return;
    }
    if (note == gui::Note::Answer) {
        if (id != kDayHasPassed) return;
        show_scores(g, w);
        return draw_graph(g, w);
    }
    if (note != gui::Note::Button) return;
    if (g.dialog()) close_dialog(g);
    if (id == kHelp) return help(g, "sk_unternehmensvergleich.txt", text_id::kBenchmarking);
    if (id == kTotal) return choose_subject(g, w, kEverything);
    if (id >= kFirstCompany && id < kFirstCompany + kCompanies) {
        state().shown[id - kFirstCompany] = value == 1;
        mark_subject(w);
        return draw_graph(g, w);
    }
    for (int32_t i = 0; i < kSubjects; ++i) if (id == kSubjectButtons[i]) return choose_subject(g, w, i);
}
} // namespace pc2::sim
