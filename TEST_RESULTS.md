# Test results

PASS, FAIL, SKIPPED, BLOCKED or UNVERIFIED. A test that did not run is never PASS.

Machine: Ryzen 7 5700X3D, NVIDIA GTX 1080 Ti (580.196.11), CachyOS, Linux 7.4.0-2. Date: 2026-12-23, commit `727529e` unless
a row says otherwise; rows marked (b) were run on `b0b0fdf`, rows marked (c) on the code of the first release. These three still ran the original program inside.
Rows marked (d) were run on 2026-12-26 and 27 with the finished rewrite, which contains only native code: the suite on `d2613b9`, the AppImage on
`20d9f4a`, the long games on the versions named there, other distributions than Ubuntu and trusted certificates on `8ff4cfd`.
Rows marked (e) were run on 2026-12-27 and 28 for 0.2.0: the suite on `4079d48`, the town's pictures and memory on `08359ec`, its movement on `e5d8e9c`.
Rows marked (f) were run on 2026-12-28 for 0.2.1: the suite on `421bc21`, the finished AppImage together with the finished art pack on `2a0fcd3`. After that only the
keyboard focus in the launcher and this page changed.
Graphics ran in a private KWin session, never on a visible desktop.

## Builds and automated tests

| Test | Result |
|---|---|
| Complete test suite with game data, GCC 16.2, without the tests of the renderer's window (f) | PASS: 1,069 of 1,074; the same 4 SKIPPED as below. One FAIL in the test itself, `OpeningTown.IsNeverBlack`: it wanted to see a moment that is often too short, with 0.2.0 as well. Repaired, then 24 of 24 |
| Suite without game data, Clang, warnings as errors, without the tests of the renderer's window (f) | PASS |
| Download of the art pack from a local https server: complete, cancelled and continued, continued without support of the server, wrong checksum, missing file, lost connection, second launcher, running game (f) | PASS. UNVERIFIED: a server that goes silent, a disk that fills up meanwhile |
| Complete test suite with game data, GCC 16.2, without the tests of the renderer's window (e) | PASS: 1,053 of 1,057; the same 4 SKIPPED as below |
| After it, for the last two repairs: tests of mirror, pack, wide pages and renderer on software drivers and card (e) | PASS: 48; the two of X11 windows only on the card, because the software driver does not keep to the screen's rate |
| Complete test suite with game data, GCC 16.2, without the tests of the renderer's window (d) | PASS: 1,019 of 1,023; 4 SKIPPED: Turkish locale not installed, installer not given, a measurement of speed, one saved game without the staff for a test |
| The import from the real installer, run on its own (d) | PASS |
| Comparisons of the native functions with the original's machine code | part of the suite; what they cover is in the [port status](docs/port-status.md) |
| Every window opened in 184 ways, 41,176 combinations with something that is gone, then every action of the page (d) | PASS: no crash |
| Address and undefined behaviour sanitizers over long games, saves and page clicks (d) | PASS: no report in the last runs |
| Thread sanitizer over 14 games (d) | 716 reports of races; those that were looked at only touch numbers or pictures. Not all were judged |
| Complete test suite with game data and installer, GCC 16.2 (c) | PASS: 168 of 169; 1 SKIPPED (Turkish locale not installed) |
| Container build, GCC 14, Ubuntu 24.04 | PASS |
| Content gate, source archive and repository check tests (c) | PASS |
| Clang build with warnings as errors, here and on GitHub (c) | PASS |
| GitHub: GCC, Clang, address and undefined behaviour sanitizers, scripts and repository content (c) | PASS, without game data, so live tests are skipped there |

## Playing

| Test | Result |
|---|---|
| Main menu, options, load list, settings against the original under Wine | PASS: 0.000 % different pixels |
| City and restaurant pictures against Wine | 2 to 5.5 % different; attributed to random traffic, people and ingredients |
| Recorded click paths: menus, city, leasing, furniture, staff, recipes, statistics, campaign, computer pages, saves | PASS, run to the end |
| HD mirror against the game's own picture, every frame of these pages | PASS: 0 differences in over 7,000 frames |
| Clock against wall time at 1x, 2x, 4x, 8x and at 83, 16 and 8 ms per picture | PASS: within 0.04 % |
| 10 minutes at 1x, Enhanced, late save | PASS: no crash, 150 MB |
| 10 minutes at 8x, late save, through the turn of a game year, with autosaves | PASS: no crash, 168 MB at most |
| 10 minutes of random play at 4x at each of 800, 960, 1066, 1400 and 2234 columns | PASS |
| Wide recipes, statistics and computer page at 960, 1066, 1400 and 2234 columns with placeholder art: every window and gadget against the game at 800 columns (c) | PASS: 22,442 checks, with the city, rooms and dialogs |
| Tomatoes put on a pizza at eight places, stored positions against the game at 800 columns (c) | PASS at all four widths |
| 8 minutes of random play on all pages at 4x at each of these widths (c) | PASS: no crash |
| Campaign from start to end | UNVERIFIED |
| Suspend and resume, monitor change while playing | UNVERIFIED |

