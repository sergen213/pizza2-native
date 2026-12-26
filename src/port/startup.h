#pragma once
#include <span>
#include <string>
#include "port/replacement.h"

namespace pc2::port {
bool begin(std::string& error);                             // first; then install_host() and install()
bool start(uint32_t stack_bytes, std::string& error);       // last
void install_library();                                     // library.cpp

// The original's tables and first values. The tests compare them with the program.
struct ClassTable { guest::addr table, deletes; };
struct Import { guest::addr slot; const char *library, *name; };
struct StartValue { guest::addr variable; uint32_t value; };
std::span<const Replacement> deleting_functions();
std::span<const ClassTable> class_tables();
std::span<const Import> imports();
std::span<const StartValue> start_values();
std::string format(const char* text, const uint32_t* arguments); // printf with the arguments of 32-bit code
} // namespace pc2::port
