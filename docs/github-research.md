# Research: our repositories and outside projects

State of 2026-12-23. "Confirmed" means read in source code, read in the bytes of the supplied executable or measured
here. Everything else is marked as a report or a hypothesis. What we take from each project is in
[reusable-components.md](reusable-components.md).

## 1. Our repositories

Shallow clones in `.references/` (Git-ignored, read-only). `ChickenRun-Linux` is private; it was reachable with the
owner's login and was cloned to `build/infra/` for reading. Nothing was pushed to any of them.

Licence column: **GPL** = GPL-3.0; **SA** = "source-available", all rights reserved by sergen213, copying needs his
permission; **–** = no licence file.

| Repository | Commit | Licence | Inspected | Relevance |
|---|---|---|---|---|
| hotrod-native | `1900dc56` | GPL | architecture doc, `src/platform`, `src/render*`, `src/core`, `src/install`, CI, AppImage script | Closest relative: C++26, SDL3, one renderer interface with OpenGL and Vulkan behind it, aspect-correct 2D canvas |
| worldcup98-native | `568a634e` | SA | `assets`, `input`, `renderer`, `packaging`, presets | Case-insensitive game tree, layout detection, input bits defined by the original executable |
| golazo99 | `78052d0f` | GPL | `renderer/frame_pacer.hpp`, `config`, `assets`, packaging, `docs/PERFORMANCE.md` | Frame limiter, settings that keep unknown keys, package allow list, honest performance reporting |
| ChickenRun-Linux | `e5c3dcab` | – | README, CMake, layout of `engine` and `tools/package` | The only other project that runs original game code; there it is compiled from recovered source, here it is a binary |
| kabus22-linux | `2b30b166` | SA | `installer/setup.cpp`, `packaging/helper-innoextract`, `tools/check_frame_pacing.py` | Provenance record for the upstream innoextract binary, staging and rollback of an install |
| pusu-uyanis-linux | `990d65c3` | SA | `packaging/*` | Lesson: an AppImage that relied on Ubuntu system libraries failed on CachyOS; bundle everything that is not a driver |
| etiyami | `3234fd65` | SA | `native/setup_install.cpp`, `renderer.cpp` | Setup with ownership tracking; not needed beyond the idea |
| citroen-c4-robot-linux | `c05095e9` | SA | `tools/import_assets.py`, `packaging/*`, `scripts/*` | Inno Setup import with staging, licence inventory per bundled library, dependency script |
| toyota-trafik-oyunu | `52d51466` | SA | `src/app/diagnostics.cpp`, `selftest.cpp` | Input record and replay as text |
| supercan-linux | `65a5c4ac` | SA | `src/game/timing.cpp` | Notes that x87 loads and divisions must be reproduced exactly when original timing is ported |
| ikv-linux | `047bd84b` | SA | `src/launcher_extraction.cpp`, `packaging` | innoextract driven from Qt with time, size and file-count limits |
| joan-native | `8709901d` | SA | `src/install/install.cpp`, `src/engine/dev_overlay.hpp`, AppImage runtime licences | Import into `<id>.staging`, marker file, atomic rename; developer overlay; licence texts of the AppImage runtime |
| bugs-bunny-time-linux | `41f23489` | SA | layout, README | Behaviour compared tick by tick with the original under Wine |
| openunderworld | `467400c2` | SA | `packaging/appimage/*`, `src/app/game/SelfTest.cpp`, CI | Ubuntu 24.04 container recipe with pinned Qt and SDL3, glibc floor check |
| openanniversary | `441eda15` | SA | `src/core`, `src/platform` | Nothing beyond what hotrod-native already offers |
| sotr-native | `3e7d7a63` | – | layout, `latency.cpp` | A Vulkan layer for another game; not applicable |

None of these projects executes an original Windows binary in its own process. That part of pizza2-native
(`src/runtime`, `src/win32`) has no predecessor to reuse.