## Long games of the finished rewrite (d)

Played by a script without a window, where time jumps over waiting. `fbd9e0d`, new seeds. "Ended well" includes bankruptcies, which are part of the game.

| Games | Days | Ended well |
|---|---|---|
| 30: 10 missions, each won, lost and in debt | 73 | 30 |
| 1: campaign, 10 missions in a row | 10 | 1 |
| 50: 10 towns with 1 to 5 rivals | 100 | 50 |
| 27: 9 saved games with a user, 20 days alone, and saved and loaded all the time | 257 | 27 |
| 96: free games with 5 rivals | 530 | 96 |
| 1: 50 days, 147 to 175 MB of memory | 50 | 1 |
| 2: crime, debts | 14 | 2 |
| 24: rivals played through the client for language models, with a fake server | 124 | 24 |
| 29: a sample of all after the last change of the game (`a890416`) | 64 | 29 |

| Against the original | Result |
|---|---|
| 9 saved games exchanged in each direction, then played on | PASS: 18 of 18 |
| 161 values of the rules, 234 pairs of games | PASS: no difference. In two runs the original failed while quitting, the rewrite never |

## Saves

| Test | Result |
|---|---|
| Saves of the original loaded natively | PASS: 6 of 6 |
| Native saves loaded in the original under Wine | PASS: 5 of 5, clocks match |
| Process killed 12 times while saving | PASS: save and backup intact each time |
| Truncated save | PASS: refused with a message, the running game continues |
| Save folder inside the original game, or not writable | PASS: refused at the start |

## Pictures in long games (d)

Software Vulkan, a copy of a player's saved game, the whole town, pages and a restaurant, 22 minutes. The game's own drawing was the same in both.

| Test | Result |
|---|---|
| Pictures kept for the graphics card | 271,871 before the repair, 8,468 after it |
| 19 pages before and after the repair | PASS: identical |
| The card refuses pictures for 5 seconds | PASS: complete again one second later |
| Main menu after three starts, before and after | the original menu was seen every time, now never |
| Frames of a tour through menus, town, restaurant, statistics and recipes that showed an original although there is art for it, before and after loading ahead | 205 and 54; when the tour begins at once 280 and 47. All but 1 and 2 of them in the first 5 seconds, which begin with the loading picture |
| Pages of that tour that were seen without their art, before and after | 2 and 0; when it begins at once 3 and 0 |
| All art loaded after the start | 8 to 12 seconds, 1.2 GiB |
| Window minimized for 3 and 10 seconds in the menu, 4:3 and wide, Vulkan and OpenGL, also while art is being loaded | PASS: 14 runs, never black, no art loaded again |
| Graphics memory of the program on a GTX 1080 Ti, 2560x1440, through menus, town, restaurant and pages, Vulkan | 455 to 479 MiB at most; 2,300 MiB in `843becb` |
| Saved and new games opened, black or old first picture of the town | PASS: 0 of 80 starts on card and software, 0 of 40 with the AppImage on software; most starts before |
| Renderer on software Vulkan and OpenGL | PASS except pacing by vsync with `--x11`, which that driver refuses |
| 13 saved games played for 3 and for 10 days by the program before and after all names were changed | PASS: the same bytes |
| Guards on the page where they are hired | PASS: eight guards, each always with the same face; the save format and the game's chance are not touched |
| All tests of the renderer on software Vulkan and OpenGL (Mesa) | PASS: 84. The window's picture was upside down in OpenGL before |
| The same on a real card, for longer than 20 minutes | UNVERIFIED |

## Redrawn towns (e)

NVIDIA GTX 1080 Ti, 2560x1440, Vulkan unless a row says otherwise.

