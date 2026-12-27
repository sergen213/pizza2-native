# Port status

**The game runs without the original program** ([how](architecture-decisions.md#the-game-without-fastfood2exe)): `pizza2-native` contains nothing that could
load or run it, and only needs a few pieces of data that the installer reads out of `fastfood2.exe` once ([decision 0](architecture-decisions.md)).

| | Functions | Code |
|---|---|---|
| Game and engine code in `fastfood2.exe` (below 0x54CB80) | 3,031 | 1,310,251 bytes |
| Rewritten | 2,680 | 1,254,804 bytes (96 %) |
| Of these, compared with the original by running both | 2,679 | 1,253,977 bytes |
| Replaced by a library or another design, not rewritten one by one | 280 | 42,878 bytes |
| Not needed: never reached by the native game, or made by the compiler | 71 | 12,569 bytes |

The counts come from Ghidra's function list. They include small compiler-made functions, and a few functions it missed are absent. The other
1,172 functions are mostly the C and C++ library and clean-up code of the compiler; they are not rewritten but become unnecessary.
Films and sound are native: `binkw32.dll` and the original's sound library are no longer used.

**Names.** Every field of the game's objects has one: what it does, or `unused_<offset>` when no code of the original reads it, with a comment that says
what happens to it. Every function of the original has a name in the Ghidra project (4,542 with those of the C library and of the compiler). The names of
the 280 replaced and 71 unneeded functions, and of helpers that have no native function of their own, come from reading the machine code; no test
confirms them.

## Rewritten

| Part | Original functions | Native code | Evidence |
|---|---|---|---|
| Random numbers | 0x4034D0; also the library's `rand`, not counted above | `src/sim/random` | `RandomCompare`: 121,000 results equal, five seeds, twelve ranges, and the state of a new thread |
| World clock: thread, calendar, reading and writing | 0x4DD300, 0x4DD4F0, 0x4DD590 | `src/sim/clock` | `ClockCompare.ClockOverTwoYears`: the state at 1,080 events over nine played days equal; `ClockCompare.SavedClock`: same bytes, both save versions |
| World clock: small functions | 0x4DD270, 0x4DD4A0, 0x4DD4D0, 0x4DD4E0, 0x4DD650, 0x4DD670 | `src/sim/clock`, `src/port/clock.cpp` | `ClockCompare.LifeOfAClock`: same memory after each of them; the thread itself is replaced by a recorder |
| List of pointers with ids | 0x4013A0, 0x401440, 0x401480, 0x4014B0, 0x4015B0, 0x4016B0, 0x401790, 0x4017F0, 0x4018C0, 0x401900, 0x401930 | `src/sim/list` | `ListCompare`: about 4,500 random operations on lists of four sizes, same results and same memory. Not installed: too small and too often called; original code keeps using its own |
| Lock | 0x401320, 0x401340 | `src/sim/lock` | `SystemCompare.EnterAndLeaveLocks`: same memory after every step. Not installed, same reason |
| Windows and panels: which elements they have, where, with which pictures, fonts and texts | 117 functions from 0x40BB00 to 0x476100, listed in `src/port/windows.cpp` | `src/sim/window.h`, `src/sim/windows_*.cpp` | `WindowCompare`: every window built both ways, same memory except for fields that the original demonstrably never sets. Five planted errors were found |
| Maps of the town and the restaurants: cells, node graphs, path finding, rooms, furniture, files; figures, traffic, animations | 154 functions between 0x4E5D60 and 0x4F5CD0, 0x533310 and 0x534E20, 0x54B390 and 0x54B440 | `src/sim/map*`, `animation`, `furniture`, `sprite_library`, `changed_area`, `pointer_list` | `compare_map_*`: about 14,000 pairs of places on seven graphs give the same way; 458 figures walk with the same memory. One function of 36 bytes is only read. Drawing is not ported |
| Recipes, menus' prices, ingredients, employees, buildings, warehouses, cars, a new town, applicants; archives of files, names, texts, callback timers | 228 functions between 0x401970 and 0x4039D0, 0x4D1B30 and 0x4D6CB0, 0x50FC20 and 0x5146A0 | `src/sim/recipe*`, `employee*`, `building*`, `warehouse*`, `city*`, `timers`, `archive*` | `compare_recipes`, `_employees`, `_buildings`, `_city`, `_system`: 22 tests. Creating the timers (0x4039D0) starts a thread and was only run natively |
| Restaurants: books, ratings, staff and their work, orders, guests, stock, furnishing, opening hours, days | 197 functions from 0x476B60 to 0x481FFF | `src/sim/restaurant*` and neighbours | `compare_restaurant`, `compare_restaurant_work` on four saved games; 72 hours of people, orders and movement in the whole game leave the same memory |
| City: buildings, prices, taste, police, authorities, days | 85 functions between 0x4D7090 and 0x4DCE70 | `src/sim/city*` | `compare_city_life`: 24 tests on three saved games, among them ten played days. Six small functions ran only through their callers |
| Computer players: decisions, branches, recipes, crimes, furnishing | 118 functions between 0x4F6E70 and 0x501980 | `src/sim/rivals*` | `compare_rivals`: 30 tests. One function is only read |
| Sound, messages, portraits, films | 107 functions; 162 more of the sound library are replaced by `src/audio`, films by FFmpeg | `src/sim/sound`, `messages`, `portraits`, `film*` | sound output compared sample by sample; the replaced library functions were **not** compared one by one. Not yet heard on a real sound device |
| Window system: windows, buttons, texts, lists, sliders, mouse and keys | 312 functions between 0x51E9D0 and 0x532B60, and 1 only read | `src/sim/gui_*` | `compare_toolkit`, `compare_toolkit_scripts`; that hooks see its calls: `compare_watched` |
| Drawing: sprites, fonts, surfaces, maps | 134 functions, 16 of them as part of their callers | `src/sim/sprite*`, `font*`, `surface*`, `map_drawing` | `compare_drawing_*`: same pixels |
| Companies, influence, accounts, furniture types; the game object: ends of hours and days, locks, saved games | 182 functions, most of them from 0x4DD6B0 to 0x4E4930 and 0x486590 to 0x488D90 | `src/sim/company*`, `game_*`, `influence`, `account` | `compare_company`: 39 tests, `compare_company_game`: 16 tests. 15 functions ran only through their callers; the game's lock was compared with simulated other threads |
| Campaign goals, creation of people, requests to maps | 33 functions between 0x4D87F0 and 0x504E90 | `src/sim/goals`, `person_creation`, `map_requests`, `city_places` | `compare_goals`: 15 tests; each of the 44 goals both reached and missed (one cannot be missed) |
| Texts of every language, animation files, the start of the sprite library, stored choices of the player, boxes over the game, tabs, small map, clicks into a city, steps of all people and cars, locks, three more windows | 34 functions; 0x5146D0 alone has 40,832 bytes, 0x4E64C0 14,505 | `src/sim/texts`, `animation_file`, `sprite_library_start`, `program`, `boxes*`, `tabs`, `small_map`, `city_click`, `movement`, `lock` | `compare_texts` (six forms of the language file), `compare_animation_files` (328 files, and twelve made ones of versions that the game does not have), `compare_city_screen` (three saved games), `compare_tabs`, `compare_windows` (120 windows, two of them in ten towns) |
| Missions and medals | 45 functions between 0x5019D0 and 0x504430 | `src/sim/missions*`, `medal` | `compare_missions`: 21 tests; all 36 missions, every reward and punishment |
| Start of the program, settings, main menu, loading window, a game from its creation to its end, events of the game, small map, screen, messages of the window | 0x403D90 to 0x406D70, 0x481190 to 0x481D90, 0x488E20, 0x523100 to 0x526E80; DirectDraw and the window of Windows are replaced ([how](architecture-decisions.md#start-loops-input-and-pictures)) | `src/sim/program`, `game_start`, `game_events`, `gui_screen`, `screen` | `compare_start`, `compare_screen`. `LoopCompare` runs the program's start, the loop of the main menu and that of a game: same steps in the same order. Only the thread that opens the window (0x4047B0) is read from the machine code and run in every live test |
| Windows, foundation: opening, dialogs, pages, tutorial, questions | functions of the game object from 0x482820 to 0x484A90 and helpers | `src/sim/view_dialogs`, `view_pages`, `view_parts`, `game_queries` | `compare_views`: 11 tests |
| Menu windows: main menu pages, free game, saved games, characters, results, missions, tabs | 92 functions from 0x4C5F00 to 0x4D10FF and four that Ghidra missed | `src/sim/view_menu`, `view_free_game`, `view_game_dialogs`, `view_results`, `view_saved_games`, `view_tabs` | `compare_views_menus`: 17 tests; only guards for impossible states were not reached |
| Windows of restaurants, recipes and the contest | 166 functions from 0x48F800 to 0x4A03FF | `src/sim/view_branch*`, `view_recipe*` | `compare_views_branch`: 23 tests; six functions have a small part that is only read |
| Windows of the town, headquarters, statistics, glossary, options and saved games | 159 functions from 0x4A0400 to 0x4B63FF | `src/sim/view_town*`, `view_headquarters`, `view_statistics*`, `view_glossary`, `view_saves` | `compare_views_town`: 194 tests; 66 functions ran only through their callers |
| Windows of rivals, people, warehouses, furniture and other things that are clicked | 120 functions from 0x4B6400 to 0x4C5EFF | `src/sim/view_rival`, `view_crime`, `view_people`, `view_places`, `view_warehouse`, `view_furniture` | `compare_views_objects`: 39 tests; 33 functions ran only through their callers |
| People: movement, work, guests, crime, fights, saving; players and advertising | most of 0x406E90 to 0x40B8FF and 0x504000 to 0x50FFFF | `src/sim/movement*`, `duties*`, `fights`, `player*` and others | `compare_people`: 27 tests, `compare_players`: 16 tests |

The bytes overstate the window layouts: they are 35 % of the rewritten code, but simple. Without them
817,908 of 873,355 bytes (94 %) are rewritten. Nothing that the running game reaches is
missing. The 196 placeholder texts of the layouts are read
from the user's program at the import, with an archive of pictures and the kinds of furniture, see [decision 0](architecture-decisions.md).

Not compared: the clock's message once per real minute, which starts automatic saves, and its exact waiting times. The live test
`SpeedScalesTheClockExactly` checks the speed of the running clock.

`compare_installed` reads from the original how many bytes of arguments each replaced function has to remove, which the other comparisons cannot see.

## Faults of the original that are repaired

`long_play` found these. The native game had taken them over. "Seen" means that the original itself did it in a test or in a game, "read" that only its machine
code says so.

| Fault | Original | Repaired in | Test |
|---|---|---|---|
| Crash: the town is left after zooming, before it is drawn in its new height | seen, 0x4EDB4A | `show_map` in `map_view.cpp` | `LeavingTheTownBeforeItsNewHeightIsShown` |
| Crash: a restaurant is entered from far above | seen in 2 of 3 runs, 0x4EDB47 | `show_inside` in `map_view.cpp` | `EnteringRestaurantsFromAbove`; it depends on two threads, and failed without the repair in 2 of 4 runs |
| Somebody waits for a car, or a car for somebody, and arrives in the moment in which the way becomes free. Later they go on without a way until they are off the map: crash | seen that both go on, 0x4F1B60; the crash read | `Map::must_wait` | `WhoHasArrivedDoesNotGoOn` |
| The same in a saved game: who was lost when it was saved stays lost | read | `Game::load`, `Person::find_back` | `WhoIsLostInASavedGameFindsBack`: 60 people and 6 cars are back on the map after loading, and all of them have gone on within four hours |
| A hired courier who is arrested is put in jail while he is on his way there, and walks off the map: crash | read, 0x50AA47 | `arrive_at_home` in `visits.cpp` | `WhoIsPutInJailStaysThere` |
| Crash: somebody is dismissed after a visit to a rival's restaurant | read, 0x493110 | `fill_branch_staff` | `DismissingSomebodyAfterAVisitToARival` |
| Crash: the page of an employee is filled again after a click on the small map let go of him | read, 0x4931A7 | `fill_branch_staff` | `AnHourPassesOnThePageOfAnEmployeeWhoIsNotChosenAnyMore` |
| Crash: click on an entrant of an older baking contest, or on one who has just left | read, 0x49CF61 | `view_recipe_ingredients.cpp` | `EntrantsOfAnOlderContest` |
| Crash: click on a tab of a restaurant while one of somebody else is being opened | read, 0x4D0DFD | `on_restaurant_tabs_event`, `on_rival_tabs_event` | `AClickOnTheTabsOfTheRestaurantBefore` |
| Crash: click on the page of a restaurant that was closed while its page is open | read, 0x4BC21F | `on_branch_event` | `ARestaurantThatIsGoneWhileItIsShown` |
| Crash: a game ends while the user is in a restaurant, and its noise is adapted | not compared | `Sound::change_ambience` | the same |
| Crash: the contest page remembers a company from the mission before | not compared | `fill_contest_task` | `EntrantsOfAnOlderContest` |
| Crash: the page of a thug or gangster who works for nobody | seen in the original | `show_criminal` in `view_crime.cpp` | `ACriminalWhoWorksForNobody` |
| Crash: a town has lost its only building of a kind, for example the jail, and somebody comes who lives there | read, 0x50489F | `Person::create`, `Person::move_home`, `arrive_at_home`: a residence instead | `ATownWithoutAJail`, `SomebodyLooksForWorkInATownWithoutAdministration` |
| Crash: a restaurant is given up between the click on it and the change of the view | not compared | `change_to_next_view`: the town is shown | `ARestaurantIsGoneBeforeItIsEntered` |
| Crash: click on the staff statistics of a restaurant that was given up while the page is open | not compared | `on_staff_statistics_event` | `StaffStatisticsOfARestaurantThatIsGone` |
| Crash: an abducted employee leaves the restaurant after his kidnapper was shot, dismissed, or lost his headquarters | read in the code of the port, not run in the original | `Person::leave_restaurant`: he is free and looks for work; `report()` when the gang is gone on arrival | `WhoIsAbductedIsFreeWhenNobodyWaitsForHim` |
| Crash: a poster campaign for a restaurant that was given up while the page was open | not compared | `start_poster`; `Company::advertise` ends those in saved games | `ACampaignForARestaurantThatIsGoneEnds`; the page itself has no test |
| Crash: the contest page shows a company that does not take part | read, 0x57CAB4 is kept from the last contest | `fill_contest_task` | `EntrantsOfAnOlderContest` |
| Never given back: served pizzas, litter that was swept up, empty boxes; about 12 kB on every day of the game | seen, by counting blocks | `Host::release_forgotten`; it does nothing where the original runs beside, so that the comparisons see the same memory | `UsedUp.PizzasAndLitter`, `UsedUp.Boxes` |
| Crash: click on an empty line of the recipe statistics | read, 0x4B4E6F | `on_recipe_statistics_event` | `AClickOnARecipeThatIsNotShown` |
| Crash: the balance of a restaurant that is gone | read, 0x4AA7D2 | `show_branches` in `view_statistics.cpp` | `TheBalanceOfARestaurantThatIsGone` |
| Crash: a computer player stops the advertising of a restaurant while the user has not looked at any, and a flyer boy is in the town | read, 0x4D55D1 | `Company::stop_advertising` | `ARivalStopsAdvertisingWhileNoRestaurantIsShown` |
| Crash: a campaign for a restaurant that is given up is rated | read, 0x50F9D5 | `AdCampaign::rating_for` | `AdvertisingForARestaurantThatIsGivenUp` |
| Crash: an errand boy looks for a guest, and no way leads to one of the houses | read, 0x4ED514 | `nearest_caller` in `duties.cpp` | `NoWayLeadsToTheHousesWithATelephone` |
| Other memory is read: the score of a company with more than 27 recipes | read, 0x4DFC07 | `rate_recipes` in `company_score.cpp` | `TheScoreOfManyRecipesReadsNoOtherMemory` |
| Other memory is read: the cell under a point above or below the map | read, 0x4ED66A | `Map::cell_at` | `FindingACellReadsNoOtherMemory` |
| Freed memory is read: the page of houses to rent remembers one of an earlier game | not compared | `fill_rent_building` | `AHouseToRentInAnEarlierGame` |
| Freed memory is read: the ways of a room are built again while somebody looks for a way | not compared | `Map::build_footpaths` | `TheWaysOfAChangedRoomStayReadable` |
| Freed memory is read: a computer player changes the small map while the main loop goes through its elements | not compared | `delete_element` | `ARemovedElementStaysReadable` |
| A change of an animation is lost when two threads change the table at the same time | read | `animation.cpp` | `NoChangeOfAFigureIsLost` |
| Crash: the user clicks something on a page whose restaurant, warehouse, headquarters or employee is already gone, and the message about it still waits. 1,177 of 11,451 such clicks | seen in the port with the check left out; the pages equal the original's, but this was not run in it | one check where messages are delivered: `is_too_late` in `page_subjects.cpp`. The click is dropped. All the others would change nothing either | `PagesOfTheGone.DoNotCrash` |
| Crash: a page is opened after what it is about is gone | the same | `has_subject`, asked by `fill_page` and `change_to_next_view` | the same |
| Wrong target: "yes" to a question is for whatever is there when it is answered. Dismissing, training, bribing: when somebody leaves the list, the one who moves into his line. Giving up a restaurant or selling its furniture: the next restaurant, when the first one has just closed. Building: the site of a competitor who was faster | run in the original for dismissing, giving up and building: `ViewCompare.AnswersThatComeTooLate`; the others use the same code | the question remembers what it was asked about: `question_was_asked` and `is_too_late` in `page_subjects.cpp`. "Yes" does nothing when that is gone, and follows an employee whose line has moved | `WindowsOfAGame.AnswersAreForWhatWasMeant` |
| Crash or freed memory: the page about hiring shows somebody who is too old or found other work | the same | `forget_applicant`, called where he is deleted | the same |
| Crash: pages stay open after the last restaurant, recipe, employee or letter that they list is gone | the same | in the pages of staff, statistics, posters, recipes and letters | the same |

What was looked at because it waits for something, or follows something, that can disappear:

| Who | What can disappear | Result |
|---|---|---|
| People and cars before a cell that is taken | the car or the person on it | they remember the number of the cell, not who is there; `must_wait` repaired for both |
| Cars before a cell that another one has claimed | the claim | after 200 attempts a car takes it over, as in the original |
| Cars themselves | sold or removed | does not happen in a game; they are only put elsewhere, or all removed with the game |
| People who are put elsewhere while they have a way | their way | only the jail; repaired |
| People on their way to a building that is closed or torn down | the building | the building and its door stay; `replace_in_plans` and `send_visitors_away` give them another one |
| Waiters, cooks and errand boys with a guest | the guest | guests in a restaurant are never deleted; errand boys ask whether he is there |
| An employee who is abducted | his kidnapper, or the headquarters of the gang | repaired |
| Every window, in every way it can be opened | what it shows: restaurants, warehouses, headquarters, people, employees, applicants, furniture, recipes, posters, letters, the contest, competitors | `test_pages_of_the_gone` tries them all; repaired |
| Everybody, when a game is loaded | everything | all are created anew from the file; who was lost is brought back |

Not certain: `count_guests_near` takes the lock of the figures. A single crash was seen there and never again in over 40 attempts. That another thread changed the
figures at that moment is read from the code only, and no test fails without the lock.

## What is left

Nothing that the game needs. `scripts/remaining-calls.py` finds 323 old addresses that native code still uses as names: each leads to a native
function. Many of them are watched by `src/game` and `src/mirror`, and those have to stay callable by number.

Not shown yet:

1. A long game played by hand, on a real sound device.
2. The game in other languages than English, with the texts of a real installation.
3. Whether every report of the thread checker is harmless: only a part of them was looked at.
