# Testing

## Headless GPU sessions

`scripts/headless.sh` gives any program a private desktop: `kwin_wayland --virtual` with its own Xwayland, D-Bus session
and `XDG_RUNTIME_DIR`. Nothing appears on the user's screen, and SDL and Qt programs find only the private display.

```
scripts/headless.sh [--size 1920x1200] [--scale 1.5] [--refresh 165] [--x11] [--shot-after SECONDS:out.png] [--keep-log kwin.log] <command...>
scripts/headless.sh shot out.png        # inside a session: picture of the whole output
```

- `--size` is in pixels, `--scale` is the desktop scale (set with `kscreen-doctor`). The output runs at 60 Hz, or with `--refresh` at
  another rate that `kscreen-doctor` adds as a mode.
- `WAYLAND_DISPLAY` and `DISPLAY` are both set; `--x11` makes SDL use Xwayland. SDL audio defaults to the dummy driver.
- The exit status is the command's own, 77 if no session could be started (CTest: skipped).
- A call inside a session reuses it. At the end every process of the session is stopped and its directory removed.
- Without `kwin_wayland` the command runs on SDL's offscreen driver instead: no window manager, no pictures.
  Checked there: OpenGL works; Vulkan does not on this NVIDIA driver, which lacks `VK_EXT_headless_surface`.
- Pictures need `spectacle`.

Checked with Vulkan and OpenGL clients over Wayland and Xwayland on KWin 6.8.4, NVIDIA 580.196.11.
`SDL_RestoreWindow` does not bring a minimised window back under Wayland, there or on a real desktop.

## Even pictures

`pace MS TEXT` in a script writes one line into the log: presents per second, the times between them (mean, median, 1 %, 99 %, the share that is more than 1 ms
from the median), what was new in them (a town, windows, nothing), and what redraw, replay and present cost. `pace_moving` moves the mouse meanwhile and adds the
time from a move to the first town that was drawn after it. `point X Y` puts the mouse there in pixels of the window; at the edge it scrolls.

```
scripts/headless.sh --size 2560x1440 --refresh 165 build/.../pizza2-native --skip-launcher --enhanced --borderless --script FILE ...
```

On a busy computer the numbers say little: the same program had 2 % and 12 % of uneven pictures. Give it priority
(`systemd-run --user --scope -p CPUWeight=10000`) and compare two programs in the same minutes. The rules themselves are tested without real time
(`tests/app/frame_clock_test.cpp`).

## Long games

`long_play` (`tests/game/long_play.cpp`) plays a game without a window as fast as the computer can and writes one line of JSON for every played day.
`let_time_jump()` in `src/game/timing.cpp` lets the game's time stand still while one of its threads works and jump over all waiting, so every thread does the
same work as in the real game. A day (15 minutes) takes about 3 seconds. A simulated user (`tests/game/user.h`) presses what is in the windows with the mouse:

| `--user` | What he does |
|---|---|
| `owner` | rents, builds, furnishes, hires, invents and creates recipes, advertises, recruits criminals, makes trouble for others |
| `visitor` | opens every page and presses anything, but not what ends the game |
| `both`, `none` | both of them; nobody |

Other options are at the top of the file. After a crash or when nothing goes on, the log has the stacks of all threads (needs `gdb`). A short run is in CTest
(`ctest -R LongPlay`). Many long ones, on demand and with the environment variables `PC2_GAME_DIR` and `PC2_SAVE_DIR`:

```
tests/game/long_play.py play     --program <build>/tests/game/long_play --out DIR [--only mission,free-ber] [--days N] [--jobs N]
tests/game/long_play.py compare  --program ... --out DIR --runs 12 --days 8     original against native, from the same saved games
tests/game/long_play.py exchange --program ... --out DIR                         saved by one, played on by the other
tests/game/long_play.py speed    --program ... --out DIR
```

`--seed N` gives every game other numbers, `--crowded N` adds N free games against five rivals. `--llm 127.0.0.1:PORT --models N` adds N games in which the client for
language models plays the rivals, or in every second game only one of them; start `fake_llm_server PORT player` (`tests/llm`) for it, which needs no model.
A game that ends before its time counts only when the results came.

`test_pages_of_the_gone` opens every window of the game in every way it can be opened, lets something go away (a restaurant, an employee, a competitor...), and sends
everything that can happen in a window. Every combination runs in a copy of the process, so one crash hides no other. `WindowsOfAGame.AreAllOpened` fails when a new kind
of window is not opened there. The usual run takes about four minutes on six cores. `PC2_GONE_ALL=1` also presses each button first, which takes about 35 minutes; `PC2_GONE_ONLY=text`
runs only the ways whose name contains the text, `PC2_GONE_LIST=file` writes down every single crash, and `PC2_GONE_SECONDS` is the time limit of a part.

`compare` cannot expect equal games, because of threads and random numbers. It compares about 160 values over several runs of each saved game with a rank test and
marks what chance does not explain. `--code original-again` compares the original with itself and shows how much chance does. Do not hook the original's decisions
for this: with a hook on 0x500EC0 its computer players never opened a restaurant. Memory grows faster in such a run than in the real game: sounds are given back when they have been heard, and other things after ten seconds, both in real time,
while days pass in seconds. To look at memory, use `--speed 8`. Winning, losing and debts are brought about by setting the goal, the clock or the money; what follows is the game's own.

## Sanitizers

