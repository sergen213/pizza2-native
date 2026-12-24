# pizza2-native — working agreement

Native Linux x86-64 host for the user's own copy of Pizza Connection 2 (GOG 1.004, `fastfood2.exe`
sha256 `18cfd32e0ac5…9922fd`). `goal.md` is the specification.

## Direction (2026-12-24)
True native port: rewrite the game as readable C++ in `src/sim` until `fastfood2.exe` is not needed any more (`goal.md` section 0,
`docs/architecture-decisions.md` decision 0; how: `docs/port-guide.md`). Bridge each part with `src/port`, prove it against the original in `tests/port`, and
update `docs/port-status.md` in the same change. No machine-translated code and no pasted decompiler output. Until it is finished, say
plainly that the original program still runs.

## Architecture in one paragraph (while original code still runs)
`fastfood2.exe` is a 1.5 MB VC6 PE32 with no relocations. We map it at 0x400000 inside our 64-bit process and run
its code directly through a 32-bit code segment (`src/runtime`). Everything it imports (kernel32, user32, gdi32,
ddraw, DirectSound through COM, …) is native C++ in `src/win32`. No Wine, no Proton, no recompiled game code in the
repository. The guest runs on its own threads; SDL, the GPU canvas and presentation run on the main thread, so
presentation rate and guest logic are independent. The game draws 16-bit software surfaces; we mirror its draws on a
GPU canvas so replacement art can be shown at higher resolution without touching guest state.

## Layout and ownership
| Path | Purpose |
|---|---|
| `src/core` | log, XDG paths, case-insensitive lookup, typed settings |
| `src/sim` | the game itself as native code; no dependencies |
| `src/port` | puts `src/sim` in the place of the original's functions |
| `src/runtime` | guest memory, PE loader, thunks, threads, hooks (`guest.h`) |
| `src/win32` | native implementations of the imported APIs |
| `src/renderer` | `canvas.h` with Vulkan and OpenGL backends |
| `src/audio` | SDL3 mixer, the player for the game's sounds and music |
| `src/video` | Bink films through FFmpeg, with their sound and timing |
| `src/installer` | GOG import, manifests, validation, repair (`installer.h`) |
| `src/formats` | PAK/SPR/FNT/ANI/… readers |
| `src/launcher` | Qt 6 launcher and import wizard |
| `src/app` | `pizza2-native` entry point, presentation, input mapping, diagnostics |
| `tests/<module>` | GoogleTest; synthetic fixtures only |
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
