// Texts with marks, from the game's help and missions:
//     {HEAD indent,radius,colour}  the bullets of lists: how far their text is indented, how large and in which colour they are
//     {DEF number,name.fnt}        a font, to be used by its number
//     {TEXT}                       everything before this is not shown
//     {F1} {C255,128,0}            another font; another colour, red green blue
//     {AL} {AR} {AC}               left, right or centred, from the next line
//     {ED} {E...}                  an entry of a list: with a bullet, or only indented. It ends with the paragraph
//     {-}                          here a word may be divided
// An end of a line is the end of a paragraph, except for the first one after {TEXT}. For drawing, the marks are translated into bytes:
// kMark, how many follow, which mark, and its numbers.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include "sim/gui_menu.h"
#include "sim/gui_text.h"
#include "sim/gui_window.h"
#include "sim/host.h"
#include "sim/rounding.h"

namespace pc2::sim::gui {
namespace {
constexpr uint8_t kMark = 1, kParagraph = '\r';
constexpr int32_t kListIndent = 20;                         // assumed on the line where a list begins, whatever the style says
enum MarkKind : uint8_t { MarkFont, MarkColour, MarkIndented, MarkBullet, MarkAlign, MarkDivision };
constexpr int32_t kNone = -1;

char capital(char c) { return c >= 'a' && c <= 'z' ? char(c - 32) : c; }
struct Arguments {                                          // of a mark, between its name and the }
    const char* at;
    void skip_separators() { while (*at && *at != '}' && (*at <= ' ' || *at == ',')) ++at; }
    int32_t number() {
        if (*at < '0' || *at > '9') return kNone;
        const int32_t n = std::atoi(at);
        while (*at >= '0' && *at <= '9') ++at;
        return n;
    }
    int32_t next_number() { skip_separators(); return number(); }
    char next_letter() { skip_separators(); return capital(*at); }
};
} // namespace

void Text::translate_marks(const char* source) {
    char* out = text.get();
    const auto put = [&](std::initializer_list<int32_t> bytes) { for (const int32_t b : bytes) *out++ = char(b); };
    bool head = true, line_begun = false;
    for (const char* in = source; *in; ++in) {
        const auto c = uint8_t(*in);
        if (c < ' ') {
            if (!head && c == '\n') {
                if (line_begun) put({kParagraph});
                line_begun = true;
            }
            continue;
        }
        if (c != '{') {
            if (!head) {
                put({c});
                line_begun = true;
            }
            continue;
        }
        const char* const begin = in + 1;
        for (++in; uint8_t(*in) >= ' ' && *in != '}';) ++in;
        char mark[128] = {};
        std::copy_n(begin, std::min<ptrdiff_t>(in - begin, sizeof mark - 1), mark);
        Arguments a{mark + 1};
        const char name = capital(mark[0]);
        if (!*in) --in;                                     // a mark that is not closed ends the text
        if (head) {
            if (name == 'D') {
                const int32_t number = a.next_number();
                a.skip_separators();
                (&style->fonts[0])[number] = menu().load_font(a.at);
            } else if (name == 'H') {
                while (*a.at > ' ') ++a.at;
                if (const int32_t indent = a.next_number(); indent != kNone) style->indent = indent;
                if (const int32_t radius = a.next_number(); radius != kNone) style->bullet_radius = std::min(radius, 20);
                if (const int32_t colour_of_bullet = a.next_number(); colour_of_bullet != kNone) style->bullet_colour = Colour(colour_of_bullet);
            } else if (name == 'T') head = false;
            continue;
        }
        switch (name) {
        case '-': put({kMark, 1, MarkDivision}); break;
        case 'A': {
            put({kMark, 2, MarkAlign});
            const char where = a.next_letter();
            if (where == 'C') put({int32_t(TextAlign::Centre)});
            else if (where == 'L') put({int32_t(TextAlign::Left)});
            else if (where == 'R') put({int32_t(TextAlign::Right)});
            break;
        }
        case 'C': {
            const int32_t red = a.number(), green = a.next_number(), blue = a.next_number();
            put({kMark, 4, MarkColour, red, green, blue});
            break;
        }
        case 'E': {
            const bool bullet = a.next_letter() == 'D';
            put({kMark, 2, bullet ? MarkBullet : MarkIndented, a.next_number()});
            break;
        }
        case 'F': put({kMark, 2, MarkFont, a.number()}); break;
        default: break;
        }
    }
    *out = 0;
}

// One line from the position from, as far as the width allows.
Text::Line Text::measure_marks(Font* f, int32_t from, TextAlign& line_align) {
    const auto* const t = reinterpret_cast<const uint8_t*>(text.get());
    int32_t at = from, line_width = in_list ? style->indent : 0;
    int32_t division = -1, width_there = 0;                 // where the line can end
    int32_t tallest = 0;
    Font* tallest_font = nullptr;
    while (t[at]) {
        if (t[at] == kMark) {
            const uint8_t* const mark = t + at;
            at += 2 + mark[1];
            switch (mark[2]) {
            case MarkFont: f = mark[3] < Style::kFonts && style->fonts[mark[3]] ? style->fonts[mark[3]].get() : style->fonts[0].get(); break;
            case MarkIndented: case MarkBullet:
                if (in_list) break;
                in_list = 1;
                has_bullet = mark[2] == MarkIndented;       // it has none, so nothing is left to draw
                line_width += kListIndent;
                break;
            case MarkAlign: line_align = TextAlign(mark[3]); break;
            case MarkDivision:
                if (const int32_t with_hyphen = drawing().width(*f, uint8_t('-')) + line_width; with_hyphen <= width) {
                    division = int32_t(mark - t) + 3;
                    width_there = with_hyphen;
                }
                break;
            default: break;
            }
            continue;
        }
        if (t[at] >= ' ' && tallest < f->line_height()) {
            tallest = f->line_height();
            tallest_font = f;
        }
        if (t[at] != '\n') {
            if (t[at] == ' ') {
                division = at;
                width_there = line_width;
            }
            if (t[at] == kParagraph) break;
            int32_t w = drawing().width(*f, t[at]);
            if (!w) w = drawing().width(*f, uint8_t(' '));
            if (line_width + w > width) {
                if (division != -1) {
                    at = division;
                    line_width = width_there;
                }
                break;
            }
            line_width += w;
        }
        ++at;
    }
    return {at, line_width, tallest_font};
}

int32_t Text::flow_marks(Context* to) {
    const auto* const t = reinterpret_cast<const uint8_t*>(text.get());
    Font* f = font.get();
    in_list = has_bullet = 0;
    style->fonts[0] = f;
    Point begin{x, y};
    TextAlign line_align = align;
    if (to) {
        begin = drawing().position(*f);
        line_align = TextAlign(f->align());
    }
    Colour now = drawing().colour(*f);
    int32_t line_top = begin.y - first_line, total = 0;
    for (int32_t at = 0;;) {
        const Line line = measure_marks(f, at, line_align);
        Font& tallest = line.tallest ? *line.tallest : *f;
        const int32_t line_height = tallest.line_height();
        // Fonts of different heights stand on one line.
        const int32_t base = line_height - tallest.ascent() + line_top;
        const auto top_for = [&](Font& other) { return tallest.ascent() - other.ascent() + base; };
        int32_t left = begin.x + (line_align == TextAlign::Centre ? (width - line.width) >> 1 : line_align == TextAlign::Right ? width - line.width : 0);
        if (in_list) {
            if (!has_bullet) {
                if (to) ports().draw_bullet(*to, style->bullet_radius + left, f->line_height() / 2 + line_top, style->bullet_radius, style->bullet_colour);
                has_bullet = 1;
            }
            left += style->indent;
        }
        int32_t top = top_for(*f);
        bool has_characters = false, has_mark = false;
        const auto draw = [&](uint8_t c) {
            if (!to) return;
            drawing().move_to(*f, left, top);
            drawing().draw(*f, *to, c);
        };
        for (; at < line.end; ++at) {
            const uint8_t c = t[at];
            if (c != kMark) {
                has_characters = true;
                const int32_t w = drawing().width(*f, c);
                if (w) draw(c);
                left += w ? w : drawing().width(*f, uint8_t(' '));
                continue;
            }
            const uint8_t* const mark = t + at;
            has_mark = true;
            at += 1 + mark[1];
            if (mark[2] == MarkFont) {
                f = mark[3] < Style::kFonts && style->fonts[mark[3]] ? style->fonts[mark[3]].get() : style->fonts[0].get();
                drawing().set_colour(*f, now);
                top = top_for(*f);
            } else if (mark[2] == MarkColour) {
                now = Colour(mark[3] | mark[4] << 8 | mark[5] << 16);
                drawing().set_colour(*f, now);
            } else if (mark[2] == MarkDivision && at + 1 >= line.end) {
                draw('-');
                left += drawing().width(*f, uint8_t('-'));
            }
        }
        if (!t[at]) break;
        if (!has_mark || has_characters) {                  // a line with marks only takes no room
            line_top += line_height;
            total += line_height;
        }
        if (t[at] <= ' ') {
            if (t[at] == kParagraph) {
                in_list = has_bullet = 0;
                line_align = TextAlign::Left;
            }
            ++at;
        }
        if (t[at] == '\n') ++at;
        if (!t[at]) break;
    }
    return total + f->line_height() * 2;
}

void draw_bullet(Context& to, int32_t x, int32_t y, int32_t radius, Colour colour) {
    const Pixel pixel = drawing().pixel(to, colour);
    const Rect clip = to.clip();
    const auto row = [&](int32_t line, int32_t half) {
        if (line < clip.top || line >= clip.bottom) return;
        Pixel* const pixels = to.pixels().get() + line * to.row_pixels();
        for (int32_t i = std::max(x - half, clip.left); i < std::min(x + half, clip.right); ++i) pixels[i] = pixel;
    };
    for (int32_t i = 0; i < radius; ++i) {
        const int32_t half = truncate(std::sqrt(double(radius * radius - i * i)));
        row(y + i, half);
        row(y - i, half);
    }
}
} // namespace pc2::sim::gui
