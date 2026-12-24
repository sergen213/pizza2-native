# Port status

**The original program still runs.** Its functions are replaced one subsystem at a time by native code in `src/sim`
([decision 0](architecture-decisions.md)).

| | Functions | Code |
|---|---|---|
| Game and engine code in `fastfood2.exe` (below 0x54CB80) | 3,031 | 1,310,251 bytes |
| Rewritten | 719 | 556,997 bytes (43 %) |
| Of these, compared with the original by running both | 709 | 556,574 bytes |
| Not rewritten | 2,312 | 753,254 bytes |

The counts come from Ghidra's function list. They include small compiler-made functions, and a few functions it missed are absent. The other
1,172 functions are mostly the C and C++ library and clean-up code of the compiler; they are not rewritten but become unnecessary.
`binkw32.dll` (films) also still runs and needs a native replacement.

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

The bytes overstate the windows: they are a third of the code, but simple. The rules of the game are most of the remaining functions.
What the windows do when they are used (their handlers) and the window system itself are still original code, and so are the 194
placeholder texts of the layouts, which are read from the user's program.

Not compared: the clock's message once per real minute, which starts automatic saves, and its exact waiting times. The live test
`SpeedScalesTheClockExactly` checks the speed of the running clock.

`compare_installed` reads from the original how many bytes of arguments each replaced function has to remove, which the other comparisons cannot see.

## Order

Bottom up, so that native code calls native code and fewer crossings remain:

1. Small shared helpers (0x401000 to 0x403FFF), used by almost everything.
2. Calendar users: hourly and daily work (0x4869xx to 0x488Dxx), companies (0x4DD6B0 to 0x4E4Exx).
3. Pizzas, recipes, ingredients, staff, guests, buildings.
4. Path finding and movement (0x5078D0 to 0x509Cxx, 0x533B90 to 0x5341C0).
5. Computer players (0x4F7xxx).
6. Saved games as a whole.
7. User interface, drawing, input, sound, films; then the Win32 layer can go.

The areas after step 1 are estimates from callers and names, to be checked when each step begins.