| Test | Result |
|---|---|
| All ten towns in the game, near and far, three of them also by night | PASS, looked at: no seams, nothing black, no original pictures except people |
| Graphics memory of the program over three rounds through all ten towns with every page and restaurants, by day and night | 566 MiB at most, the third round needs no more than the first; 698 MiB before large pictures got memory of their own |
| OpenGL, Berlin and Moscow | 552 MiB at most, looks the same |
| Classic, Berlin | 70 MiB, none of the art loaded |
| The computer page of all ten towns | PASS: wide. Rio's had black sides |
| Graphics cards without BC1 or BC7, AMD, Intel | UNVERIFIED on real hardware |

## Movement of the town (e)

A screen of 165 Hz in a private session, vsync, a busy computer, old and new by turns, three runs each. Uneven = more than 1 ms from the median.

| | Before | After |
|---|---|---|
| Near, still: new pictures of the town per second | 62 | 83, 154, 163 |
| Near, still: uneven intervals | 89 to 94 % | 25, 18, 10 % |
| Near, scrolling: from the mouse to the picture | 19 to 20 ms | 13.6, 11.1, 9.9 ms |
| Farthest zoom: new pictures of the town per second | 48 to 51 | 54 to 55; 83 once with less load |
| Drawing the town, near and far | 5.3 to 6.0 and 19 to 22 ms | 2.6 to 3.7 and 8.6 to 10.8 ms |
| Processor, near, still and scrolling, in seconds per second | 0.66 to 0.70 | 0.77 to 0.87 |
| OpenGL at 165 Hz | 131 to 145 per second | 160 per second, not fully even |
| 60, 144 and 240 Hz, vsync off, a limit of 60, a change of the rate while running, minimized and back | | PASS |
| A real monitor, adaptive sync | | UNVERIFIED |

## Language model as opponent (d)

| Test | Result |
|---|---|
| Fake server: no connection, silence, broken answers, wrong arguments, errors, stop during a request | PASS: the computer player of the game takes over |
| Without a model: computer players against those without this feature, 15 seeds, two saved games | PASS: same memory |
| A model with 35 billion parameters, 10 days: 6 games with one opponent, 2 with three | with one opponent about as good as the computer player, with three worse |
| One such game in the shipped program at 8x speed | PASS: no error |
| Claude Code and Codex with a real subscription, small models: the connection test, and one game of 3 days with each, 6 decisions in each game | PASS: no error. Too few to judge how well they play |
| The limit of a subscription is reached | PASS with a made-up program; UNVERIFIED with a real plan |
| Human player, other models, more than 10 days | UNVERIFIED |

## Display, input, sound

| Test | Result |
|---|---|
| Pictures at 16:10, 16:9, 21:9, 32:9, 5:4 and portrait, Vulkan and OpenGL | PASS, checked by eye; without an art pack bars on fixed screens, see KNOWN_ISSUES |
| Real pointer clicks at the sizes and scales in [COMPATIBILITY.md](COMPATIBILITY.md) | PASS: every position exact |
| Main menu at the right edge, 16:10 to 32:9, both renderers, with the local art pack (b) | PASS: pictures checked by eye, every click exact. One run failed while the art files were being replaced under it; 13 repeats passed |
| Character selection, free game, briefing, results, recipes, statistics, computer page in windows from 16:10 to 32:9, both renderers, with the local art pack (c) | PASS: no bars, pictures checked by eye, no difference between mirror and game; London's briefing and Berlin's computer page in the program, the other cities as pictures only |
| Real pointer clicks on these pages at 1920x1200, 2560x1440 (1.5x), 3440x1440, 5120x1440, 1920x1080 (1.25x), 1024x768, and Classic (c) | PASS: every position exact |
| Menu music against its file | PASS: correlation 1.000, no drift in 10 s |
| Chosen sound device removed while playing | PASS: continues on the default device |
| Graphics device loss (simulated), both renderers | PASS: window and picture come back |
| Edge scrolling, controller with real devices | UNVERIFIED |

## AppImage

Built with `build-in-container.sh`, bubblewrap, Ubuntu 24.04: 36 MB, and 921 MB for 0.2.0, which had the art pack inside; needs glibc 2.38 and GLIBCXX 3.4.32, baseline CPU.

