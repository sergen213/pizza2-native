#pragma once
// Texts, see texts.cpp.
#include <span>
#include "port/replacement.h"

namespace pc2::port {
std::span<const Replacement> text_functions();
void load_texts();                                      // the phrases of the user's language
} // namespace pc2::port
