// Names for people.
#include "sim/names.h"
#include <algorithm>
#include <cstring>
#include <string>
#include <string_view>
#include "sim/archives.h"
#include "sim/host.h"
#include "sim/original_sort.h"

namespace pc2::sim {
const char* NameTable::first_name(int32_t look) const {
    return look == 0 ? first_male[int32_t(random().below(uint32_t(first_male_count)))].text
        : first_female[int32_t(random().below(uint32_t(first_female_count)))].text;
}
void NameTable::full_name(int32_t look, char* to, const char* space) const {
    std::strcpy(to, first_name(look));
    std::strcat(to, space);
    std::strcat(to, family[int32_t(random().below(uint32_t(family_count)))].text);
}
void NameTable::with_first_name(int32_t look, char* to, const char* title) const {
    const std::string name = std::string(title) + ' ' + first_name(look);
    std::strcpy(to, name.c_str());
}
void NameTable::with_family_name(char* to, const char* title) const {
    const std::string name = std::string(title) + ' ' + family[int32_t(random().below(uint32_t(family_count)))].text;
    std::strcpy(to, name.c_str());
}

void NameTable::add(Ptr<Name>& names, int16_t& count, const char* line) {
    constexpr int kBlock = 64;
    if (count % kBlock == 0) {
        auto* const more = static_cast<Name*>(host().allocate(uint32_t(count + kBlock) * kNameBytes));
        if (names) {
            std::copy_n(names.get(), count, more);
            host().release(names.get());
        }
        names = more;
    }
    char* const to = names[count].text;
    const size_t length = std::min(std::strlen(line), size_t(kNameBytes - 1));
    std::memcpy(to, line, length);
    to[length] = 0;
    ++count;
}
NameTable::Error NameTable::create(Archives& archives, const char* name) {
    OpenFile* const file = archives.open(name);
    vtable = host().vtable(Class::NameTable);
    first_male = first_female = family = nullptr;
    first_male_count = first_female_count = family_count = 0;
    if (!file) return Error::NoFile;
    const Error error = read(archives, *file);
    archives.close(*file);
    return error;
}
NameTable::Error NameTable::read(Archives& archives, OpenFile& file) {
    enum { None, FirstFemale, FirstMale, Family } section = None;
    for (char line[256]; archives.read_line(line, sizeof line, file) != Archives::kNone;) {
        const std::string_view text = line;
        if (text.empty() || text[0] == '\\' || text[0] == '/') continue;
        if (text == "[SURNAME-FEMALE]") section = FirstFemale;          // the file calls first names "surname"
        else if (text == "[SURNAME-MALE]") section = FirstMale;
        else if (text == "[NAME]") section = Family;
        else if (text[0] == '[' || section == None) continue;
        else if (section == FirstFemale) add(first_female, first_female_count, line);
        else if (section == FirstMale) add(first_male, first_male_count, line);
        else add(family, family_count, line);
    }
    if (!first_male || !first_female || !family) return Error::MissingSection;
    original_sort(std::span(family.get(), size_t(family_count)), [](const Name& a, const Name& b) { return std::strcmp(a.text, b.text); });
    return Error::None;
}
void NameTable::destroy() {
    vtable = host().vtable(Class::NameTable);
    for (const auto& names : {first_male, first_female, family}) if (names) host().release(names.get());
}
NameTable* load_names(Archives& archives, const char* file) {
    auto* const names = static_cast<NameTable*>(host().allocate(sizeof(NameTable)));
    names->create(archives, file);
    return names;
}
} // namespace pc2::sim