### Lessons carried over

- glibc floor: images built on Arch need the newest glibc. Two sibling releases shipped with "glibc 2.44 or newer".
  Distributed images are therefore built on Ubuntu 24.04 (see [packaging.md](packaging.md)).
- Bundled linker tools: older patchelf versions corrupt libraries that use `DT_RELR`; version 0.19.2 is pinned.
- Launchers without Qt's offscreen plugin abort without a message in CI. It is bundled.
- `-march=native` and floating-point contraction changed results in golazo99. Here the original x87 code runs
  unchanged, and host code is built for the baseline CPU.

## 2. pc2fix

Source: `mallgrab/pc2fix` at `f1ad4484` (2026-04-08), MIT. A replacement `binkw32.dll` that patches the running game.

The addresses were compared with our `fastfood2.exe` (sha256 `18cfd32e…9922fd`). pc2fix itself checks neither a hash
nor a version before it writes.

| pc2fix change | Address | Bytes in our executable | Applies |
|---|---|---|---|
| Frame callback period 83 → 10 ms | 0x481713 | `push 0x53` (83) before `push 0x485120` (`CallRenderFrame`) | yes |
| Main loop wait 20 → 1 ms | 0x404e48 | `push 0x14`, then `WaitForMultipleObjects` | yes |
| Skip both start movies | 0x404196, 0x4041b1 | two calls to 0x4ce9d0 (`PlayBinkMovie`) | yes |
| Window size | 0x404824, 0x404829 | `push 0x258` (600), `push 0x320` (800) | yes |
| Windowed mode | 0x563860 := 0 | fullscreen flag, see `docs/rendering-analysis.md` | yes |
| No fullscreen centring | 0x404420 := `ret` | start of `SetWindowResRect` | yes |
| Game speed 1, 2, 4, 8 on keys 1 to 4 | 0x55c4c8, timer 0x481190 (200 ms), clock 0x4dd2d0 (3125 ms) | 0x55c4c8 holds the double 1000.0 | yes |

**Confirmed**

- The "12 FPS lock" is the 83 ms frame callback: 1000 / 83 = 12.05 per second. It limits drawing, not the simulation:
  the entity timer (200 ms) and the world clock (3125 ms) are separate. Details: [timing-analysis.md](timing-analysis.md).
- With pc2fix, speed keys shorten the simulation timers. That changes the game, so here it is an option that Classic
  mode leaves off (`speed_keys`).
- Reported "faster loading": the source contains no change to file loading. What remains is the skipped movies and the
  shorter waits.
- Two defects in the source: focus is reported as gained on every `WM_ACTIVATEAPP`, also when it is lost, and on
  `WM_DESTROY` it passes the address of the event handle variable to `SetEvent` instead of the handle.
- `types.h` calls the surfaces `LPDIRECTDRAWSURFACE7`; the game uses interface version 1
  ([rendering-analysis.md](rendering-analysis.md)).

**Reported by players, not reproduced**

- Steam thread 804596162400106028: crashes after some minutes with the enclosed DDrawCompat, and
  `R6025 pure virtual function call` 60 to 90 seconds into a game. *Hypothesis:* the shorter frame period exposes a
  race between the window thread and the game thread.

## 3. Projects built on or beside pc2fix

