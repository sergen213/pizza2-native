#pragma once
#include <cstdint>
#include "sim/object.h"

namespace pc2::sim {
// The lines of a text file; without line ends.
class TextLines {
public:
    virtual bool next(char* line, uint32_t bytes) = 0;                  // false at the end
protected:
    ~TextLines() = default;
};

// Names for the people of a city.
struct NameTable {
    static constexpr int32_t kNameBytes = 16;
    struct Name { char text[kNameBytes]; };
    enum class Error : int32_t { None = 0, NoFile = 0x2bd, MissingSection = 0x2be };

    uint32_t vtable;
    Ptr<Name> first_male, first_female, family;
    int16_t first_male_count, first_female_count, family_count;

    // nullptr: there is no file. The original reports the errors itself when nobody asks for them.
    Error create(TextLines* file);
    void destroy();
    void full_name(int32_t look, char* to, const char* space) const;    // look 0: a man
    void with_first_name(int32_t look, char* to, const char* title) const;
    void with_family_name(char* to, const char* title) const;
private:
    void add(Ptr<Name>& names, int16_t& count, const char* line);
    const char* first_name(int32_t look) const;
};
static_assert(offsetof(NameTable, first_male_count) == 0x10);
} // namespace pc2::sim
