# Testing

## Headless GPU sessions

`scripts/headless.sh` gives any program a private desktop: `kwin_wayland --virtual` with its own Xwayland, D-Bus session
and `XDG_RUNTIME_DIR`. Nothing appears on the user's screen, and SDL and Qt programs find only the private display.

```
scripts/headless.sh [--size 1920x1200] [--scale 1.5] [--x11] [--shot-after SECONDS:out.png] [--keep-log kwin.log] <command...>
scripts/headless.sh shot out.png        # inside a session: picture of the whole output
```

- `--size` is in pixels, `--scale` is the desktop scale (set with `kscreen-doctor`). The output runs at 60 Hz.
- `WAYLAND_DISPLAY` and `DISPLAY` are both set; `--x11` makes SDL use Xwayland. SDL audio defaults to the dummy driver.
- The exit status is the command's own, 77 if no session could be started (CTest: skipped).
- A call inside a session reuses it. At the end every process of the session is stopped and its directory removed.
- Without `kwin_wayland` the command runs on SDL's offscreen driver instead: no window manager, no pictures.
  Checked there: OpenGL works; Vulkan does not on this NVIDIA driver, which lacks `VK_EXT_headless_surface`.
- Pictures need `spectacle`.

Checked with Vulkan and OpenGL clients over Wayland and Xwayland on KWin 6.8.4, NVIDIA 580.196.11.
`SDL_RestoreWindow` does not bring a minimised window back under Wayland, there or on a real desktop.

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
