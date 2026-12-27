// The phrases of the game in the user's language.
#include <algorithm>
#include <vector>
#include "port/port.h"
#include "port/texts.h"
#include "runtime/guest.h"
#include "sim/archives.h"
#include "sim/texts.h"

namespace pc2::port {
using namespace guest;
namespace {
constexpr addr kTexts = 0x580ad0, kArchives = 0x57c5d8, kAtExit = 0x54de25, kFreeTexts = 0x514580, kPublishPhrases = 0x5146d0;

// Original code finds every phrase through a global pointer of its own. Which pointer belongs to which phrase is written nowhere but in the
// instructions of the function that sets them: load the table, load a phrase from it, store it. They are read here instead of
// listing 2,361 addresses that mean nothing and are needed only as long as original code runs.
std::vector<addr> phrase_pointers() {
    enum : uint8_t { kLoad = 0x8b, kLoadAbsolute = 0xa1, kStore = 0x89, kStoreAbsolute = 0xa3, kEnd = 0x5d };
    constexpr addr kFirstPhrase = kPublishPhrases + 8;      // behind the first load of the table
    std::vector<addr> pointers;
    for (const uint8_t* at = ptr<uint8_t>(kFirstPhrase); *at != kEnd;) {
        const auto number = [&](uint32_t offset) { uint32_t v; std::memcpy(&v, at + offset, sizeof v); return v; };
        const uint8_t size_of_offset = at[1] >> 6;          // none, a byte or four
        const uint32_t phrase = (size_of_offset == 0 ? 0 : size_of_offset == 1 ? at[2] : number(2)) / sizeof(addr);
        at += size_of_offset == 0 ? 2 : size_of_offset == 1 ? 3 : 6;
        const bool from_eax = *at == kStoreAbsolute;
        if (pointers.size() <= phrase) pointers.resize(phrase + 1);
        pointers[phrase] = number(from_eax ? 1 : 2);
        at += from_eax ? 5 : 6;
        if (*at == kLoadAbsolute) at += 5;
        else if (*at == kLoad) at += 6;
    }
    return pointers;
}
void publish_phrases() {
    static const std::vector<addr> pointers = phrase_pointers();
    for (size_t i = 0; i < pointers.size(); ++i) ref<sim::Ptr<const char>>(pointers[i]) = sim::texts().all[ptrdiff_t(i)];
}
void publish_lists() {
    using namespace sim::phrases;
    static constexpr struct { addr to; sim::PhraseList list; } kLists[] = {
        {0x583900, kStaffGroups}, {0x583504, kAdvertisingStyles}, {0x582fc0, kPeriods}, {0x583538, kMedals}, {0x58319c, kFurnitureStyles},
        {0x583190, kOvenSizes},
        {0x583058, kColours}, {0x58374c, kMusic}, {0x5834d4, kGuestGroups}, {0x583544, kIngredients}, {0x583298, kSalesLimits}, {0x5832b8, kExpenses},
        {0x5832a8, kProfessions}, {0x5832d4, kDuties}, {0x5840d4, kBuildings}, {0x583078, kRestaurantNames}, {0x583bb0, kCompanyNames},
        {0x58325c, kSupplierNames},
        {0x5840a8, kRanks}, {0x583878, kLevels}, {0x582fd8, kEvents}, {0x583770, kFurniture}, {0x583048, kEmployeesReached}, {0x583038, kAttacksReached},
        {0x583008, kMedalsReached}, {0x582ff8, kRestaurantsReached}, {0x583028, kSalesReached}, {0x583018, kDefencesReached}, {0x583c58, kOffers},
        {0x583d28, kOfferTasks}, {0x583e14, kRewards}, {0x583ef4, kPenalties}, {0x58369c, kGoalNames}, {0x5831ac, kGoalTexts}, {0x583384, kGoalShortTexts},
        {0x58335c, kTutorialTitles}, {0x5834ac, kTutorialTexts}, {0x5832e4, kRoles}, {0x583fd4, kPlaces}, {0x584008, kPlaceGroupTexts}, {0x584018, kPlaceTexts},
        {0x58404c, kHouses}, {0x583db8, kHouseTexts}, {0x583434, kPersons}, {0x583888, kPersonTexts}, {0x583910, kIconTexts},
    };
    for (const auto& l : kLists) std::copy_n(sim::texts().all.get() + l.list.first, l.list.count, ptr<sim::Ptr<const char>>(l.to));
}
constexpr Replacement kFunctions[] = {
    {0x5145a0,        "load texts",               {0x8b, 0x0d, 0xd8, 0xc5, 0x57}, [](Call&) { load_texts(); }, 0, true},
    {kFreeTexts,      "free texts",               {0xa1, 0xd8, 0x0a, 0x58, 0x00}, [](Call& c) { sim::texts().destroy(); c.r.eax = 0; }, 0, true},
    {kPublishPhrases, "publish phrases",          {0x55, 0x8b, 0xec, 0xa1, 0xd4}, [](Call&) { publish_phrases(); }, 0, true},
    {0x51e650,        "publish lists of phrases", {0xa1, 0xe4, 0x2e, 0x58, 0x00}, [](Call&) { publish_lists(); }, 0, true},
};
} // namespace

void load_texts() {
    sim::texts().load(ref<sim::Archives>(ref<addr>(kArchives)));
    if (has_program()) publish_phrases();
    publish_lists();
    call(kAtExit, {kFreeTexts});
}
std::span<const Replacement> text_functions() { return kFunctions; }
void connect_texts() { sim::set_texts(ref<sim::Texts>(kTexts)); }
void install_texts() { install(kFunctions); }
} // namespace pc2::port
