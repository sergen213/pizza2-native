# Port status

**The original program still runs.** Its functions are replaced one subsystem at a time by native code in `src/sim`
([decision 0](architecture-decisions.md)).

| | Functions | Code |
|---|---|---|
| Game and engine code in `fastfood2.exe` (below 0x54CB80) | 3,031 | 1,310,251 bytes |
| Rewritten | 10 | 1,040 bytes |
| Of these, compared with the original by running both | 4 | 813 bytes |
| Still original | 3,021 | 1,309,211 bytes |

The counts come from Ghidra's function list. They include small compiler-made functions, and a few functions it missed are absent. The other
1,172 functions are mostly the C and C++ library and clean-up code of the compiler; they are not rewritten but become unnecessary.
`binkw32.dll` (films) also still runs and needs a native replacement.

## Rewritten

| Part | Original functions | Native code | Evidence |
|---|---|---|---|
| Random numbers | 0x4034D0; also the library's `rand` 0x54F0E2 and `srand` 0x54F0D5, not counted above | `src/sim/random` | `Compare.Random`: 121,000 results equal, five seeds, twelve ranges, and the state of a new thread |
| World clock: thread, calendar, reading and writing | 0x4DD300, 0x4DD4F0, 0x4DD590 | `src/sim/clock` | `Compare.ClockOverTwoYears`: the state at 1,080 events over nine played days equal; `Compare.SavedClock`: same bytes, both save versions |
| World clock: small functions | 0x4DD270, 0x4DD4A0, 0x4DD4D0, 0x4DD4E0, 0x4DD650, 0x4DD670 | `src/sim/clock`, `src/port/clock.cpp` | read from the machine code and used by the live game tests; **not** compared one by one |

Not compared: the clock's message once per real minute, which starts automatic saves, and its exact waiting times. The live test
`SpeedScalesTheClockExactly` checks the speed of the running clock.

## Order

Bottom up, so that native code calls native code and fewer crossings remain:

1. Containers and small shared helpers (0x401320 to 0x4018xx), used by almost everything.
2. Calendar users: hourly and daily work (0x4869xx to 0x488Dxx), companies (0x4DD6B0 to 0x4E4Exx).
3. Pizzas, recipes, ingredients, staff, guests, buildings.
4. Path finding and movement (0x5078D0 to 0x509Cxx, 0x533B90 to 0x5341C0).
5. Computer players (0x4F7xxx).
6. Saved games as a whole.
7. User interface, drawing, input, sound, films; then the Win32 layer can go.

The areas after step 1 are estimates from callers and names, to be checked when each step begins.