| Test | Result |
|---|---|
| 0.2.1 and its art pack, new player: import, a game without the pack, one real click on the button with the file beside the AppImage, "Play", the redrawn town, "Remove" (f) | PASS |
| The button of 0.2.1 before the file was on GitHub (f) | PASS: reaches GitHub, says that the pictures are not there |
| The published 0.2.1, downloaded without a login: one click downloads the art pack from GitHub and installs it (f) | PASS: 34 s from the click to the installed pack; all files right. Cancelled at 120 MB, launcher closed and started again: continues there. UNVERIFIED: a slow or unstable connection |
| Update from 0.2.0 to 0.2.1: settings and save unchanged, the save loads without and with the pack (f) | PASS |
| The same save in 0.2.0 and in 0.2.1 with the pack, on the card, 1920x1080, three starts each (f) | PASS: of the 87 % of the picture that stand still, no pixel differs. The town is seen after 0.52 to 0.54 s and 0.54 to 0.55 s |
| 0.2.0, built from its tag: everything below that is marked (d), without a model of a real provider (e) | PASS; the trusted certificate was not tried on Debian |
| 0.2.0 on the card, 2560x1440, 165 Hz, Berlin, London, Moscow, restaurant, pages, Vulkan three times and OpenGL once (e) | PASS: 545 MiB at most, no warning in the log, 113 to 164 pictures per second on a busy computer |
| 0.2.0 from the start to the menu without FUSE, films skipped (e) | 4.4 s the first time, 3.2 s later |
| Clean Ubuntu 24.04 without network: import from the installer, verification without problems (d) | PASS |
| The same system, `fastfood2.exe` deleted: new game, save, load, save again; software OpenGL and Vulkan (d) | PASS |
| Update from 0.1.0: settings and old save unchanged, old save loads, new save written (d) | PASS |
| `--test-llm` over HTTP on Ubuntu 24.04, Fedora 45, Arch, openSUSE Tumbleweed, Debian 13 (d) | PASS |
| The same over HTTPS: untrusted certificate refused on all five; trusted one accepted on all but Debian, whose bare system has no `ca-certificates` (d) | PASS |
| Launcher page "Opponents", real clicks and keys (d) | PASS |
| Claude Code and Codex started from the AppImage, one real decision each (d) | PASS |
| Made-up programs in their place: found with a short `PATH`, environment without anything of the AppImage, none left when the game ends during a question, missing or not logged in is named (d) | PASS. When the game itself is killed with SIGKILL, the program goes on by itself |
| Clean Ubuntu 24.04 root file system: libraries resolve, `--version`, launcher starts offscreen | PASS |
| Launcher window on Wayland, private session | PASS, with the launcher and a stub game program |
| `--import-gog` with the supplied installer, no innoextract in `PATH`, fresh home | PASS: 4.8 s |
| `--verify-installation` afterwards | PASS: 52 files, 0 problems |
| Importing again | keeps the installation |
| `--skip-launcher`: original main menu appears, private Wayland session, Vulkan | PASS, checked in a screenshot |
| `--self-test` | 8 PASS, gameplay UNVERIFIED |
| Fresh home: wizard, file dialog, import, Play, all with real key presses and clicks | PASS |
| Then: launcher opens directly, new game, quick save, quit, start again, load | PASS: the same world |
| Both final images start and play, `-local` with 1093 replacement pictures (b) | PASS |
| Image with the art pack, fresh home: import, verification, every page at 2560x1440, 1105 replacement pictures (c) | PASS: no difference between mirror and game |
| The same image, Enhanced, 3840x2160 with vsync at 60 Hz, 8 s (c) | Vulkan 59.9 FPS, 1 % low 41.5; OpenGL 59.9, 1 % low 44.6 |
| Mounting through FUSE | BLOCKED: mounts are refused in the test session; `APPIMAGE_EXTRACT_AND_RUN=1` was used |
| Build with podman or docker | BLOCKED: not installed here |
| Image built directly on CachyOS | PASS with stub programs: needs glibc 2.43 and an x86-64-v3 CPU |

## Content gate against real files

Each file was planted on purpose; the originals never left `build/`.

| Planted | Result |
|---|---|
| `fastfood2.exe` in `usr/bin` | refused: hash, extension, path |
| `binkw32.dll` renamed to `usr/lib/libbink.so.1` | refused: hash, not ELF |
| `fastfood2.exe` appended to `pizza2-native` | refused: 32-bit Windows program inside |
| 8 MB of `main.pak` compiled into `pizza2-native`, complete build | refused, no image written |
| Art pack without `--with-art` | refused |
| Image with art and `-local` removed from its name | refused |

## Direct execution

Prototype measurements and kernel checks: [architecture-decisions.md, section 9](docs/architecture-decisions.md#9-evidence).
