#pragma once
// Puts the native game code (src/sim) in the place of the original's functions while the rest of the original program still
// runs. Everything here goes away when no original code is left; progress is in docs/port-status.md.
namespace pc2::port {
void install_random();
void install_clock();
inline void install() { install_random(); install_clock(); } // after the program is mapped, before it starts
} // namespace pc2::port
