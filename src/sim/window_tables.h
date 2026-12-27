#pragma once
// The tables of all windows, by Window.
#include "sim/window.h"

namespace pc2::sim::windows {
extern const Layout
    kBranchTabs, kBranchExpansion, kBranchBalance, kBranchFurnishing, kBranchInformation, kBranchDecorator,
    kBranchManager, kBranchStaff, kHireStaff, kBranchMenu, kBranchAdvertising, kBranchScreen,
    kRecipeTabs, kRecipeBook, kCreateRecipe, kAutomaticRecipes, kMenuCard, kContestTask, kCreateContestRecipe,
    kRecipeIngredients, kContestIngredients, kPizzaEditor,
    kOptionTabs, kGraphicOptions, kLoadGame, kSoundOptions, kSaveGame, kGameOptions,
    kHeadquartersTabs, kTownTabs, kHeadquartersExpansion, kSyndicate, kHeadquartersInformation, kHeadquartersGuards,
    kConstructBuilding, kTownBalance, kTownCharacters, kTownInformation, kRentBuilding, kTownAims, kTownAdvertising,
    kTownAdministration, kTownPolice, kAdministrationTabs, kTownScreen,
    kStatisticsTabs, kStatisticsBalance, kStatisticsBranches, kGlossaryBuildings, kGlossaryHouses, kGlossaryIcons,
    kGlossaryPersons, kStatisticsCompanies, kStatisticsStaff, kStatisticsRecipes, kStatisticsScreen,
    kRivalTabs, kRivalAnnoyances, kRivalAttacks, kRivalFurnishing, kRivalInformation, kRivalManager, kRivalStaff,
    kRivalMenu, kRivalContest, kRivalScreen,
    kCivilServant, kMayor, kSelectedRivalBranch, kSelectedCriminal, kSelectedBranch, kSelectedRivalEmployee,
    kSelectedJobSeekingGuard, kSelectedRivalHeadquarters, kSelectedRivalWarehouse, kSelectedRivalGuard,
    kSelectedOwnCriminal, kAssignCriminals, kSelectedPublicBuilding, kHireCriminals, kUnderConstruction,
    kWarehouseStock, kWarehouseInformation, kWarehouseExpansion, kWarehouseDeliveries, kWarehouseSupplier,
    kSelectedFurniture, kSelectedOven, kSelectedEmployee, kPosterAdvertising, kRivalPosterAdvertising, kPoliceStation,
    kStadium, kPests, kSelectedOwnGuard, kSelectedGuest,
    kComputerPlayerStatus, kMissionNotFulfilled, kConfirmEndGame, kRequest, kHelpTopic, kChooseFromList, kMissionText,
    kMissionOffer, kMessage, kChooseTown, kPleaseWait, kPleaseWaitWithProgress,
    kCharacterSelection, kStartOptions, kResultCurves, kResultPoints, kFreeGame, kStartLoadGame, kLoadGameScreen,
    kMissionFailed, kMissionGoals, kHeadquartersScreen, kMissionBriefing, kStartScreen;
} // namespace pc2::sim::windows
