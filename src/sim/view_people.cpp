// Rows of little figures that stand for guests. Every figure is a picture of its own with a hint. They are made when they are needed, moved
// when they are there already, and removed when there are too many.
#include <algorithm>
#include <cstdio>
#include <strings.h>
#include "sim/company.h"
#include "sim/game.h"
#include "sim/game_queries.h"
#include "sim/game_windows.h"
#include "sim/gui_picture.h"
#include "sim/gui_window.h"
#include "sim/person.h"
#include "sim/rounding.h"
#include "sim/sprite.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"

namespace pc2::sim {
namespace {
constexpr const char* kFaces[kGuestGroups] = {"M_KIDS.spr", "M_TEENS.spr", "M_STUDIES.spr", "M_PROLLS.spr", "M_YUPPIES.spr", "M_BONZEN.spr", "M_GRUFTIES.spr",
    "M_TOURIES.spr"};
constexpr int32_t kFigure = 18;                             // wide, in dots

enum FirstId : int32_t { kCrowd = 201'000, kVisitsByHour = 202'000, kGuests = 203'000, kGuestsNear = 204'000 };  // of the pictures
struct Figures {
    gui::Window& w;
    int32_t id;                                             // of the next one
    enum Picture { MayChange, Stays };

    // Returns whether the figure is new or got another picture.
    bool put(int32_t x, int32_t y, const char* file, Picture change = MayChange) {
        const bool exists = w.find(id);
        bool changed = !exists;
        if (!exists) w.add_picture(id, x, y, file);
        else {
            w.move(id, x, y);
            if (change == MayChange && strcasecmp(w.picture(id)->name, file)) {
                w.set_picture(id, file);
                changed = true;
            }
        }
        return changed;
    }
    void put(int32_t x, int32_t y, const char* file, const char* hint, Picture change = MayChange) {
        put(x, y, file, change);
        w.set_hint(id++, hint);
    }
    void remove_others() { while (w.find(id)) w.remove(id++); }
};
struct Row { char text[64]; };
Row counted(int32_t n, const char* name) {
    Row r;
    std::snprintf(r.text, sizeof r.text, "%d %s", n, name);
    return r;
}
// "3 kids", "5 students" on lines of their own.
void write_hint(std::span<const int32_t, kGuestGroups> guests, char (&hint)[512]) {
    size_t length = 0;
    *hint = 0;
    for (int32_t g = 0; g < kGuestGroups; ++g)
        if (guests[size_t(g)])
            length += size_t(std::snprintf(hint + length, sizeof hint - length, "%s%d %s", length ? "\n" : "", guests[size_t(g)], role_name(Role(g))));
}
int32_t sum(std::span<const int32_t> n) {
    int32_t all = 0;
    for (const int32_t v : n) all += v;
    return all;
}
} // namespace

bool show_visits(gui::Window& w, int32_t field, int32_t own, const int32_t (&visits)[kGuestGroups][8]) {
    const gui::PictureRef* const background = w.picture(field);
    if (!background || !background->sprite) return false;
    constexpr int32_t kGap = 25, kFirstId = 210'000, kIdsPerGroup = 10'000, kIdsPerCompany = 1'000, kLowered = 3;
    const Size size = background->sprite->picture();
    const int32_t width = size.width, row_height = size.height >> 3;
    int32_t left, y;
    w.position(field, left, y);
    for (int32_t g = 0; g < kGuestGroups; ++g, y += row_height) {
        const int32_t all = sum(visits[g]), room = width - kGap;
        float step = 0, gap = kGap, x = float(left);        // the gap is between the own guests and the others
        if (all > 0) {
            if (all == 1 || room > all * kFigure) {
                step = kFigure;
                gap = float(width - all * kFigure);
            } else step = float(double(room - kFigure) / (all - 1));
        }
        const auto show = [&](int32_t company, int32_t top, const char* file, const char* hint) {
            Figures figures{w, kFirstId + g * kIdsPerGroup + company * kIdsPerCompany};
            for (int32_t i = 0; i < visits[g][company]; ++i, x += step) figures.put(truncate(x), top, file, hint, Figures::Stays);
            figures.remove_others();
        };
        show(own, y - kLowered, kFaces[g], counted(visits[g][own], texts()[text_id::kFirstGuestGroup + g]).text);
        x += gap;
        for (int32_t c = 0; c < 8; ++c) {
            if (c == own) continue;
            Company* const company = game().company_or_none(c);
            char ring[64], hint[128];
            std::snprintf(ring, sizeof ring, "SP_RING%02d.spr", company ? company->colour_index() + 1 : 1);
            std::snprintf(hint, sizeof hint, "%d %s %s %s", visits[g][c], texts()[text_id::kFirstGuestGroup + g], texts()[text_id::kTo], company
                ? company->name() : "???");
            show(c, y, ring, hint);
        }
    }
    return true;
}

bool show_crowd(gui::Window& w, int32_t field, std::span<const int32_t, kCrowdRoles> people) {
    constexpr const char* kPictures[kCrowdRoles] = {
        "M_X_KID_M01.spr", "M_X_TEEN_M01.spr", "M_X_STUDIE_M01.spr", "M_X_PROLL_M01.spr", "M_X_BUERO_M01.spr", "M_X_BONZE_M01.spr", "M_X_GRUFTIE_M01.spr",
        "M_X_PROLL_M01.spr",
        nullptr, nullptr, "M_X_BEAMTER_M01.spr", "M_X_FATMAN_M01.spr", nullptr, "M_X_POLIZIST_M01.spr", "M_X_PUTZKRAFT_M01.spr", "M_X_PROMI_M01.spr",
        "M_X_ARBEITSSUCH_M01.spr", "M_X_KOCH_M01.spr", "M_X_MANAGER_M01.spr", "M_X_BEDIENUNG_M01.spr", "M_X_LIEFERANT_M01.spr", nullptr, "M_X_PUNK_M01.spr",
        "M_X_WACHE_M01.spr",
        "M_X_BUERGERMEISTER_M01.spr", nullptr, nullptr, nullptr, nullptr, "M_X_PROFIKILLER_M01.spr", "M_X_SCHLAEGER_M01.spr", "M_X_KURIER_M01.spr",
        "M_X_KAMMERJAEGER_M01.spr", "M_X_PROMI_M01.spr", "M_X_TEUFEL_M01.spr", nullptr}; // the last ones never come to this place
    const gui::PictureRef* const background = w.picture(field);
    if (!background || !background->sprite) return false;
    const int32_t width = background->sprite->picture().width, all = sum(people);
    int32_t left, top, ignored, height;
    w.position(field, left, top);
    w.size_of(field, ignored, height);
    float step = 0, x = float(left);
    if (all <= 1 || width > all * kFigure) {                // in the middle
        if (all > 1) step = kFigure;
        x = float(double(x) + ((width - all * kFigure) >> 1));
    } else step = float(double(width - kFigure) / (all - 1));
    Figures figures{w, kCrowd};
    for (int32_t role = 0; role < kCrowdRoles; ++role) for (int32_t i = 0; i < people[size_t(role)]; ++i, ++figures.id, x += step)
        if (figures.put(truncate(x), top + ((height - kFigure) >> 1), kPictures[role])) w.set_hint(figures.id, role_name(Role(role)));
    figures.remove_others();
    return true;
}

void show_visits_by_hour(gui::Window& w, int32_t field, const int32_t (&visits)[Person::kTimeZones][kGuestGroups]) {
    constexpr int32_t kFace = 20, kTall = 16;
    int32_t left, top, width, height;
    w.position(field, left, top);
    w.size_of(field, width, height);
    const float column = float(width * 0.125);
    float x = float((width * 0.125 - kFace) * 0.5 + left);
    Figures figures{w, kVisitsByHour};
    for (const auto& guests : visits) {
        const int32_t all = sum(guests);
        const float step = all > 1 ? std::min(float(double(height - kTall) / all), float(kTall)) : 0;
        char hint[512];
        write_hint(guests, hint);
        float y = float(top);
        for (int32_t g = 0; g < kGuestGroups; ++g) for (int32_t i = 0; i < guests[g]; ++i, y += step) figures.put(truncate(x), truncate(y), kFaces[g], hint);
        x += column;
    }
    figures.remove_others();
}

void show_guests(gui::Window& w, int32_t field, std::span<const int32_t, kGuestGroups> guests) {
    constexpr int32_t kRows = 5, kWidest = 12;
    int32_t left, top, width, height;
    w.position(field, left, top);
    w.size_of(field, width, height);
    char hint[512];
    write_hint(guests, hint);
    const int32_t all = sum(guests);
    int32_t step = kWidest, per_row;                        // as wide as they fit into the rows
    do per_row = (width - kFigure) / step; while (per_row * kRows <= all && --step > 0);
    step = std::max(step, 1);
    Figures figures{w, kGuests};
    int32_t x = left, y = top, column = 0;
    for (int32_t g = 0; g < kGuestGroups; ++g) for (int32_t i = 0; i < guests[size_t(g)]; ++i) {
        figures.put(x, y, kFaces[g], hint);
        if (++column < per_row) x += step;
        else {
            column = 0;
            x = left;
            y += height / kRows;
        }
    }
    figures.remove_others();
}

void show_guests_near(gui::Window& w, int32_t field, std::span<const int32_t, kGuestGroups> guests) {
    constexpr int32_t kRows = 4, kRaised = 4, kFace = 16;
    constexpr float kWidest = 12;
    int32_t left, top, width, height;
    w.position(field, left, top);
    w.size_of(field, width, height);
    const int32_t half = width >> 1;                        // two columns
    const float row = float(height * 0.25);
    Figures figures{w, kGuestsNear};
    float y = 0;
    for (int32_t g = 0; g < kGuestGroups; ++g) {
        const int32_t n = guests[size_t(g)];
        const float step = n > 1 ? std::min(float(double(half - kFace) / n), kWidest) : 0;
        y = g % kRows ? y + row : float(top - kRaised);
        float x = float(g < kRows ? left : half + left);
        const Row hint = counted(n, role_name(Role(g)));
        for (int32_t i = 0; i < n; ++i, x += step) figures.put(truncate(x), truncate(y), kFaces[g], hint.text);
    }
    figures.remove_others();
}
} // namespace pc2::sim
