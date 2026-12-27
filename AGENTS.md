# pizza2-native — working agreement

Native Linux x86-64 port of Pizza Connection 2 (GOG 1.004, `fastfood2.exe` sha256 `18cfd32e0ac5…9922fd`) for the user's own
copy. `goal.md` is the specification.

## Direction (2026-12-24)
True native port: the game is readable C++ in `src/sim` (`goal.md` section 0, `docs/architecture-decisions.md` decision 0; how: `docs/port-guide.md`).
The program contains and runs nothing of `fastfood2.exe`; the installer reads some data out of it once. Every function is proven against the original in
`tests/port`; update `docs/port-status.md` in the same change. No machine-translated code and no pasted decompiler output.

## Architecture in one paragraph
Objects have the layout of the original and lie below 4 GiB; functions that others look up by number keep the original's address as that number
(`src/runtime`, `src/port`). The game runs on its own threads; SDL, the GPU canvas and presentation run on the main thread, so presentation rate and
game logic are independent. The game draws 16-bit software surfaces; we mirror its draws on a GPU canvas so replacement art can be shown at higher
resolution without touching the game's state. Only the tests put the original program into memory and run its 32-bit code (`tests/original`): ctest's
`only_native_code` fails when `pizza2-native` contains any of that.

## Layout and ownership
| Path | Purpose |
|---|---|
| `src/core` | log, XDG paths, case-insensitive lookup, typed settings |
| `src/sim` | the game itself as native code; no dependencies |
| `src/llm` | a language model as boss of computer players (`sim/rival_mind.h`); the only place with a network |
| `src/port` | connects `src/sim` with the numbers of the original's functions, and with the system |
| `src/runtime` | memory below 4 GiB, functions by number, hooks, threads, waiting (`guest.h`) |
| `src/win32` | files, settings, window messages, sound device, time; with the names and numbers of Windows where the game uses them |
| `src/renderer` | `canvas.h` with Vulkan and OpenGL backends |
| `src/audio` | SDL3 mixer, the player for the game's sounds and music |
| `src/video` | Bink films through FFmpeg, with their sound and timing |
| `src/installer` | GOG import, manifests, validation, repair (`installer.h`) |
| `src/formats` | PAK/SPR/FNT/ANI/… readers |
| `src/launcher` | Qt 6 launcher and import wizard |
| `src/app` | `pizza2-native` entry point, presentation, input mapping, diagnostics |
| `tests/<module>` | GoogleTest; synthetic fixtures only |
| `tests/original` | loader, segment switch and Windows functions for the original program, only for `tests/port` and `with_original.py` |
| `.local/` | **ignored** original data, captures, decompile, generated art |
| `.references/` | **ignored, read-only** clones of our other repositories |

Edit only the files your task owns. Need a contract change in someone else's header? Message the owner or the lead.

## Hard rules
- Never commit or copy into tracked files: game executables, archives, art, sound, text, decompiler output, or art
  derived from them. Describe formats and addresses in your own words.
- The installer, `.local/extracted` and `.references` are read-only.
- Never use the default Wine prefix. Reference prefix: `.local/reference-prefix`.
- No fake results. A test that did not run is SKIPPED/UNVERIFIED, never PASS.
- Never display windows on the user's desktop during tests: use a private headless session (see `docs/testing.md`).
- Other sessions share this machine: start builds, game runs, tests and other heavy commands through `cpu-slot` (in
  `~/.local/bin`): `cpu-slot -n 4 ninja -C build/x -j4`, `cpu-slot timeout 240 CMD`
  (time limit inside, so that waiting does not count), software rendering `LP_NUM_THREADS=2 cpu-slot -n 2 CMD`. Commands of a
  few seconds need no slot. `cpu-slot --status` shows who holds them.

## Conventions
C++26, GCC and Clang, `-Wall -Wextra` clean. Namespace `pc2`. `snake_case` functions and variables, `PascalCase`
types, 4-space indent, `#pragma once`. No exceptions across module borders; return a value plus an error string.
Comment only what the code cannot say (invariants, original behaviour with its address). Each `src/<module>` is a
static library `pc2_<module>` with its own `CMakeLists.txt`, picked up automatically by the root file.
Use your own build directory: `cmake -G Ninja -S . -B build/<your-name>`.

## Reverse-engineering sources
- `.local/ghidra/decomp.c`: Ghidra pseudocode of every function (`//==== <address> <name> callers: …`);
  `.local/ghidra/index.txt`: function list. Names come from pc2fix's IDA database where it had them.
- zword (eval namespace `zword`): `path: "pizza2/fastfood2.exe"`. Its pseudocode loses track of ESP in this binary;
  trust its instruction bytes, callers and xrefs, and cross-check with Ghidra.
- Hindsight bank `OpenSource-Linux-Native-Projects` (recall with `bank_id`). Agents recall only; send durable
  findings to the lead in the final report, who writes them one at a time.
