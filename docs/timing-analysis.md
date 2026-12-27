# Timing analysis

Target: GOG 1.004 `fastfood2.exe` (see `executable-versions.md`). Addresses and bytes were read from the file.
"Emulated" = the original machine code ran in Unicorn with a fake clock (synthetic objects, no game data).
"Live" = measured in the running native build. "Inferred" = follows from the code, not run.
Implementation: `src/game/timing.cpp`, `src/game/input.cpp`. Live results: section 9.

## 1. Summary

* The "12 FPS" limit is one constant. The city/restaurant picture is redrawn by a timer callback registered with a
  period of **83 ms** = 1000/12 (`6A 53` at 0x481712). Everything else already runs faster.
* 12 is also the step rate of almost all character and vehicle animations. Redrawing more often makes scrolling and
  placement smooth, but walkers still move in 12 steps per second. Smooth walking needs interpolation at presentation.
* The simulation runs on wall time in four guest threads. None of them counts rendered frames.
* The period can be lowered at 1× without changing walking speed, entity logic, the clock or the AI. One cosmetic
  random effect depends on it (section 4).
* pc2fix does not change the simulation at 1×. Its 2×–8× modes do change game balance (section 6).

## 2. Clocks

| Clock | Thread | Period | Where |
|---|---|---|---|
| Iso render callback 0x485120 → 0x485140 | timer | 83 ms | registered 0x481711..0x48172A |
| Entity logic 0x481190 → 0x488C00 | timer | 200 ms | registered 0x482593..0x4825A5 |
| World clock 0x4DD300 | clock | 3125 ms = 5 game minutes | 0x4DD2B7, also forced after loading at 0x4DD616 and 0x4A0D22 |
| Computer players 0x4F7090 | AI | 100 ms per company slot, 6 slots | 0x4F7112..0x4F7130 |
| Main loop in a game 0x404E47 | main | wait up to 20 ms for the quit event or the frame event 0x57C5AC | 0x404E51 |
| Main loop in menus 0x40537C | main | wait 10 ms on the quit event | 0x40537F |
| Sound streaming 0x5428C0 | sound | computed from the play position | 0x5429F7 |

The main loop accepts every wait result except 0, so it runs at least 50 times per second plus once per rendered iso
frame. It handles input and menus and copies dirty rectangles; it does not advance the simulation.

### 2.1 Callback timers (0x4039D0 create, 0x403AC0 add, 0x403C50 loop)

Timer record, 0x18 bytes: +0 function, +4 argument, +8 period, +0xC remaining, +0x10 id, +0x14 next.

Each loop: `wait = min(remaining, 250)` over all timers, minus the time since the previous loop; wait on the wake
event; subtract the previous loop's duration from every `remaining`; for each timer at or below 0 add the period until
the value is positive and call the function **once**. Consequences:

* Callbacks run one after the other on one thread, inside the timer lock. A slow redraw delays the entity logic.
* The long-term rate is exact. Missed periods are **dropped**, never replayed: overload slows the game down, and it
  never runs too fast.
* A new timer is phase-aligned to the newest existing one (0x403B15).
* 0x403B60 sets `remaining` to 0 and signals the wake event. Only right-button scrolling uses it (0x48971E), which is
  why the picture is fast while scrolling and 12 FPS when idle.

Emulated over 60 s (redraw period, assumed redraw cost → redraws/s, entity ticks/s):

| Period | Cost | Redraws/s | Entity ticks/s |
|---|---|---|---|
| 83 | 5 | 12.03 | 4.98 |
| 83 | 120 | 8.30 | 5.00 |
| 83 | 250 | 4.00 | **3.98** |
| 10 | 5 | 99.98 | 4.98 |
| 10 | 15 | 66.35 | 5.00 |
| 10 | 40 | 24.90 | 5.00 |
| 16 | 5 | 62.48 | 4.98 |

So the entity logic is unaffected as long as one redraw takes less than 200 ms.

### 2.2 World clock (0x4DD300)

Counter +0x10 runs 0..11 (5 minutes each). At 0, 3, 6, 9 the quarter counter +0x19 advances. A game hour is 37.5 s,
a day 15 min. A "day" is one calendar quarter (+0x18 runs 0..3, then the year +4 advances).

