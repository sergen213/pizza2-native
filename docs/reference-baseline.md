# Reference baseline

How the original GOG 1.004 game behaves under Wine 11.23 (WoW64 prefix), and how to repeat it. Development reference
only; the port does not use Wine. All pictures, logs and saves are in `.local/` and are not tracked.

Machine: Ryzen 7 5700X3D, GTX 1080 Ti (580.196.11), Linux 7.4.0-2, 2026-12-23. "Measured" and "traced" mean seen in a
run. "Code" means read from the disassembly. There was no Windows run, so an effect of Wine itself cannot be excluded
where nothing else is said.

## 1. Running it

```
scripts/reference/run.sh play menus city --seed 42           # paths in scripts/reference/paths
scripts/reference/run.sh play my.json --out DIR --trace "+timestamp,+pid,+tid,+ddraw"
scripts/reference/run.sh repl --seed 42                      # one JSON step per line, to find coordinates
scripts/reference/compare.py REFERENCE_DIR OTHER_DIR [--diff DIR]
```

* `run.sh` uses `.local/reference-game` (writable copy) and `.local/reference-prefix`, never `~/.wine`. It replaces the
  prefix's links to the home folder with plain folders.
* The session is `scripts/headless.sh` plus a **rootful** Xwayland of 800×600. XTEST input and reading the root window
  work there; under a rootless Xwayland in KWin, XTEST clicks do not reach Wine. Sound goes to a private PipeWire with
  a null sink.
* Each run deletes the game's registry key and `Save` folder first. `PC2_REF_KEEP=1` keeps them.
* `PC2_REF_PREFIX` and `PC2_REF_GAME` select another prefix and copy, for parallel runs. One prefix runs one game.
* `--seed N` starts a copy of the executable with 4 changed bytes: `srand` (0x54F0DA) always gets N. Without it the
  seed is `timeGetTime()`. All pictures below use seed 42.
* `--native COMMAND` drives another program that maps the guest at 0x400000. **Untested.** The native build replays the
  paths through `scripts/path-to-script.py`.

Path format: `{"about": …, "steps": [[verb, arguments…], …]}`, coordinates in client pixels of 800×600, waits in seconds.
Verbs are the `do_*` methods of `pc2ref.py`. `wait_screen`, `wait_game`, `wait_clock` and `clock` read guest memory:

| Address | Meaning |
|---|---|
| 0x56386C / 0x57C5B8 | requested screen / last opened screen: 0x15 menu, 0x16 mission, 0x17 game, 0x18 free game, 0x19 load, 0x1B options, 0x1C character, 0x1D loaded game |
| 0x57DF90 | film window, null when no film plays |
| 0x57C670, +0x2D94 | game object, its "running" byte |
| +0x94 | world clock: +4 year, +0x10 five-minute step 0..11, +0x14 period in ms, +0x18 quarter, +0x19 quarter hour 0..95, +0x1C running |

## 2. Pictures

One folder per path in `.local/captures/reference/`; every folder has a `run.json` with times.

| Path | Pictures |
|---|---|
| `boot` | both start films, loading bar, main menu |
| `menus` | main menu, options, load list, credits, character, mission, free game, second city, quit |
| `city` | the city panels, scrolling, both zoom levels, map, pause, lease question, leased building |
| `restaurant` | branch information, staff, hiring, furniture, a chair placed and turned, menu |
| `pizza` | four recipe panels, ingredient on the pointer and placed, new recipe |
| `statistics` | recipes, staff, branch, balance, glossary (two pages) |
| `system` | settings, save, load, load bar, end question, results |
| `open-restaurant` | working restaurant, city by day at both zoom levels |
| `campaign`, `autosave`, `saves` | London start, automatic saves, one save per stage |
| `native-save-*` | saves of the native build loaded in the original, see `compatibility-matrix.md` |

There is **no question before quitting from the main menu**: the process ends at once. Only "End game" inside a game
asks, then shows the results screen.

Repeatability (measured, seed 42, two runs of six paths): menus are identical to the pixel, credits film included.
In `system` only the load bar differs (at most 0.02 %). `pizza` and `restaurant` differ by at most 0.07 %, mostly clock
digits. In `statistics`, clock digits and an animated glossary picture differ (up to 1.6 %). City pictures differ by
up to 4 % because cars and people move, and 53 % after a right-button scroll, whose distance depends on time.
Use city pictures for a visual comparison, not for a pixel test.

