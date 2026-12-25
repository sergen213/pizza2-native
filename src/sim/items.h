#pragma once
#include "sim/list.h"

namespace pc2::sim {
// for (Recipe* r : items<Recipe>(company.recipes())): all entries by position. Entries added during the loop are visited too.
template <class T> class Items {
public:
    struct End {};
    class Iterator {
    public:
        explicit Iterator(const List& l) : list_(&l) {}
        T* operator*() const { return list_->at<T>(position_); }
        Iterator& operator++() { ++position_; return *this; }
        bool operator!=(End) const { return position_ < list_->count; }
    private:
        const List* list_;
        int32_t position_ = 0;
    };
    explicit Items(const List& l) : list_(l) {}
    Iterator begin() const { return Iterator(list_); }
    End end() const { return {}; }
private:
    const List& list_;
};
template <class T> Items<T> items(const List& l) { return Items<T>(l); }
} // namespace pc2::sim