At each full hour the thread posts command 0xFFFE79DE, clears its run flag +0x1C (0x4DD46E) and polls every 10 ms until
the main thread has finished the hour handler 0x486590, which restarts it (0x4DD4D0). An hour can therefore not be
lost by a slow main thread; the clock simply waits.

Every 60 s of wall time it posts 0xFFFE79DD, the autosave counter (0x4DD355, 0x4DD3CA).

Built-in fast clock: F9 toggles the period between 3125 and **100 ms** (0x406077..0x406099), only after the cheat
sequence Ctrl+S, T, O, L, P. It speeds up the calendar alone, not the entities.

### 2.3 Entity logic (0x488C00)

Returns at once when the game is paused (+0x1508). Otherwise it calls 0x40B900 with a phase 0..4; phase 0 does the work
that is due once per second. Order and random numbers depend on list order.

### 2.4 Movement (0x4EAD00 → 0x4F26F0 → 0x4F21E0 → 0x533C90)

Called at the start of each iso redraw, but driven by time. A sprite stores the time of its next step (+4) and the step
interval in ms (+0x3A) = `1000 / (rate × speed × scale)` (0x533C1A). A call applies every step that is due
(0x533C90 loop), each one a fixed pixel offset, and keeps left-over steps for the next path leg (+0x30).

Rates read from the animation files (`iso.pak`, `main.pak`, `update.pak`): 392 of 400 sampled moving directions are 12
steps/s, the other 8 are 18. Speed is `0.6 + skill × 0.01` for staff (0x509130).

Emulated walk of 150 steps at 83 ms; arrival time by call interval: 4 ms → 12 452, 16 → 12 464, 50 → 12 450, 83 →
12 450, 200 → 12 600, 500 → 12 500 ms. The speed is independent of the redraw rate; only the detection of the arrival
is rounded up to the next redraw. At each change of direction the running part of a step is discarded (+0x3C = 0), so
turns can cost up to one step whatever the rate.

### 2.5 Computer players (0x4F7090)

One company slot per 100 ms, so each company acts every 600 ms; housekeeping every tenth pass. This is wall time and
**does not follow the world clock**: about 62 turns per company per game hour. Any speed control must scale this
thread too.

### 2.6 Interface (0x525A10 → 0x527B10)

0x527B10 computes the ms since its last call (more than 10 s counts as 0) and passes it to the menus. Users: animated
sprites every 40 ms (0x521E50), window timers (0x5328E0), held scroll buttons after 500 ms every 50 ms (+0x8340,
+0x8344), tooltips after 500 ms (+0x82F4), screen transitions of 500 ms (0x51FB00), rolling digits in 50 ms steps
(0x54BD10). All of these are time-based and safe at any loop rate.

## 3. All uses of the time functions

| Function | Call sites | Use |
|---|---|---|
| `timeGetTime` | 0x403D9A, 0x404A3D, 0x4F70AB, 0x546FE0, 0x547058 | random seeds |
| | 0x403A62, 0x403C55, 0x403C8C | callback timers |
| | 0x40413F, 0x4DD302 (cached, 8 calls), 0x4F7097, 0x4F7107, 0x4F7136 | window start-up limit; world clock; AI |
| | 0x4F2711, 0x4D35BB, 0x5078FA, 0x507A47, 0x507B05, 0x53418B, 0x5341FB | movement and sprite animation |
| | 0x404B60, 0x405011, 0x485163, 0x485632 | FPS text, off (0x57C5E8 is never set) |
| | 0x4852DE, 0x48963E, 0x48955E | right-button scrolling |
| | 0x524A44, 0x52510C, 0x52611B, 0x527B9E, 0x51FB28, 0x51FDB2, 0x521F9E, 0x5224AA, 0x54BD19 | interface |
| | 0x541587, 0x541E89, 0x542643, 0x543FD5, 0x5440C9, 0x54545C, 0x545F96, 0x54627A | sound fades and playback |
| | 0x4037A4, 0x4037BD, 0x4037F0, 0x539874 | profiler (off), freeze loop (off) |
| `QueryPerformanceCounter` | 0x485191, 0x485601, 0x525A2F | FPS text only; result unused in play |
| `GetLocalTime` | 0x4876B0 | time stamp in saves |
| `Sleep` | 27 sites | listed below where they matter; the others are retry or shutdown loops |
| `WaitFor…` | 0x403CA5 timers, 0x404E51 main loop, 0x4DD39D clock, 0x5429F7 sound, 0x527D79 cursor (500 ms) | the rest poll the quit event with timeout 0 or 10 |

