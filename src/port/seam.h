#pragma once
#include <initializer_list>
#include "runtime/guest.h"
#include "runtime/internal.h"

namespace pc2::port {
// A native function that other parts of the program may hook at its number: the high-resolution pictures (src/mirror), the wide view, the
// input (src/game). Native code calls it through one of these: directly as long as nobody has a hook there, otherwise by the number, so that the
// hook sees it.
class Seam {
public:
    explicit Seam(guest::addr function) : function_(function) {}
    void connect() { own_ = guest::entry_of(function_); }       // after the native functions are in place, before anybody hooks them
    bool hooked() const { return guest::entry_of(function_) != own_; }
    uint32_t call(uint32_t self, std::initializer_list<uint32_t> args) const { return guest::thiscall(function_, self, args); }
private:
    guest::addr function_, own_ = 0;
};
} // namespace pc2::port
