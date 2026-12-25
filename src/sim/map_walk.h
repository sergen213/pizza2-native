#pragma once
// The cells of a part of a map, from the back to the front.
#include "sim/map.h"

namespace pc2::sim {
// Lines of cells next to each other. Every second one is moved by half a cell.
struct Map::Walk {
    int32_t column, row, last_column, last_row;     // of the first and the last cell of a line
    int32_t row_is_next;                            // to the next line: a row further, or a column
    void next() { move(row_is_next, 1); }
    void previous() { row_is_next = !row_is_next; move(row_is_next, -1); row_is_next = !row_is_next; }
private:
    void move(bool by_row, int32_t step) {
        if (by_row) { row += step; last_row += step; }
        else { column += step; last_column += step; }
        row_is_next = !row_is_next;
    }
};
template <class Visit> void Map::for_cells(Rect& area, int32_t lines, Visit&& visit) {
    for (Walk w = walk(area); lines > 0; --lines, w.next())
        for (int32_t column = w.column, row = w.row; column <= w.last_column; ++column, --row)
            if (Cell* const c = cell(column, row); c && c->state) visit(*c);
}
} // namespace pc2::sim