## 3. Start-up, traced

Logs: `trace-startup/game.log`, `trace-relay/exe.log`, `trace-system/exe.log`. For `+relay`, first import
`scripts/reference/relay.reg` into the prefix; the game's own calls have `ret=004xxxxx` or `005xxxxx`.

1. Main thread: class "Pizza Connection 2", registry, chdir to the program folder, mkdir `Save`, `Games`, `Menu`, `Piz`,
   then `resources\update.pak`, `main.pak`, `movie.pak`, the resource `SpriteResource`, `iso.pak`, `language.ldf`.
   It starts the window thread (0x4047B0) and polls with `Sleep(5)`.
2. Window thread: `CreateWindowExA(0x40000, …, 0x90000000, 0, 0, screen size)`, title `'Pizza Connection 2'    Version:1.006`,
   `CoInitialize`, DirectSound, `resources\sound.pak`, DirectDraw, then the message loop.
3. Main thread: the publisher's logo film, one of seven `intro_*_s.bik` chosen by `rand() % 7`, loading bar, menu.

### Registry

Only `HKLM\SOFTWARE\Software2000\Pizza Connection 2`; in Wine and 64-bit Windows this is `Wow6432Node`. The game starts
without the key and creates it.

| Value (REG_BINARY) | Size | Content |
|---|---|---|
| `Options` | 356 | copy of 0x57B8A8; first dword is the version 1006. +0x10 company name, +0x50 player name, +0x11C city code, +0x120 population, +0x148 autosave minutes, +0x150 number of autosaves |
| `Sound` | 16 | copy of 0x575090; 1, 10000, 5000, 5000 with default settings |
| `<city>.hi` | 204 | high scores of a city (`ber.hi`, `lon.hi`), three entries of 68 bytes; written when a city is first shown |

`Options` and `Sound` are written when a set-up or settings page is left (traced) and at exit (code).

### COM, DirectSound

One class: CLSID `{47D4D946-62E8-11CF-93BC-444553540000}`, IID_IDirectSound `{279AFA83-4981-11CE-A521-0020AF0BE560}`.
No DirectMusic, DirectShow, DirectInput or DirectPlay.

| Buffer | dwFlags | Format |
|---|---|---|
| primary | 0x1 | set to PCM 22050 Hz, 16 bit, stereo; plays looping |
| 52 effects at start-up | 0x80CA | 22050, 16, mono; `DSBUFFERDESC` size 20 |
| music streams | 0x80C8 | 22050, 16, stereo |
| films (Bink) | 0x180E0 | 44100, 16, stereo |

The game calls `SetFrequency` on music streams that lack `DSBCAPS_CTRLFREQUENCY`; it fails and the game goes on.
Cooperative level is `DSSCL_EXCLUSIVE`.

### DirectDraw

`IDirectDraw` v1, cooperative level 0x13 (exclusive, full screen, allow reboot), `SetDisplayMode(800, 600, 16)`. One
`CreateSurface`: primary with one back buffer. RGB565, pitch 1600. No other surface, clipper, palette or colour key was
created in the traced runs, including a game with save and load.

A frame is: back buffer `Lock(NULL, WAIT)`, `Unlock`, `Flip(NULL, WAIT)`, then `BltFast` from the primary to the back
buffer for the changed rectangle. `GetCaps` is called twice when a game starts, together with
`GlobalMemoryStatus` (0x4817D4). At exit: `RestoreDisplayMode`, `SetCooperativeLevel`.

### Messages

Order until the window is up: NCCREATE, NCCALCSIZE, CREATE, SIZE, MOVE, SHOWWINDOW, WINDOWPOSCHANGING, QUERYNEWPALETTE,
ACTIVATEAPP, NCACTIVATE, ACTIVATE, SETFOCUS, NCPAINT, ERASEBKGND, WINDOWPOSCHANGED, SETTEXT, PAINT; after the mode
change DISPLAYCHANGE(16, 800×600) and PAINT. The window has no user data before DirectDraw is up, so all of these go
to `DefWindowProc`.

Cursor changes cross threads: the main thread resets the event `MouseSetEvent`, posts message 0x400 with the cursor and
waits up to 500 ms; the window thread calls `SetClassLongA`, `SetCursor`, `SetEvent`.

### Files and versions