`Sleep` in loops that matter: modal dialogs 10 ms per event (0x406E50, 0x498867, 0x49EE69, 0x526CA1), movies 1 ms
(0x4CEB0B), paused clock 10 ms (0x4DD33D), stopped AI 20 ms (0x4F70E7), waiting for the AI 50 ms, at most 150 times
(0x4F706A), simulation lock 10 ms (0x486BE0), blit retry 10 ms, at most 200 times (0x538F08).

Loading a save calls `ProcessGameTick` once per object to update the progress bar (0x4880C0). If presenting blocks for
the vertical blank, loading takes one refresh per object (inferred). Guest presentation must never wait for vsync.

## 4. What depends on the redraw rate

| System | At a higher or lower rate |
|---|---|
| Walking, vehicles, sprite animation | same speed; catches up after a stall |
| Entity logic, clock, AI, economy | unaffected (redraw under 200 ms) |
| Right-button scrolling | plain drag applies the accumulated pixels once (0x4853DF); with Ctrl the speed is pixels × seconds (0x4852F2). Both correct at any rate |
| Occasional decoration animations | **rate dependent**: each drawn tile with such an object starts it with probability 59/10 000 per redraw (`83 F8 3C` at 0x4EE306) |
| `rand()` stream of the timer thread | the same check consumes numbers from the stream the entity logic uses. Results stay random but differ |
| CPU use | one full iso redraw per call, under the iso lock (+0x240) |

If the host stops calling the redraw (for example while minimised) the entity logic continues, but walkers only move
when the redraw runs again; they then catch up in one call. Keep the callback running at a low rate instead.

## 5. Patches that decouple drawing from the simulation

All single-byte operands unless noted. Verified original bytes:

| Address | Original | New | Effect | Safe |
|---|---|---|---|---|
| 0x481713 | `53` (in `6A 53`) | `10` (16 ms), `08` (8 ms) | iso redraw period. Signed byte: 1..127 | yes, with the next row |
| 0x4EE308 | `3C` (in `83 F8 3C`) | `0C` for 16 ms, `07` for 8 ms | keeps the decoration probability per second: round(59 × period / 83) + 1 | cosmetic |
| 0x404E48 | `14` (in `6A 14`) | `01` | main loop waits 1 ms instead of 20: faster input and menus | yes, all users are time-based; costs CPU |
| 0x40537D | `0A` (in `6A 0A`) | `01` | the same in the main menu | yes |
| 0x404196, 0x4041B1 | `E8 35 A8 0C 00`, `E8 1A A8 0C 00` | five `90` | skip the two intro movies (cdecl, the caller cleans the stack at 0x4041CB) | yes |
| 0x563860 | `01 00 00 00` | `00 00 00 00` | windowed DirectDraw path | host decision |

Do **not** touch 0x55C4C8 (the double 1000.0), 0x403C73 (250 ms limit) or the entity period 0x482596 at 1×.

What the native build does: the period is 16 ms and is written into the timer record (+8) from inside the redraw
callback, which owns the timer list; the decoration threshold follows. The byte at 0x481713 stays 83 and only delays the
first redraw. The 20 ms and 10 ms loop waits stay as well, but end at once when input arrives (`input-analysis.md`).
Presentation runs on the main thread from the last complete picture and never blocks the guest.

Enhanced only: the window asks for every redraw (`game::ask_for_town()`), in step with the screen; see section 10. The period in the timer record is
then 100 ms of real time and only a reserve. The threshold for decorations follows the game time since the last redraw, and the part below a whole number is
carried over to the next one, because at 6 ms it is 4.3 of 10,000.

Smoother walking needs sprite positions interpolated on the canvas. The step interval and next step time are in the
sprite record (+0x3A, +4). This adds up to one step (83 ms) of visual delay and must not be written back.

## 6. pc2fix