| Project | State | Useful to us |
|---|---|---|
| [JoDka22/Pizza-Connection-2-Jodkas-Patch](https://github.com/JoDka22/Pizza-Connection-2-Jodkas-Patch) `544a1b9b`, MIT | Windows DLL for the same executable hash; native 1920×1080 city view, centred restaurants | Documented addresses for camera, culling and clipping. Its own measurement: about 25 frames per second in menus and 12.5 in the city, because the engine's timers stay in place |
| [zgredex/openpizza2](https://github.com/zgredex/openpizza2) `3c006252`, **no licence** | Decompilation notes and a new engine for the same executable hash; names for 3,029 functions, save and archive formats | Cross-check of facts only. It has no licence and contains decompiler output: nothing may be copied |
| [Spielhecksler/pc2-train-mod](https://github.com/Spielhecksler/pc2-train-mod) `6971f85e`, MIT | Speed, price and training keys for the same hash | Confirms the employee record layout; it slows down or speeds up by faking `timeGetTime`, `Sleep` and QPC per thread |
| [explay/pizza-syndicate-fast-food-tycoon-modern](https://github.com/explay/pizza-syndicate-fast-food-tycoon-modern) `7c61faf1` | Windows mod for the **1999 predecessor** | Different executable; only an example of widescreen with 4:3 menus |

**No playable native Linux port was found** (GitHub search for "pizza connection 2", "openpizza2" and "fast food
tycoon", web search). openpizza2 is the only one that aims at Linux; its roadmap of 2026-11-18 describes a viewer and a
one-customer simulation, and a machine-code-to-C experiment that reached the main menu.

## 4. Stores and community reports

| Source | Content | Weight |
|---|---|---|
| [PCGamingWiki](https://www.pcgamingwiki.com/wiki/Fast_Food_Tycoon_2) | Digital versions are based on the US release "Fast Food Tycoon 2"; resolution fixed at 800×600; saves in `<game>\Save`; slow text input, cured with DDrawCompat; names DirectDraw 7 | Community. The resolution is confirmed; "DirectDraw 7" is wrong for the interface version |
| [Steam guide 1080677307](https://steamcommunity.com/sharedfiles/filedetails/?id=1080677307) (2017) | DxWnd for borderless and scaled output; comments report failures and suggest dgVoodoo | Reports |
| GOG forum, ["Mouse clicks delayed"](https://www.gog.com/forum/pizza_connection_series/pt2_mouse_clicks_delayed/post13) | A click takes effect only when the pointer leaves the button; slow typing | Report, seen as a search excerpt. Fits a screen refreshed 12 times per second |
| GOG forum, ["mouse disapearing"](https://www.gog.com/forum/pizza_connection_series/pizza_connection_2_mouse_disapearing) | The pointer vanishes after a minute or two with a wrapper installed | Report |
| GOG forum, ["Linux: Fixing FPS Drops in Pizza creator"](https://www.gog.com/forum/pizza_connection_series/linux_fixing_fps_drops_in_pizza_creator_pizza_connection_2/page1) (2022) | Under Wine the pizza editor is slow; dgVoodoo helps | Report. The editor is a test case for our DirectDraw locks |
| ProtonDB [599000](https://www.protondb.com/app/599000) | Tier platinum from 8 reports, confidence "low"; one report of slowdown in the recipe editor | Report |
| Steam [599000](https://store.steampowered.com/app/599000/), [GOG](https://www.gog.com/en/game/pizza_connection_2) | Windows only; English and German | Store pages |
| Wine AppDB | No entry found by the search used | Not conclusive |

The GOG forum refused direct reading (HTTP 429 and a browser check); the entries above come from search excerpts.

**Steam executable: UNVERIFIED.** No Steam copy was available, so nothing here says whether it equals the GOG file.
The runtime accepts executables by hash only.

## 5. DirectDraw wrappers

| Project | Licence | Why it is not a component |
|---|---|---|
| [DDrawCompat](https://github.com/narzoul/DDrawCompat) | 0BSD | Works inside Windows' own DirectDraw and display driver interface; states that Wine and virtual machines are unsupported |
| [dxwrapper](https://github.com/elishacloud/dxwrapper) | zlib style, with MIT and BSD parts | Converts DirectDraw to Direct3D 9 on Windows and embeds DDrawCompat |

The game uses about 20 methods of version 1 interfaces ([rendering-analysis.md](rendering-analysis.md)). Implementing
those directly is smaller than porting either project. Useful idea from both: separate the game's surface updates from
the presentation rate.
