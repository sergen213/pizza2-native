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
        Arguments arguments{mark + 1};
        const char name = capital(mark[0]);
        if (!*in) --in;                                     // a mark that is not closed ends the text
        if (head) {
            if (name == 'D') {
                const int32_t number = arguments.next_number();
                arguments.skip_separators();
                (&style->fonts[0])[number] = menu().load_font(arguments.at);
            } else if (name == 'H') {
                while (*arguments.at > ' ') ++arguments.at;
                if (const int32_t indent = arguments.next_number(); indent != kNone) style->indent = indent;
                if (const int32_t radius = arguments.next_number(); radius != kNone) style->bullet_radius = std::min(radius, 20);
                if (const int32_t colour_of_bullet = arguments.next_number(); colour_of_bullet != kNone) style->bullet_colour = Colour(colour_of_bullet);
            } else if (name == 'T') head = false;
            continue;
        }
        switch (name) {
        case '-': put({kMark, 1, MarkDivision}); break;
        case 'A': {
            put({kMark, 2, MarkAlign});
            const char where = arguments.next_letter();
            if (where == 'C') put({int32_t(Font::Align::Middle)});
            else if (where == 'L') put({int32_t(Font::Align::Left)});
            else if (where == 'R') put({int32_t(Font::Align::Right)});
            break;
        }
        case 'C': {
            const int32_t red = arguments.number(), green = arguments.next_number(), blue = arguments.next_number();
            put({kMark, 4, MarkColour, red, green, blue});
            break;
        }
        case 'E': {
            const bool bullet = arguments.next_letter() == 'D';
            put({kMark, 2, bullet ? MarkBullet : MarkIndented, arguments.next_number()});
            break;
        }
        case 'F': put({kMark, 2, MarkFont, arguments.number()}); break;
        default: break;
        }
    }
    *out = 0;
}

// One line from the position from, as far as the width allows.
Text::Line Text::measure_marks(Font* font_now, int32_t from, Font::Align& line_align) {
    const auto* const letters = reinterpret_cast<const uint8_t*>(text.get());
    int32_t at = from, line_width = in_list ? style->indent : 0;
    int32_t division = -1, width_there = 0;                 // where the line can end
    int32_t tallest = 0;
    Font* tallest_font = nullptr;
    while (letters[at]) {
        if (letters[at] == kMark) {
            const uint8_t* const mark = letters + at;
            at += 2 + mark[1];
            switch (mark[2]) {
            case MarkFont: font_now = mark[3] < Style::kFonts && style->fonts[mark[3]] ? style->fonts[mark[3]].get() : style->fonts[0].get(); break;
            case MarkIndented: case MarkBullet:
                if (in_list) break;
                in_list = 1;
                has_bullet = mark[2] == MarkIndented;       // it has none, so nothing is left to draw
                line_width += kListIndent;
                break;
            case MarkAlign: line_align = Font::Align(mark[3]); break;
            case MarkDivision:
                if (const int32_t with_hyphen = font_now->width_of(uint8_t('-')) + line_width; with_hyphen <= width) {
                    division = int32_t(mark - letters) + 3;
                    width_there = with_hyphen;
                }
                break;
            default: break;
            }
            continue;
        }
        if (letters[at] >= ' ' && tallest < font_now->line_height()) {
            tallest = font_now->line_height();
            tallest_font = font_now;
        }
        if (letters[at] != '\n') {
            if (letters[at] == ' ') {
                division = at;
                width_there = line_width;
            }
            if (letters[at] == kParagraph) break;
            int32_t w = font_now->width_of(letters[at]);
            if (!w) w = font_now->width_of(uint8_t(' '));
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

int32_t Text::flow_marks(Surface* to) {
    const auto* const letters = reinterpret_cast<const uint8_t*>(text.get());
    Font* font_now = font.get();
    in_list = has_bullet = 0;
    style->fonts[0] = font_now;
    Point begin{x, y};
    Font::Align line_align = align;
    if (to) {
        begin = font_now->pen();
        line_align = font_now->align();
    }
    Colour now = font_now->colour();
    int32_t line_top = begin.y - first_line, total = 0;
    for (int32_t at = 0;;) {
        const Line line = measure_marks(font_now, at, line_align);
        Font& tallest = line.tallest ? *line.tallest : *font_now;
        const int32_t line_height = tallest.line_height();
        // Fonts of different heights stand on one line.
        const int32_t base = line_height - tallest.baseline() + line_top;
        const auto top_for = [&](Font& other) { return tallest.baseline() - other.baseline() + base; };
        int32_t left = begin.x + (line_align == Font::Align::Middle ? (width - line.width) >> 1 : line_align == Font::Align::Right ? width - line.width : 0);
        if (in_list) {
            if (!has_bullet) {
                if (to)
                    ports().draw_bullet(*to, style->bullet_radius + left, font_now->line_height() / 2 + line_top, style->bullet_radius, style->bullet_colour);
                has_bullet = 1;
            }
            left += style->indent;
        }
        int32_t top = top_for(*font_now);
        bool has_characters = false, has_mark = false;
        const auto draw = [&](uint8_t c) {
            if (!to) return;
            font_now->set_pen({left, top});
            font_now->draw(*to, char(c));
        };
        for (; at < line.end; ++at) {
            const uint8_t c = letters[at];
            if (c != kMark) {
                has_characters = true;
                const int32_t w = font_now->width_of(c);
                if (w) draw(c);
                left += w ? w : font_now->width_of(uint8_t(' '));
                continue;
            }
            const uint8_t* const mark = letters + at;
            has_mark = true;
            at += 1 + mark[1];
            if (mark[2] == MarkFont) {
                font_now = mark[3] < Style::kFonts && style->fonts[mark[3]] ? style->fonts[mark[3]].get() : style->fonts[0].get();
                font_now->colour() = now;
                top = top_for(*font_now);
            } else if (mark[2] == MarkColour) {
                now = Colour(mark[3] | mark[4] << 8 | mark[5] << 16);
                font_now->colour() = now;
            } else if (mark[2] == MarkDivision && at + 1 >= line.end) {
                draw('-');
                left += font_now->width_of(uint8_t('-'));
            }
        }
        if (!letters[at]) break;
        if (!has_mark || has_characters) {                  // a line with marks only takes no room
            line_top += line_height;
            total += line_height;
        }
        if (letters[at] <= ' ') {
            if (letters[at] == kParagraph) {
                in_list = has_bullet = 0;
                line_align = Font::Align::Left;
            }
            ++at;
        }
        if (letters[at] == '\n') ++at;
        if (!letters[at]) break;
    }
    return total + font_now->line_height() * 2;
}

void draw_bullet(Surface& to, int32_t x, int32_t y, int32_t radius, Colour colour) {
    const Pixel pixel = to_16_bits(colour);
    const Rect clip = to.clip();
    const auto row = [&](int32_t line, int32_t half) {
        if (line < clip.top || line >= clip.bottom) return;
        Pixel* const pixels = to.pixels().get() + line * to.row();
        for (int32_t i = std::max(x - half, clip.left); i < std::min(x + half, clip.right); ++i) pixels[i] = pixel;
    };
    for (int32_t i = 0; i < radius; ++i) {
        const int32_t half = truncate(std::sqrt(double(radius * radius - i * i)));
        row(y + i, half);
        row(y - i, half);
    }
}
} // namespace pc2::sim::gui