| Change | 1× | 2×, 4×, 8× |
|---|---|---|
| 0x481713 = 10 | no effect on speed; decorations about 8 times as frequent | same |
| 0x404E48 = 1 | none | none |
| entity period 200/speed, remaining reset when the key changes | none | correct in principle; at 8× the period is 25 ms, so a redraw over 25 ms loses ticks: emulated 32.7 instead of 40 ticks/s at 40 ms cost |
| world clock +0x14 = 3125/speed | none | correct |
| 0x55C4C8 = 1000/speed | none | **wrong constant**, see below |
| AI thread | – | not scaled: at 8× computer players get 1/8 of their turns per game hour |

0x55C4C8 is a shared literal 1000.0. Besides the step interval (0x533C1A, 0x534C7C) it is used by:

* 0x4BBE3E: minimum cash of 1000 for a paid action. The cost stays a separate literal 1000, so at 8× the action is
  allowed with 125 and the account goes negative.
* 0x500420, 0x500431: the largest amount an AI company moves from its reserve into cash per hour; becomes 1/speed.
* 0x4FD2B4: scoring of a computer player's choice.
* 0x533310: conversion of the animation rate of old-format files while loading.
* 0x542088: wait time of the sound thread.
* 0x527E07: frame time in ms.

Step intervals are whole milliseconds: 83 ms / 8 gives 10 instead of 10.4 (4 % fast), and sprites keep their old
interval until their next animation starts.

## 7. Speed control

`game::set_speed()` scales one game clock, `base + (t − t0) × speed`, continuous across changes. The import slots of
`timeGetTime`, `Sleep` and the wait functions point to replacements that look at the return address:

* Game time: timers 0x403C5B, 0x403C92; world clock 0x4DD30F, 0x4DD379, 0x4DD38E; computer players 0x4F70C4, 0x4F710D,
  0x4F713C; movement 0x4D35C1, 0x4F2717, 0x507900, 0x507A4D, 0x507B0B, 0x534191, 0x534201.
* Waits in game time: 0x403CAB, 0x4DD3A3, 0x4F7136. They sleep in slices of at most 50 ms, so a change acts at once.
* Real time: everything else. The autosave minute inside the clock thread (0x4DD318, 0x4DD345, 0x4DD34B, 0x4DD3BA,
  0x4DD3C0) stays real too.
* The redraw period is multiplied by the speed, because its timer runs on game time.

Clock, entities, walking and computer players therefore keep their proportions. Keys 1 to 4 select 1×, 2×, 4×, 8× when
`speed_keys` is on. They are read in the game's own callback 0x4058D0, which text fields do not pass keys to.

Limit: an entity tick is dropped when a redraw takes longer than 200 ms / speed (25 ms at 8×).

## 8. Random numbers and reproducibility

`rand()` is the VC6 generator (×0x343FD + 0x269EC3, 0x54F0E2) with **one state per thread**. 0x4034D0 maps it to a
range with multiply and shift. Seeds are in the thread table of `executable-versions.md`: main, window and AI threads use `timeGetTime()`;
timer and clock threads start at 1. The timer thread is re-seeded with `timeGetTime()` on the first ambient sound
(0x546FE7).

A fixed clock value for the five seed sites makes seeds repeatable, but the order in which threads take the simulation
lock still depends on scheduling. Bit-identical replays would need a single-threaded scheduler for the guest. Compare
rates (hours, ticks, distance per second), not exact states.

## 9. Live measurements

Native build, headless, null sound, Ryzen 7 5700X3D, shared with other jobs. Nominal is one clock step per 3125 ms /
speed. "Walk" is the mean speed of all walkers and cars that stayed on one path leg.

Berlin, new free game, about 19 s per row:

| Period, speed | Clock / nominal | Redraws/s | Redraw mean, max ms | Entity ticks/s | AI turns/s | Walk px/s | CPU of one core |
|---|---|---|---|---|---|---|---|
| 83 ms, 1× | 1.0001 | 12.0 | 2.9, 13 | 5.00 | 9.95 | 22.6 | 3.7 % |
| 16 ms, 1× | 1.0000 | 62.5 | 1.7, 9 | 5.00 | 10.00 | 22.6 | 13.0 % |
| 8 ms, 1× | 1.0000 | 124.8 | 3.2, 24 | 5.00 | 9.95 | 23.0 | 28.0 % |
| 16 ms, 2× | 1.0002 | 62.4 | 4.4, 16 | 10.00 | 19.95 | 45.4 | 17.3 % |
| 16 ms, 4× | 1.0003 | 62.3 | 7.3, 59 | 19.95 | 39.80 | – | 19.7 % |
| 16 ms, 8× | 1.0001 | 62.4 | 5.6, 44 | 40.00 | 79.35 | – | 18.4 % |
| 83 ms, 8× | 1.0001 | 12.0 | 8.3, 22 | 40.00 | 78.10 | – | 8.4 % |
| 8 ms, 8× | 1.0001 | 123.2 | 4.4, 32 | 40.00 | 79.00 | – | 33.8 % |

