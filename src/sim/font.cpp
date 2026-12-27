// Letters: measuring texts, breaking lines and drawing.
#include "sim/font.h"
#include <numeric>
#include "sim/archive_file.h"
#include "sim/drawing_ports.h"
#include "sim/host.h"
#include "sim/mixing.h"
#include "sim/surface.h"

namespace pc2::sim {
bool Font::create(Archives& a, const char* file) {
    data()[0] = nullptr;
    ArchiveFile f(a, file);
    if (!f) return false;
    colour() = 0xffffff;
    for (uint8_t* const table : {widths(), heights(), lefts(), tops()}) f.read(table, kLetters);
    f.read(data_bytes(), kLetters * sizeof(int16_t));
    f.read(advances(), kLetters);
    line_height() = f.get<uint16_t>();
    baseline() = f.get<int16_t>();
    const int32_t bytes = std::accumulate(data_bytes(), data_bytes() + kLetters, 0);
    data()[0] = static_cast<uint8_t*>(host().allocate(uint32_t(bytes)));
    f.read(data()[0].get(), uint32_t(bytes));
    for (int32_t i = 1; i < kLetters; ++i) data()[i] = data()[i - 1].get() + data_bytes()[i - 1];
    if (baseline() == 0) baseline() = tops()['I' - kFirst] + heights()['I' - kFirst];
    return true;
}
void Font::destroy() { host().release(data()[0].get()); }
Font* new_font(Archives& archives, const char* file) {
    auto* const f = static_cast<Font*>(host().allocate(Font::kBytes));
    if (f->create(archives, file)) return f;
    host().release(f);
    return nullptr;
}
void delete_font(Font* f) {
    if (!f) return;
    f->destroy();
    host().release(f);
}

void Font::set_place(int32_t new_x, int32_t top, Align how) {
    x() = part_x() = line_x() = new_x;
    y() = part_y() = line_y() = top;
    align() = how;
}

// ---- measuring -------------------------------------------------------------------------------------------------
int32_t Font::first_width() {
    for (int32_t i = 0; i < kLetters; ++i) if (data()[i]) return advances()[i];
    return 0;
}
int32_t Font::width(const char* text) {
    int32_t sum = 0;
    for (; *text; ++text) sum += advance(uint8_t(*text));
    return sum;
}
int32_t Font::width(const char* text, int32_t from, int32_t to) {
    int32_t sum = 0;
    for (; from < to && text[from]; ++from) sum += advance(uint8_t(text[from]));
    return sum;
}
void Font::break_lines(char* text, int32_t most) {
    for (char* c = text; *c; ++c) if (*c == '\n') *c = ' ';
    int32_t line = 0, line_to_space = 0;            // widths
    char* space = nullptr;
    for (char* c = text; *c; ++c) {
        if (*c == ' ') { space = c; line_to_space = line; }
        if (*c == '\r') { line = 0; space = nullptr; continue; }
        const int32_t letter = width_of(uint8_t(*c));
        if (line + letter > most && space) {
            *space = '\n';
            line -= line_to_space + width_of(' ');
            space = nullptr;
        }
        line += letter;
    }
}

// ---- drawing ---------------------------------------------------------------------------------------------------
void Font::draw(Surface& s, const char* text) {
    for (;;) {
        int32_t length = 0;
        while (uint8_t(text[length]) >= kFirst) ++length;
        if (align() != Align::Left) {
            const int32_t whole = width(text, 0, length);
            x() -= align() == Align::Middle ? whole >> 1 : whole;
        }
        part_x() = x();
        part_y() = y();
        for (int32_t i = 0; i < length; ++i) draw(s, text[i]);
        if (!text[length]) return;
        x() = line_x();
        y() = line_y() += line_height();
        text += length + 1;
        if (*text == '\n') ++text;
        if (!*text) return;
    }
}
void Font::draw(Surface& s, char letter) {
    if (letter == '\n' || letter == '\r') {
        x() = 0;
        y() += line_height();
        return;
    }
    const auto code = uint8_t(letter);
    if (has(code)) {
        const int32_t i = code - kFirst;
        drawing_ports().draw_letter(*this, s, data()[i].get(), widths()[i], heights()[i], lefts()[i], tops()[i]);
    }
    x() += advance(code);
}
void Font::draw_pixels(Surface& s, const uint8_t* from, int32_t half_pixels, int32_t height, int32_t left, int32_t top) {
    if (!half_pixels || !height || !s.pixels()) return;
    const int32_t to_x = x() + left, to_y = y() + top, width = half_pixels >> 1;
    const int32_t first = std::max(s.clip_left() - to_x, 0), last = std::min(width, s.clip_right() - to_x);
    const int32_t first_row = std::max(s.clip_top() - to_y, 0), last_row = std::min(height, s.clip_bottom() - to_y);
    if (first >= last) return;
    const uint16_t opaque = to_16_bits(colour()), colour_555 = uint16_t((opaque & 0xffc0) >> 1 | (opaque & 31));
    // Every pixel is a level of coverage, up to 15; 0 begins a run of invisible pixels, whose length follows.
    for (int32_t row = 0; row < last_row; ++row) {
        uint16_t* const to = s.pixels().get() + (to_y + row) * s.row() + to_x;
        for (int32_t column = 0; column < width;) {
            const uint8_t level = *from++;
            if (!level) { column += *from++; continue; }
            if (row >= first_row && column >= first && column < last) to[column] = level == 15 ? opaque : mixed(to[column], colour_555, level);
            ++column;
        }
    }
}
} // namespace pc2::sim
