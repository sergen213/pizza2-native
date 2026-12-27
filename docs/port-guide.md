# How to port a part of the game

Goal and reasons: [architecture decision 0](architecture-decisions.md). What is done: [port-status.md](port-status.md).

## Layers

| Directory | Rule |
|---|---|
| `src/sim` | The game. No addresses of original functions or globals, no `runtime` or `win32` headers. Readable C++ with names that say what a thing means |
| `src/port` | The bridge. The only place with addresses, besides the hooks of `src/game`, which are listed in `game/internal.h`. One file per part: a table `kFunctions` with one row for each function (address, name, first bytes), and `install_<part>()` |
| `tests/port` | `compare_<part>.cpp`: the original decides what is right |

`sim/host.h` offers what every part needs: game memory, locks, random numbers. What only one part needs, such as original functions that are
not ported yet, goes into an abstract ports class of that part, which `src/port` implements (example: `ClockPorts`). When the needed
function becomes native, call it directly and remove it from the ports class.

## Shared objects

Original and native code work on the same objects until everything is ported, so objects keep the original's layout. A class derives
from `sim::Object` and lists its understood fields as one-line accessors with their offsets, sorted by offset. One header per class, named
after it; every offset appears there once. Lists are `sim::List`.

## Names

- **Fields** say what they do. One that no code of the original reads is `unused_<offset>`, with a comment that says what happens to it (always 0, only
  saved, ...); `padding_<offset>` is only there for alignment. Look for readers and writers in the machine code before you call a field unused.
- **Offsets** stand in headers only. A `.cpp` file uses the accessors. What a saved game holds is a list of fields (`saved()` in `sim/stream.h`,
  `fields_in_file()`), in the order of the file.
- **Numbers** that carry a meaning have a name: texts `text_id::k...` (`sim/text_numbers.h`), motions of people `motion::k...` (`sim/motions.h`), signs above
  their heads `Sign`, what they say `sentence::k...`, what the adviser says `statement::k...`, views `Game::View`. The elements of a window are a local `enum`.
  Coordinates, colours, tables whose columns have names, and the weights of a rule that stands in one line stay as they are.
- **Letters**: `g` is the game, `w` the window, `p` the person and `r` the restaurant that a function is about, `s` the state of a page. Other names of one
  letter only in short functions and formulas.
- **Lines** have at most 160 characters, and one with a block of several statements is broken. A function that decides something has at most 80 lines.
- **Ghidra** knows the functions of the original by the same names: `.local/ghidra/names-ours.txt` (address, name, native file).

## Steps

1. Choose functions that belong together, callees first. `.local/ghidra/index.txt` and `decomp.c` give an overview; the
   **machine code decides** (`objdump -d -M intel --start-address=... --stop-address=...`). The pseudocode hides signed or unsigned compares,
   x87 precision, stack clean-up and the order of calls.
2. Look for existing hooks on the same addresses (`rg 0x4dd3 src`). What belongs to the speed of the game
   uses `game::game_time_ns()` and `game::wait_game_time()`; the tests make the original do the same (`tests/original/timing.cpp`).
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

## Windows

Every kind of window has one function that is told what happens in it: `(window, id of the element, note, value)`.

- **Write** it in `src/sim/view_<topic>.cpp` as `void on_<window>_event(gui::Window&, int32_t id, gui::Note, uint32_t value)` and declare it in
  `sim/window_events.h`. Give the ids that it uses a name in a local `enum`. What the value means depends on the note.
- **Install** it with one line in the table of `src/port/views.cpp`, or of your own `src/port/<part>.cpp`:
  `events<on_message_event>(Window::Message, "events of a message", {first 5 bytes})`. It takes the original's address, so every window gets it,
  and hooks on that address keep working.
- **Speak** to elements with the named functions of `gui::Window` (`set_text`, `press`, `set_value`, `hide_now`, ...). Texts are
  `texts()[text_id::k...]`; the number is that of the phrase in the language file, the same as `phrase(number)` in the layouts.
- **Dialogs and pages** are in `sim/game_windows.h`: `show_message`, `ask`, `show_help`, `choose_from_list`, `ask_for_text`, `close_dialog`,
  `change_view`. The answer comes to the owner's function as `Note::Answer` with the id that the caller chose; name it in `enum Answer`.
  Questions about the game that several windows ask are in `sim/game_queries.h`.
- **Open** a window with `window_ports().open(Window::..., number)`, fill it, then `menu().show(number)`. `fill_page(kind, window)` in
  `sim/view_fill.cpp` calls the function that fills a page, `mark_tab(view, tabs)` the one that presses the tab of the shown page.
- **Test** with `tests/port/views.h`. `same_events()` opens the window in both copies and sends it every note for every element, with the values that
  the element can send; add the answers it understands. After every event the state of the window, the game's windows and the sounds are written down, so
  a failure names the first event that did something else. `same()` runs any other script, such as filling a page in different states of the game.

```cpp
TEST_F(ViewCompare, Message) {
    start("third-quarter.piz");
    same_events(Window::Message, [] { method(0x482b70, 5, words("Title"), words("Text"), 0); }, {{kHelpWasRead, gui::Note::Answer, 1}});
}
```

The test sends each event to a window that the earlier events have changed. When a handler depends on a state that no event reaches, run it again after
setting that state. Work that belongs to another part and cannot run in a copy (files, other threads, a network) is replaced by a recorder, in both copies.

## Proof

`compare(original, native)` starts two copies of the whole running game from the same state, runs one function in each and compares results and
all memory of the game. Load a save with `load("third-quarter.piz")` for a rich state; others are in `.local/saves-reference`.
Choose inputs from the state itself, for example every company, house or person, and also the odd ones: empty lists, limits, negative
numbers. Functions with random draws need many runs with different seeds. A test must fail when the native function does nothing.

`compare()` does not notice a wrong number of argument bytes; `compare_installed` checks that for all replaced functions. Before a comparison in a running
game, take the locks of the game (`tests/port/installed.h`, `map_objects.h`), or a copy may wait for ever for a lock that another thread held.
Fields that the original never sets are found and ignored with `CompareOptions::unset`, in the same frozen copy of the game that is then compared.

Ignoring memory needs a reason in the test. Functions that post to other threads or call the system may need a recorder
(`Compare::replace`). A function counts as **proven** only if such a test ran it. "Read from the machine code" is a
different, weaker state and is reported as such.

```sh
cmake -G Ninja -S . -B build/port -DCMAKE_BUILD_TYPE=RelWithDebInfo -DPC2_BUILD_LAUNCHER=OFF -DPC2_WERROR=ON
cmake --build build/port -j3 --target compare_<part>
PC2_GAME_DIR=/path/to/installed/game build/port/tests/port/compare_<part> --gtest_filter=...   # one test per process
```

After work that must not change the game, such as new names, `tests/game/frozen_play` shows it for whole games: it loads a saved game, plays it for some
hours in one thread with a clock and random numbers that do not depend on the computer, and saves it. Two builds have to write the same bytes.

After installing, `test_live_game` has to pass, one test per process as well (`ctest -R LiveGame`).