Reference save "day one noon" (open restaurant with staff), about 11 s per row: clock 1.0000 to 1.0004 in all nine
combinations; redraw mean 1.2 to 2.5 ms, maximum 11.6 ms.

| 16 ms period | 1× | 2× | 4× | 8× |
|---|---|---|---|---|
| Entity ticks/s | 5.00 | 10.00 | 20.00 | 40.00 |
| AI turns/s | 10.00 | 20.00 | 39.92 | 79.58 |
| Walk px/s | 18.5 | 37.8 | 74.5 | 145.5 |

* **All speeds up to 8× hold** in these games. Single redraws above 25 ms occurred while the machine was busy; the tick
  rate stayed at 40.00. Late games with many large restaurants have not been measured.
* The walk column has no value where the sampling interval was too long for the speed; the second table sampled in
  game time.
* Idle CPU use in the city at 1×: 3.2 % of a core at 83 ms, 16.8 % at 16 ms, 24.5 % at 8 ms.
* Autosave set to 1 minute at 8×: first file after 60.7 s of real time.

Tests: `tests/game/test_live_game.cpp` (needs `PC2_GAME_DIR`) checks the clock at 1× and 8× within 3 %, and the keys. It also asks for a redraw every
6.06 ms at 1× and 8×: entity ticks and the chances of decorations stay within 2 % of the original's rates.

## 10. Pictures in step with the screen

Classic shows a picture when the game has one: 62.5 redraws per second at a refresh rate that is something else. Enhanced did the same and presented most
pictures twice, once when the game's own picture came and once when the mirror was ready. At 165 Hz that gave 107 to 124 presents per second, 0.2 to 22 ms apart.

Now `src/app/frame_clock.h` decides, for Enhanced only:

* **Turns.** One per refresh of the screen, or per picture of the frame limit. There is at most one present in a turn, and none when nothing is new. A
  picture that is late waits for the next turn; the window never waits for the game.
* **Questions.** The game is asked for a town so long before its turn as 95 % of the last 64 needed until they could be shown, plus 1 ms. A town that is ready
  too early is held back until its turn. So the way from the camera to the screen is short and always equally long.
* **Load.** When a redraw takes more than 65 % of the time between two towns, they come with every second turn, every third, ... . After a calm time it is tried
  again to let them come more often. Up to 35 ms between two towns, what is new in the windows is shown together with them.
* **No town.** 250 ms after the last town, for example on a page, nothing is asked. The timer's own period of 16 ms goes on and shows when there is
  one again. Nothing is asked for a window that is not seen; the period is 83 ms then.

The refresh rate comes from SDL and is read again when the window moves to another screen or the mode changes; 60 when there is none. When a present waits for
nearly a whole turn, the turns move a little.

A redraw costs less than before, with the same pixels (`tests/port`, and no difference in the mirror): the inner loops work on eight pixels at once
(`src/sim/view_rows.cpp`), and in the smaller views Enhanced draws only the lines that are seen, every second or fourth, and in the smallest one only the
columns that are seen (`Map::leave_out_lines()`). `MapDrawing.Speed` (with `PC2_MEASURE_SPEED=1`), Ryzen 7 5700X3D with a load of 19, best and median of 30 redraws in ms:

| View | Original | Classic | Enhanced |
|---|---|---|---|
| Restaurant | 2.00, 2.07 | 0.91, 0.94 | the same |
| Town, near | 2.20, 2.25 | 1.16, 1.19 | the same |
| Town, middle | 4.88, 5.02 | 3.09, 3.18 | 2.43, 2.48 |
| Town, far | 10.67, 14.81 | 9.56, 10.30 | 4.13, 4.78 |

To measure: a script (`--script`) with `pace 8000 TEXT`, in a private session with the refresh rate in question (`testing.md`).
