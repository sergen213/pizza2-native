// The texts of the game, by number, and lists of texts.
#include "sim/texts.h"
#include <algorithm>
#include <cstring>
#include "sim/archive_file.h"
#include "sim/host.h"

namespace pc2::sim {
namespace {
int32_t order_of(char c) {
    switch (uint8_t(c)) {                               // Windows-1252
    case 0xc4: case 0xe4: return 'a';
    case 0xd6: case 0xf6: return 'o';
    case 0xdc: case 0xfc: return 'u';
    default: return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;     // other foreign letters are negative: before all others
    }
}
} // namespace
int32_t compare_names(const char* a, const char* b) {
    for (; *a; ++a, ++b) if (const int32_t x = order_of(*a), y = order_of(*b); x != y) return x < y ? -1 : 1;
    return *b ? -1 : 0;
}
namespace { Texts* g_texts; }
void set_texts(Texts& t) { g_texts = &t; }
Texts& texts() { return *g_texts; }

void Texts::load(Archives& archives) {
    ArchiveFile file(archives, "language.ldf");         // the number of phrases, then their texts, each with a zero at its end
    memory = static_cast<char*>(host().allocate(file.bytes()));
    file.read(memory.get(), file.bytes());
    std::memcpy(&count, memory.get(), sizeof count);
    all = static_cast<Ptr<const char>*>(host().allocate(uint32_t(count) * sizeof all[0]));
    const char* text = memory.get() + sizeof count;
    for (int32_t i = 0; i < count; ++i, text += std::strlen(text) + 1) all[i] = text;
}
void Texts::destroy() {
    host().release(memory.get());
    host().release(all.get());
}
int32_t Texts::index_of(const char* text) const {
    const auto* const found = std::find(all.get(), all.get() + count, Ptr(text));
    return found == all.get() + count ? 0 : int32_t(found - all.get());
}
void Texts::copy_from(const char* first, Ptr<const char>* to, int32_t many) const { std::copy_n(all.get() + index_of(first), std::max(many, 0), to); }

void ListEntry::create(const char* new_text, uint32_t new_value, uint32_t new_extra) {
    vtable = host().vtable(Class::ListEntry);
    std::strcpy(text, new_text);
    second = third = nullptr;
    value = new_value;
    extra = new_extra;
}
void ListEntry::destroy() {
    vtable = host().vtable(Class::ListEntry);
    for (const auto& t : {second, third}) if (t) host().release(t.get());
}
void ListEntry::set(Ptr<char>& which, const char* text) {
    if (which) host().release(which.get());
    which = static_cast<char*>(host().allocate(uint32_t(std::strlen(text) + 1)));
    std::strcpy(which.get(), text);
}
} // namespace pc2::sim
