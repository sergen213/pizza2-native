#pragma once
#include "sim/object.h"

namespace pc2::sim {
// By the alphabet, for lists on the screen: -1, 0, 1. Large and small letters are the same, and umlauts count as their vowels.
int32_t compare_names(const char* a, const char* b);

// The game's texts in the user's language.
struct Texts {
    int32_t count;
    Ptr<Ptr<const char>> all;
    Ptr<char> memory;

    int32_t index_of(const char* text) const;           // the same pointer; 0: unknown
    void copy_from(const char* first, Ptr<const char>* to, int32_t many) const; // this one and those that follow it
    const char* operator[](int32_t number) const { return all[number].get(); }
};
Texts& texts();                                         // texts()[22]: phrase 22 of the language file. The layouts call it phrase(22)
void set_texts(Texts&);

// An entry of a list on the screen, with two more texts.
struct ListEntry {
    uint32_t vtable;
    char text[64];
    Ptr<char> second, third;                            // of its own
    uint32_t value;
    uint32_t place;                                     // in a sorted list
    uint32_t extra;                                     // colour of the line

    void create(const char* text, uint32_t value, uint32_t extra);
    void destroy();
    static void set(Ptr<char>& which, const char* text);
};
static_assert(sizeof(ListEntry) == 0x58);
} // namespace pc2::sim
