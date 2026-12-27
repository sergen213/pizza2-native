#pragma once
#include "sim/object.h"

namespace pc2::sim {
// By the alphabet, for lists on the screen: -1, 0, 1. Large and small letters are the same, and umlauts count as their vowels.
int32_t compare_names(const char* a, const char* b);

struct Archives;
// The game's texts in the user's language: the phrases of language.ldf. Every language has the same phrases under the same numbers.
struct Texts {
    int32_t count;
    Ptr<Ptr<const char>> all;
    Ptr<char> memory;                                   // the file

    void load(Archives&);
    void destroy();
    int32_t index_of(const char* text) const;           // the same pointer; 0: unknown
    void copy_from(const char* first, Ptr<const char>* to, int32_t many) const; // this one and those that follow it
    const char* operator[](int32_t number) const { return all[number].get(); }
};
Texts& texts();                                         // texts()[22]: phrase 22 of the language file. The layouts call it phrase(22)
void set_texts(Texts&);

// Phrases that are a list in the game: names or descriptions by the number of the thing.
struct PhraseList {
    int32_t first, count;
    const char* operator[](int32_t index) const { return texts()[first + index]; }
};
namespace phrases {
constexpr PhraseList kStaffGroups{127, 4}, kAdvertisingStyles{179, 13}, kPeriods{279, 6}, kMedals{448, 3}, kFurnitureStyles{451, 4}, kOvenSizes{455, 3},
    kColours{458, 8},
    kMusic{466, 9}, kGuestGroups{475, 12}, kIngredients{487, 86}, kSalesLimits{573, 4}, kExpenses{577, 7}, kProfessions{584, 4}, kDuties{588, 4},
    kBuildings{592, 36},
    kRestaurantNames{628, 70}, kCompanyNames{698, 42}, kSupplierNames{973, 15}, kRanks{1012, 11}, kLevels{1516, 4}, kEvents{1656, 8}, kFurniture{2288, 66};
// Praise for the first time that something is reached, in four steps
constexpr PhraseList kEmployeesReached{743, 4}, kAttacksReached{747, 4}, kMedalsReached{751, 4}, kRestaurantsReached{755, 4}, kSalesReached{759, 4},
    kDefencesReached{763, 4};
// Jobs for the underworld: the offers, what has to be done, and what follows from success or failure
constexpr PhraseList kOffers{773, 52}, kOfferTasks{825, 36}, kRewards{861, 56}, kPenalties{917, 56};
constexpr PhraseList kGoalNames{1023, 44}, kGoalTexts{1067, 44}, kGoalShortTexts{1111, 44};
constexpr PhraseList kTutorialTitles{1161, 10}, kTutorialTexts{1171, 10};
// The glossary
constexpr PhraseList kRoles{1181, 30}, kPlaces{1212, 13}, kPlaceGroupTexts{1225, 4}, kPlaceTexts{1229, 13}, kHouses{1242, 23}, kHouseTexts{1265, 23},
    kPersons{1288, 30}, kPersonTexts{1318, 30},
    kIconTexts{1348, 168};
} // namespace phrases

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
