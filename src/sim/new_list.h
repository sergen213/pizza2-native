#pragma once
#include "sim/host.h"
#include "sim/list.h"

namespace pc2::sim {
// Lists of their own in game memory, as the original makes them for results and for work.
inline List* new_list() {
    List* const list = static_cast<List*>(host().allocate(sizeof(List)));
    list->create(0);
    return list;
}
inline void delete_list(List* list) {
    if (!list) return;
    list->destroy();
    host().release(list);
}
class WorkList {
public:
    explicit WorkList(List* list) : list_(list) {}
    ~WorkList() { delete_list(list_); }
    WorkList(const WorkList&) = delete;
    List* operator->() const { return list_; }
    List& operator*() const { return *list_; }
private:
    List* list_;
};
} // namespace pc2::sim