* Nine `sprites\…` files are tried and missing in a normal start (`rklick_00.spr`, eight `pizzaimages\…_10.spr`).
* **`C:\test.spr` is written during normal play**: at the end of loading and with nearly every panel change. The
  string is at 0x574318.
* Saves are opened as `save\games\…` although the folders were made as `Save\Games`.
* `GetVersion` returned 0x23F00206 (6.2). Only the C runtime and Bink ask.
* Waits: menu `WaitForSingleObject(quit, 10)`, game `WaitForMultipleObjects(2, …, 20)`, film `Sleep(1)`.

## 4. Measured

Two runs, with other work on the machine (load average 7–20 on 16 threads). In the second run Wine had no sound device,
after a fault in `run.sh` that is now fixed; the film and thread counts are from the first run. Rates are from Wine's `+fps` channel for the
game's flips. CPU is the whole process, where 100 % is one thread.

| Situation | Pictures/s | CPU |
|---|---|---|
| Start film | 30 | 6 % |
| Main menu, idle | none while nothing changes | 0.2–1.6 % |
| City, idle | 12.0 most of the time | 4–5 % |
| City, right-button scrolling | 16–21 | 6–8 % |
| City, zoomed out | 12–22 | 9 % |
| Recipe editor, idle | 0.3 (the clock) | 1–2 % |
| Paused in the computer screen | none | 0.2–1.7 % |

* 12 pictures/s is the original's own limit, not Wine's: the redraw timer is 83 ms (code, 0x481712), 1000 / 83 = 12.05.
* Memory: 380–420 MiB resident, Wine included. Threads: 13–14 in the menu, 16 in a city, Wine and driver included.
* Pointer to picture (main menu button lights up): 4–11 ms, median 10 ms, 20 samples.
* Clock: 120 game minutes in 75.0 s = **1.6 game minutes per second**, 37.5 s per hour, 15 min per quarter. The period
  is 3125 ms per five minutes.
* The game has **one speed**. Only its debug keys change it: Ctrl+S, T, O, L, P (0x57C5B4 becomes 1), then F9 toggles
  3125 ↔ 100 ms; measured 48.7 game minutes per second.

| Loading | Time |
|---|---|
| Program start to menu, films skipped by the script | 3.8 s |
| Loading bar before the menu | about 2 s |
| "Start Mission" to a running city | about 1 s |
| Save loaded inside a game | under 1 s |

Not measured: GPU use, sound latency, focus loss, behaviour with a screen larger than 800×600.

## 5. Behaviour worth knowing

* **Crash in the original**, repeated three times: pick furniture, then press F5 while it is on the pointer. Read of
  0x1C at 0x4ED5AC, `this` = NULL, called from 0x489180 and the event callback 0x4058D0: the restaurant view is gone but
  the drag still asks it for a cell. Other F-keys were not tried. Changing the side panel first avoids it.
* A right click on held furniture turns it; it does not drop it.
* The city scrolls with the right button held and with a click on the small map. The left screen edge and the Down key
  did nothing.
* F1–F5 open city, restaurant, recipes, statistics, computer. Pause stops the game with a dialog. Ctrl+P is a
  screenshot function (code, not tried).
* Escape skips a film; a click does not.
* Missing cooks, waiters, errand boys and stock each show a sign above the restaurant. On the first day the staff arrived
  shortly after 10:00, although their shift starts at 6.

## 6. Saves

`.local/saves-reference/`, written by the original with seed 42 (Berlin, one rival, unless noted):

| File | State | Bytes |
|---|---|---|
| `fresh-berlin.piz` | just started | 606,838 |
| `one-restaurant.piz` | small building leased | 800,609 |
| `staff-and-chair.piz` | plus six employees and a chair | 800,665 |
| `own-recipe.piz` | plus a saved recipe with one tomato | 806,611 |
| `third-quarter.piz` | the same at quarter 3, 10:05 (fast clock used) | 1,089,680 |
| `day-one-noon.piz` | open restaurant with staff, first day about 12:30 | 1,246,510 |
| `campaign-london.piz` | first campaign mission, just started | 826,802 |
| `autosave-0.piz`, `autosave-1.piz` | automatic, one minute apart (`auto_000`, `auto_001`) | 611,816 / 611,973 |

Sizes change by a few bytes between runs of the same path. Header offset 0x80 holds the **player's** name ("Lee Boar"
in these files, the name shown on the character page).