Everything in the game is C++, so AddressSanitizer, UndefinedBehaviorSanitizer and ThreadSanitizer see the whole game.

```
export PC2_GAME_DIR=.../extracted PC2_SAVE_DIR=.../saves
cmake --preset linux-asan && cmake --build --preset linux-asan
ctest --preset linux-asan                                       # everything but the renderer
ctest --preset linux-asan-game                                  # only the game: WithoutProgram and widescreen.sanitized
cmake --preset linux-tsan && cmake --build --preset linux-tsan --target widescreen_driver test_without_program
ctest --preset linux-tsan-game
```

`widescreen.sanitized` is `tests/widescreen/sanitize.py`: the main menu, every page and button of every saved game, saving, loading, the results, and
random clicks at eight times the speed, also in the wide view. By hand it plays longer and with other clicks:

```
tests/widescreen/sanitize.py --driver build/linux-asan/tests/widescreen/widescreen_driver --out DIR --only days,wide --minutes 10 --seeds 3 [--first-seed N]
```

`--only long` plays whole games at full speed with `tests/game/long_play`, from every saved game and from new ones, and saves and loads in between
(`--days N`, default 2; needs that program from the same build). It finds what only happens after days: computer players that give something up, long lists.

It goes on after a report, and in the end names every kind of report once, with its number and a log. Without `PC2_GAME_DIR` and `PC2_SAVE_DIR` it is skipped.

- The game's objects are not in `malloc`'s heap but in the one of `src/runtime/memory.cpp`. Under AddressSanitizer that heap is checked, too (`heap_check.h`):
  the space around blocks and freed blocks are closed, freed memory waits for 128 MB of others before it is used again, and a report (`use-after-poison`) says
  where the block was allocated and freed. Arguments that a caller did not pass are closed as well. A table or window that another thread may
  just be using is given back ten seconds later (`Host::release_later`).
- ThreadSanitizer knows the critical sections of the game as locks, so it also finds two that are taken in different order. The original shares many
  numbers between its threads without a lock. Races that can only show an old number, or half a picture, stay; `tests/widescreen/tsan.supp` names
  most of them with the reason. The runs still report others, so `linux-tsan-game` is not expected to pass: every report has to be judged. Races that could crash or lose something are repaired, with a comment where they were.
- The tests that run the original program (`tests/original`, `tests/port`) do not work under ThreadSanitizer.

## Renderer tests

`ctest --test-dir <build> -R '^renderer\.'` runs every case through `headless.sh`:

| Test | Session |
|---|---|
| `renderer.Vulkan`, `renderer.OpenGL` | Wayland |
| `renderer.VulkanRenderPasses` | Vulkan without dynamic rendering (`PC2_VK_RENDER_PASSES=1`) |
| `renderer.OpenGLNoPersistent` | OpenGL without `ARB_buffer_storage` (`PC2_GL_NO_PERSISTENT=1`) |
| `renderer.*_x11`, `renderer.*_fractional` | Xwayland; Wayland at scale 1.5 |
| `renderer.general` | `Filter::Integer` geometry, Auto fallback without a Vulkan driver |

Both backends are compared with the CPU model in `tests/renderer/reference.h`. Largest accepted difference per 8-bit channel:

| Operation | Limit |
|---|---|
| Uploads, nearest sprites, clips, mirroring, copies at equal or higher scale | 0 |
| Smooth uploads, copies to a lower scale, tinted opaque sprites, presenting with Nearest | 1 |
| Translucent blends, presenting with Smooth or Integer | 2 |
| Trilinear sprites (hardware filter weights have 8 bits) | 3 |
| Compositor screenshot against `read_window` | 0 |

The tests turn on `PC2_VK_VALIDATION=1` (with synchronisation checks) and `PC2_GL_DEBUG=1`; any reported error fails them.
Without a GPU render node they are skipped, as are the Vulkan ones on the offscreen driver without that extension. `PC2_TEST_SOFTWARE_GPU=1` forces them on, but no software driver was tried.
Not covered: a real device loss, more than one GPU, AMD and Intel drivers.

## Renderer benchmark

`scripts/headless.sh --size 3840x2160 <build>/tests/renderer/pc2_renderer_bench [frames] [vulkan|opengl] [scene]`

GTX 1080 Ti, window 3840x2160, two 4264x2400 layers, vsync off, 400 frames, medians in ms. "CPU" is the calling thread's
processor time. A sprite covers 160x160 layer pixels of 256x256 mipmapped art, so 3000 of them fill the layer 7.5 times.

| Scene | Vulkan CPU | Vulkan GPU | OpenGL CPU | OpenGL GPU |
|---|---|---|---|---|
| Present only | 0.07 | 0.38 | 0.26 | 0.56 |
| Full 1066x600 RGB565 upload | 0.33 | 0.57 | 0.35 | 1.03 |
| The same, smooth | 0.33 | 1.81 | 0.36 | 3.68 |
| Whole-layer scroll and copy | 0.12 | 1.23 | 0.31 | 1.56 |
| 3000 sprites | 0.36 | 3.90 | 0.72 | 5.24 |
| Upload, 3000 sprites, scroll and copy | 0.63 | 4.82 | 0.82 | 6.55 |

The GPU was shared with the compositor and other jobs; between runs the 3000-sprite scene varied from 3.9 to 6.3 ms on Vulkan
and from 4.0 to 6.4 ms on OpenGL. A frame that only presents fits 240 Hz (4.17 ms) easily; one that redraws all of the last scene does not.
