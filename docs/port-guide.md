# How to port a part of the game

Goal and reasons: [architecture decision 0](architecture-decisions.md). What is done: [port-status.md](port-status.md).

## Layers

| Directory | Rule |
|---|---|
| `src/sim` | The game. No addresses of original functions or globals, no `runtime` or `win32` headers. Readable C++ with names that say what a thing means |
| `src/port` | The bridge. The only place with addresses. One file per part, with `install_<part>()` |
| `tests/port` | `compare_<part>.cpp`: the original decides what is right |

`sim/host.h` offers what every part needs: game memory, locks, random numbers. What only one part needs, such as original functions that are
not ported yet, goes into an abstract ports class of that part, which `src/port` implements (example: `ClockPorts`). When the needed
function becomes native, call it directly and remove it from the ports class.

## Shared objects

Original and native code work on the same objects until everything is ported, so objects keep the original's layout. A class derives
from `sim::Object` and lists its understood fields as one-line accessors with their offsets, sorted by offset. One header per class, named
after it; every offset appears there once, with a meaning or not at all. Lists are `sim::List`.

## Steps

1. Choose functions that belong together, callees first. `.local/ghidra/index.txt` and `decomp.c` give an overview; the
   **machine code decides** (`objdump -d -M intel --start-address=... --stop-address=...`). The pseudocode hides signed or unsigned compares,
   x87 precision, stack clean-up and the order of calls.
2. Look for existing hooks on the same addresses (`rg 0x4dd3 src`). `src/game/timing.cpp` tells callers apart by return address: native code
   uses `game::game_time_ns()` and `game::wait_game_time()` instead.
3. Write the native function so that a reader understands the rule of the game. Not a transcription of the pseudocode: no `iVar1`,
   no `FUN_...`, no goto ladders, no unexplained numbers. Keep behaviour that looks wrong and say so in a comment.
4. Prove it (below). Then install it in `src/port`.

Order of memory allocations, random draws, posts and lock use is part of the behaviour: the comparison sees it.

**Floating point.** The original computes on the x87 with 53-bit precision and stores `float` or `double`. Intermediate values keep
53 bits even in `float` expressions, so compute in `double` and round to `float` only where the original stores one. `__ftol`
truncates towards zero.

Mind the hidden conversion: `f - float(i)` and `f - i` round the integer to `float` first and then the result again. Write `double(f) - i`. The
difference only shows with large numbers, so a test may fail once in several runs. `g++ -fsyntax-only -Wconversion` lists such places.

**Whole numbers.** Sums of money wrap around in the original's 32-bit numbers, so `pc2_sim` is compiled with `-fwrapv`.

**Hot small functions.** A crossing between original and native code costs about 60 ns or more. Do not install tiny functions that original
code calls all the time, such as list access; native code just uses its own version on the same data.

## Proof

`compare(original, native)` starts two copies of the whole running game from the same state, runs one function in each and compares results and
all memory of the game. Load a save with `load("third-quarter.piz")` for a rich state; others are in `.local/saves-reference`.
Choose inputs from the state itself, for example every company, house or person, and also the odd ones: empty lists, limits, negative
numbers. Functions with random draws need many runs with different seeds. A test must fail when the native function does nothing.

`compare()` does not notice a wrong number of argument bytes; `compare_installed` checks that for all replaced functions. Before a comparison in a running
game, take the locks of the game (`tests/port/installed.h`, `map_objects.h`), or a copy may wait for ever for a lock that another thread held.
Fields that the original never sets are found by `unset_fields()`.

Ignoring memory needs a reason in the test. Functions that post to other threads or call the system may need a recorder
(`Compare::replace`). A function counts as **proven** only if such a test ran it. "Read from the machine code" is a
different, weaker state and is reported as such.

```sh
cmake -G Ninja -S . -B build/port -DCMAKE_BUILD_TYPE=RelWithDebInfo -DPC2_BUILD_LAUNCHER=OFF -DPC2_WERROR=ON
cmake --build build/port -j3 --target compare_<part>
PC2_GAME_DIR=/path/to/installed/game build/port/tests/port/compare_<part> --gtest_filter=...   # one test per process
```

After installing, `test_live_game` has to pass, one test per process as well (`ctest -R LiveGame`).
