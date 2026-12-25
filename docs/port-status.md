# Port status

**The original program still runs.** Its functions are replaced one subsystem at a time by native code in `src/sim`
([decision 0](architecture-decisions.md)).

| | Functions | Code |
|---|---|---|
| Game and engine code in `fastfood2.exe` (below 0x54CB80) | 3,031 | 1,310,251 bytes |
| Rewritten | 1,471 | 752,972 bytes (57 %) |
| Of these, compared with the original by running both | 1,460 | 752,332 bytes |
| Replaced by a library or another design, not rewritten one by one | 162 | 32,872 bytes |
| Still original | 1,398 | 524,407 bytes |

The counts come from Ghidra's function list. They include small compiler-made functions, and a few functions it missed are absent. The other
1,172 functions are mostly the C and C++ library and clean-up code of the compiler; they are not rewritten but become unnecessary.
Films and sound are native: `binkw32.dll` and the original's sound library are no longer used.

## Rewritten

| Part | Original functions | Native code | Evidence |
|---|---|---|---|
| Random numbers | 0x4034D0; also the library's `rand`, not counted above | `src/sim/random` | `RandomCompare`: 121,000 results equal, five seeds, twelve ranges, and the state of a new thread |
| World clock: thread, calendar, reading and writing | 0x4DD300, 0x4DD4F0, 0x4DD590 | `src/sim/clock` | `ClockCompare.ClockOverTwoYears`: the state at 1,080 events over nine played days equal; `ClockCompare.SavedClock`: same bytes, both save versions |
| World clock: small functions | 0x4DD270, 0x4DD4A0, 0x4DD4D0, 0x4DD4E0, 0x4DD650, 0x4DD670 | `src/sim/clock`, `src/port/clock.cpp` | read from the machine code and used by the live game tests; **not** compared one by one |
| List of pointers with ids | 0x4013A0, 0x401440, 0x401480, 0x4014B0, 0x4015B0, 0x4016B0, 0x401790, 0x4017F0, 0x4018C0, 0x401900, 0x401930 | `src/sim/list` | `ListCompare`: about 4,500 random operations on lists of four sizes, same results and same memory. Not installed: too small and too often called; original code keeps using its own |
| Lock | 0x401320, 0x401340 | `src/sim/lock` | used by the list test, not compared alone. Not installed, same reason |
| Windows and panels: which elements they have, where, with which pictures, fonts and texts | 117 functions from 0x40BB00 to 0x476100, listed in `src/port/windows.cpp` | `src/sim/window.h`, `src/sim/windows_*.cpp` | `WindowCompare`: every window built both ways, same memory except for fields that the original demonstrably never sets. Five planted errors were found |
| Maps of the town and the restaurants: cells, node graphs, path finding, rooms, furniture, files; figures, traffic, animations | 154 functions between 0x4E5D60 and 0x4F5CD0, 0x533310 and 0x534E20, 0x54B390 and 0x54B440 | `src/sim/map*`, `animation`, `furniture`, `sprite_library`, `changed_area`, `pointer_list` | `compare_map_*`: about 14,000 pairs of places on seven graphs give the same way; 458 figures walk with the same memory. One function of 36 bytes is only read. Drawing is not ported |
| Recipes, menus' prices, ingredients, employees, buildings, warehouses, cars, a new town, applicants; archives of files, names, texts, callback timers | 228 functions between 0x401970 and 0x4039D0, 0x4D1B30 and 0x4D6CB0, 0x50FC20 and 0x5146A0 | `src/sim/recipe*`, `employee*`, `building*`, `warehouse*`, `city*`, `timers`, `archive*` | `compare_recipes`, `_employees`, `_buildings`, `_city`, `_system`: 22 tests. Creating the timers (0x4039D0) starts a thread and was only run natively |
| Restaurants: books, ratings, staff and their work, orders, guests, stock, furnishing, opening hours, days | 197 functions from 0x476B60 to 0x481FFF | `src/sim/restaurant*` and neighbours | `compare_restaurant`, `compare_restaurant_work` on four saved games; 72 hours of people, orders and movement in the whole game leave the same memory |
| City: buildings, prices, taste, police, authorities, days | 85 functions between 0x4D7090 and 0x4DCE70 | `src/sim/city*` | `compare_city_life`: 24 tests on three saved games, among them ten played days. Six small functions ran only through their callers |
| Computer players: decisions, branches, recipes, crimes, furnishing | 118 functions between 0x4F6E70 and 0x501980 | `src/sim/rivals*` | `compare_rivals`: 30 tests. One function is only read |
| Sound, messages, portraits, films | 107 functions; 162 more of the sound library are replaced by `src/audio`, films by FFmpeg | `src/sim/sound`, `messages`, `portraits`, `film*` | sound output compared sample by sample; the replaced library functions were **not** compared one by one. Not yet heard on a real sound device |
| Window system: windows, buttons, texts, lists, sliders, mouse and keys | 312 functions between 0x51E9D0 and 0x532B60, and 1 only read | `src/sim/gui_*` | `compare_toolkit`, `compare_toolkit_scripts` |
| Drawing: sprites, fonts, surfaces, maps | 134 functions, 16 of them as part of their callers | `src/sim/sprite*`, `font*`, `surface*`, `map_drawing` | `compare_drawing_*`: same pixels |
| Texts of every language, animation files, the start of the sprite library, stored choices of the player, boxes over the game, tabs, small map, clicks into a city, steps of all people and cars, locks, three more windows | 34 functions, listed one by one in the reports of the work; 0x5146D0 alone has 40,832 bytes, 0x4E64C0 14,505 | `src/sim/texts`, `animation_file`, `sprite_library_start`, `preferences`, `boxes*`, `tabs`, `small_map`, `city_click`, `movement`, `lock` | `compare_texts` (six forms of the language file), `compare_animation_files` (328 files, and twelve made ones of versions that the game does not have), `compare_city_screen` (three saved games), `compare_windows` (120 windows, two of them in ten towns) |

The bytes overstate the window layouts: they are 58 % of the rewritten code, but simple. Without them
317,669 of 874,948 bytes (36 %) are rewritten. Still original: what the windows do when they are used
(their handlers), missions, people, companies, the start of the program and its main loops. The 196 placeholder texts of the layouts are read
from the user's program at the import, see [decision 0](architecture-decisions.md).

**Open failures** since the window system and drawing were put together: `SpriteCompare.InnerFunctions`,
`MirrorCompare.SeesEverythingNativeCodeDraws` (11 differences, 8 allowed) and `widescreen.live` (in the campaign's introduction at 1066 pixels a
button does not react). Being repaired on `port/seams`.

Not compared: the clock's message once per real minute, which starts automatic saves, and its exact waiting times. The live test
`SpeedScalesTheClockExactly` checks the speed of the running clock.

`compare_installed` reads from the original how many bytes of arguments each replaced function has to remove, which the other comparisons cannot see.

## Order

1. People, companies, the game object, missions: under way on branches.
2. What the windows do (0x482000 to 0x485FFF, 0x489000 to 0x4D0FFF), about 700 functions.
3. Start of the program, main loops, input, screen.
4. Start without `fastfood2.exe`; then the program loader and the Win32 layer leave the shipped program.
