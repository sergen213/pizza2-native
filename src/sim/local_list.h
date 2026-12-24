#pragma once
#include "sim/list.h"

namespace pc2::sim {
// A list that lives as long as a function. Its entries are game memory all the same: the order of allocations stays the original's.
struct LocalList : List {
    LocalList() { create(0); }
    ~LocalList() { destroy(); }
    LocalList(const LocalList&) = delete;
};
} // namespace pc2::sim
