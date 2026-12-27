#pragma once
#include <cstdint>

// Numbers of phrases in the language file, for texts()[...]. Lists of phrases that belong together are in texts.h; the layouts of windows
// (windows_*.cpp) give the numbers of their labels directly.
namespace pc2::sim::text_id {
enum : int32_t {
    // Lists, dialogs and units
    kDeleteGame = 2, kIngredientCosts = 9, kSupplierPart, kExtra, kBasicPrice, kPause = 15, kSpace, kNumberOfPlayers, kGameTime, kSavedOn,
    kAttention = 22, kNoSavedGames, kChoiceOfCities, kChooseDestination, kChoiceOfRecipes, kChooseRecipe, kNoRecipes, kNoRestaurants,
    kChooseRestaurant, kMessage, kNotEnoughMoney, kHasContractAlready = 34, kNoCriminalsAllowedYet, kNoThugAvailable = 42,
    kManagerNeedsHeadquarters = 46, kNoPostersAllowedYet, kMissionOffer = 49, kSomebodyWasFaster, kNewMission, kMissionFailedText,
    kMissionDoneText, kHours, kHourSign, kOClock = 57, kCelebrityWillVisit = 59, kVisitByCelebrity, kStarTakenAway = 62, kStarAwarded = 64,
    kAllPunksAreBusy = 68, kComplaint = 73, kInspection, kNoGuardIsFree, kNoGuardAtHeadquarters, kNoGuardInRestaurant,
    kEnoughPoliceStations, kGuardsRestaurant, kDollars = 84, kGoTo = 98, kHasHeadquartersAlready,
    // Crimes, medals and the police
    kPoliceNeedsHouse = 100, kAttackHeadquarters = 102, kCauseTrouble = 104, kGraffiti, kRats, kCockroaches, kWoodworms, kStinkBomb,
    kKidnapping, kProtectionMoney, kBomb, kBombHeadquarters, kBombWarehouse, kDestroyEverything, kAttack, kGourmetStar,
    kEventTakesPlace = 121, kStopPoster, kStopAdvertising, kBoycottAdvertising, kBribePoster, kNoMoreStaffInRestaurant,
    kProtectionEnds = 133, kDemandWithdrawn, kRefusesToPay, kProtectionBegins, kPaysProtection, kEmployeeKilled, kMedalAwarded,
    kBestRestaurantOfYear, kCompanyIsBankrupt, kDecoratorHasNoMoney, kAccountOverdrawn, kOneCompanyLess = 147, kBadAdvertising,
    kAdvertisingDoesHarm, kTerminate = 151, kHeadquartersLevel, kMissionFailed, kMissionDone, kPersonWasKidnapped, kThanksForTheMoney = 157,
    kOfficialsAreOnTheirWay, kLevel, kThugLevel, kGangsterLevel, kCampaignWon = 165, kAllGoalsAchieved, kNextStep, kGoToStep, kHireCook,
    kNeedsTwoToppings, kTo = 176, kStartPosters = 195,
    // Advertising
    kCostsPerDay = 205, kCostsOfStopping, kRestaurantAdvertising = 208, kChooseSlogan = 210, kChooseIngredient, kChooseCompetitor,
    // Saved games and options
    kNewSavedGame = 213, kNewSavedGameHint, kInvalidSave = 219, kInvalidSaveHint, kLoadGame = 223, kSaveGame, kReallyLoadGame,
    kReallyReplaceGame, kEnterNameOfGame, kReallyQuit = 230, kSoundSettings,
    // Recipes and menus
    kNamelessPizza = 232, kReallyDeleteRecipe, kRecipeFileExists, kCreateRecipes, kRecipeWasSaved, kRecipeNotSaved = 238, kNoSavedRecipes,
    kOpenRecipe, kRecipeNotOpened, kRecipeWasOpened, kRecipeNameIsTaken, kFirstCut, kEnterName = 248, kRecipeCook, kReallyInventRecipe,
    kRecipeIngredients = 252, kMenu, kChooseRecipeOfMenu, kReallyTakeOffMenu, kAllRecipesOnMenu, kName, kMenuFileExists, kMenuWasSaved,
    kMenuNotSaved, kNoMenu, kChooseMenu, kReallyReplaceMenu, kRecipeIsOnMenu, kNoRecipesAtAll, kRecipeInformation, kReallyRemoveToppings,
    kChooseOtherRecipeName = 269, kMenuIsFull = 271, kPizzaContest, kChangeRecipeName, kAllRestaurants, kRecipes, kChooseRestaurantOfRival,
    // The books and the pages of a restaurant
    kBalance = 278, kChosenPeriod = 285, kChoosePeriod = 288, kQuarter, kTotal, kLoss, kProfit, kAllTogether, kLastQuarter, kSinceOpening,
    kNoData, kGuestsOverTime, kSalesOverTime, kCapacityOverTime, kFixedCostsOverTime, kNoStaff, kQualifications, kAge, kPerformance,
    kSalary, kActive, kStaff, kReallyDismiss, kBranchStatistics, kGlossary, kBenchmarking, kNoSpecialRecipes, kDeleteSpecialRecipe,
    kNoMusic, kDecorator, kChooseMusic, kChooseColour, kChooseOven, kChooseStyle, kRestaurantInformation = 322, kChangeName, kFurnishings,
    kReallyEndLease, kPrice, kStartCampaign, kQuitCampaign, kExpandRestaurant, kManager, kAdvertisingOfRestaurant, kReallyTrain,
    kReallyTreat, kRivalFurnishings = 339, kRivalRestaurant, kRivalManager,
    // What the user clicks in the town
    kEmployee = 342, kRivalMenu, kContest, kNoOfficialIsFree, kOfficialsThankForTip, kRecruitEmployee = 349, kReallyRecruit,
    kPersonWillBeAvailable, kPersonHasNoContract, kRestaurantOfCompetitor, kReallyBribe, kDemand, kStopDemanding, kNothingPaidYet,
    kPaidSoFar, kSince, kReallyLease = 361, kFirstSize, kHeadquarters = 366, kSyndicate, kGuards, kAdministration = 370, kCharacter = 373,
    kCityInformation, kMission, kNobodyLooksForWork, kHireStaff, kReallyBuildHere = 387, kHouseForRent, kWarehouseForRent, kLeaveCity = 392,
    kReallyLeaveCity, kYouHaveNoRestaurants = 396, kChoiceOfSuppliers, kChooseSupplier, kChoiceOfWarehouses, kChooseWarehouse,
    kCityOfficial = 402, kMayor, kBuilding, kCriminalOfOthers, kRestaurant, kStaffOfCompetitor, kGuard, kHeadquartersOfOthers,
    kWarehouseOfCompetitor, kHiredGuard, kCriminal, kChoiceOfCriminals, kJail, kBuildingSite, kStockOfRestaurant, kWarehouse,
    kExpandWarehouse, kSupplier = 420, kKitchen = 422, kPolice = 425, kStadium, kChooseWarehouseOfDeliveries = 430,
    kChooseSupplierOfWarehouse, kNoWarehouseAssigned, kWarehouseOf, kChangeRestaurant,
    // A new game
    kLogo = 437, kInhabitants, kChooseCity = 443, kChooseGoal, kGuardsTitle = 447,
    // Titles and names
    kFirstGuestGroup = 475, kOfficial = 485, kFatMan, kHeadquartersBuilding = 620, kJumpTo = 740, kPleaseChoose, kCharacterImproved,
    // Goals and the tutorial
    kDifficultyBase = 1012, kFreeGameBriefing = 1155, kFreeGameIsWon, kBuildFullHeadquarters, kNoGoals = 1159, kNoTimeLimit,
    kFirstTutorialTitle, kFirstTutorialText = 1171,
    // Titles of persons in the town
    kGangsterName = 1196, kThugName = 1201, kGuardName = 1206, kCelebrityTitle = 1296, kErrandBoyTitle = 1298, kWaiterTitle, kCookTitle,
    kManagerTitle, kJobSeekerTitle, kGuardTitle, kPunkTitle, kCourierTitle, kThugTitle, kGangsterTitle, kPolicemanTitle, kMayorTitle = 1310,
    kFlyerBoyTitle, kSupplierTitle, kCleanerTitle, kExterminatorTitle, kRatTitle, kWoodwormTitle, kCockroachTitle,
    // Ratings and questions
    kHintWithPercent = 1664, kHintWithNameAndPercent, kFurnitureRating, kRestaurantRating, kStaffRating, kMenuRating, kWorkerRating = 1671,
    kAdvertisingRating, kQualityRating, kChanceOfVisit, kRecipeRating, kBeatUpEmployee, kReallyBeatUp, kContestTask = 1679,
    kContestIsOver = 1683, kContestWinner, kVerminText = 1688, kVictimsText, kNoGuardText, kRentWarehouseText, kHireGuardsText,
    kVerminTitle = 1696, kVictimsTitle, kNoGuardTitle, kNoWarehouseTitle, kBuildingIsAttacked, kMaximum, kTutorialIsWaiting = 1704,
    kReallySellFurniture, kSell, kReallySellRestaurant, kCreateNewRecipe = 1709, kDemandTitle, kDemandText, kGraphicSettings = 1715,
    kGameNotSaved, kMenuNotLoaded, kGameSettings,
};
} // namespace pc2::sim::text_id
