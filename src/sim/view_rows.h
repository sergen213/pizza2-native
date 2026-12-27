#pragma once
// Rows of pixels in the view of a map, the inner loops of every picture of a town: a colour (565) and a light for every pixel, three bytes.
#include <cstdint>

namespace pc2::sim {
struct __attribute__((packed)) ViewPixel {
    uint16_t colour;
    uint8_t light;
};
static_assert(sizeof(ViewPixel) == 3);

// 4 while a thread draws a view of which only every fourth column is seen, see Map::leave_out_lines(). The others may then stay as they are.
inline thread_local int32_t seen_columns = 1;

// Pixels side by side, by the numbers of their colours.
void put_view_pixels(ViewPixel* to, const uint8_t* numbers, int32_t count, const uint16_t* colours, uint8_t light);
// The same, but only the pixels in every step-th column. before: columns in front of the first one, up to the last that counts.
inline void put_seen_view_pixels(ViewPixel* to, const uint8_t* numbers, int32_t count, const uint16_t* colours, uint8_t light, int32_t before, int32_t step) {
    for (int32_t i = -before & (step - 1); i < count; i += step) to[i] = {colours[numbers[i]], light};
}
// What is seen of a row: every step-th pixel (1, 2 or 4), darkened by its light. pattern: what is added to the lights of four pixels in a row.
void darken_view_row(const ViewPixel* from, int32_t step, int32_t count, const int8_t (&pattern)[4], uint16_t* to);
// The same pixels, not mixed.
void split_view_row(const ViewPixel* from, int32_t step, int32_t count, uint16_t* colours, uint8_t* lights);
} // namespace pc2::sim
