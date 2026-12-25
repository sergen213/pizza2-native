# Architecture decisions

Each entry: decision, reasons, alternatives, consequences. Measurements are from this machine (Ryzen 7 5700X3D, Linux
7.4.0-2-cachyos, GCC 16.2) on 2026-12-23 unless a line says otherwise. How each fact was checked is in
[section 9](#9-evidence).

## 0. Rewrite the game as native source code (2026-12-24, replaces decision 1)

**Decision.** The game becomes a true native port: its logic is rewritten as readable C++, and the finished program plays without
`fastfood2.exe` and `binkw32.dll`. Decided by the owner; the rule is section 0 of `goal.md`.

**How.**

- `src/sim` holds the game itself. It knows neither the runtime nor addresses of the original.
- `src/port` puts it in the place of the original's functions while the rest of the original still runs, so the game stays
  playable. Data that original code still reads stays at its original address and layout.
- A function counts as proven when a test ran the original's code and the native code with the same inputs and found the same results
  (`tests/port`). `SessionOptions::native_code = false` starts the game with the original's functions only.
- What is done and what is missing: [port-status.md](port-status.md).

**Texts of the game.** They belong to the game and are never in this repository. All 2,361 phrases that the player reads come from the file
`language.ldf` of the installation. A language is nothing but another file with the same phrases under the same numbers, so native code
names a phrase by its number (`src/sim/texts.h`) and every language works. The original finds phrases through global pointers of its own; `src/port/texts.cpp` sets them
as long as original code runs. Only 196 words are in the program itself: what its authors left in the layouts of the windows and what
the windows' code replaces. The program also holds an archive of pictures and the table of the kinds of furniture. The installer reads all
three once from the user's own program (`installer::program_content()`), when a game is imported or registered, into
`program-content.bin` in the data directory. As long as the
program is there, every start of the game reads them again and renews the file; without the program the file is enough. The program is the same in every language, so one file
serves all installations.

**Not accepted.** Machine-translated code, pasted decompiler output, stubs, guessed rules.

**Consequences.** Until the last original function is replaced, the original program still runs and decision 1 describes how. After
that the loader, the 32-bit code segment and `src/win32` leave the finished program. Whether reconstructed code may be
published is the owner's decision.

### Start, loops, input and pictures

How the finished program will start without `fastfood2.exe`, and what already works this way while the original still runs.

| | The game (`src/sim`) | Behind an interface |
|---|---|---|
| Start and end | `run_program()`: options, archives, texts, opening films, animations of the maps, main menu, end | `ProgramPorts`: folders, settings (the registry of Windows, now a file), the thread and the window |
| Window | `run_window()` creates sound, screen, window system and portraits on a thread of its own, then handles the messages | `win32::open_window()`, `handle_message()`; later the host's own window |
| Main menu | `run_main_menu()` opens the page that `MenuPage` names | opening a page, by address until all windows are native |
| A game | `run_game()`: `create_game()`, a saved game or `begin_new_game()`, the loop, the end | `GameStartPorts`: parts that are still original |
| Waiting | the loops only ask whether the program ends | `game::wait_in_main_menu()`, `game::wait_in_game()`: they wait for input, but not longer than a picture, and run quick saving and loading |
| Input | `MenuSystem::receive()` gets messages with the numbers of Windows; `game_event()` and `small_map_event()` say what the game does with keys and clicks | the messages come from `src/app` as before |
| Pictures | `Surface::draw_on_screen()`, `show()`, `show_part()`; `MenuSystem::present()` | `ScreenHost`: one picture in memory to draw on, and the news that it is complete |

**Decision.** DirectDraw, the message queue, the window procedure and the registry are not rewritten: the host takes their place. The
game only knows the full screen. The original's second way, a window of Windows with GDI, its change between the two, lost
surfaces and clipping by other windows are gone.

**The host keeps two pictures:** the one that the game draws on and a copy of what was shown last. The game changes parts of its picture
between two frames, and the mirror (decision 4) recognises the shown one by its address.

**Callers.** `timing.cpp` and `input.cpp` recognise original code by its return address. Native code has no such address, so it says what it
wants by calling a function of `src/game/internal.h`. The lists stay for the original functions that are left and for
`native_code = false`. The hook on "set mouse" (0x527E20) still knows the two calls while the map is dragged (0x489745 and 0x48961B) by their
address: whoever rewrites 0x4894D0 has to leave these two calls out, because the pointer is locked during a drag.

**In the end** `main()` calls `run_program()`, `src/port` disappears, `ProgramPorts`, `GameStartPorts` and `ScreenHost` are
implemented by the host, and events carry functions instead of addresses. The next section is the way there.

### The game without fastfood2.exe

`pizza2-native --without-program` starts the game with nothing of `fastfood2.exe` in memory; the file does not have to be there. This is how the
finished program works, and until then it shows what is still missing: a call of a function that is not native ends the game with a message
that names the function, who called it, and the native functions on the way there.

**A function is a number.** Native code, tables of windows and objects still name many functions by their address in the original. Without the program
these addresses are only numbers: `replace_function()` puts a native function behind a number, `guest::call()` and `thiscall()` look it up and call it
directly. There is no 32-bit code, no segment and no loader, and nothing in `src/sim` or in the tables of `src/port` has to know which way the game
was started. Calls by number are replaced by direct calls area by area; each one that goes makes the table smaller, and none has to go before the game runs.

| What the original had | Without it |
|---|---|
| Its code (0x401000-0x55BFFF) and constants | Closed memory. Reading them is a fault that names the address. Constants are in the source |
| Its variables (0x563000-0x586D37) | Memory at the same addresses, empty but for the first values in `src/port/without_program.cpp`. They move into the native objects that own them when no code asks for them by address |
| Tables of imports and classes | The few entries that native code looks up: a table in the same file |
| Constructors before `WinMain` | `create_globals()`: five locks and two lists |
| C library | `src/port/library.cpp`: memory, files and streams, `sprintf`, threads. Only what native code still calls by number |
| An archive, the kinds of furniture, 196 texts | `program-content.bin` in the data directory, kept by the installer (`installer::program_content()`) |
| Heap, stacks | `src/runtime/memory.cpp` as before: objects keep 32-bit pointers, so all game memory lies below 4 GiB. Threads have a small stack there for arguments and results that are passed by address |

Saved games and settings go through the same functions of `src/win32` in both ways and are the same files.

**What stays of the lower layers.** `src/runtime`: memory below 4 GiB, threads with their numbers, events and waiting, the table of functions. Not
needed without the program: `loader.cpp`, `switch.S`, segments, patches. `src/win32`: files (the game's directory with the player's own files over it, saves that are
replaced only when they are complete), settings, the window's messages, sound output, time, text conversion. Not needed: DirectDraw, DirectSound, windows' and
C library's start-up functions.

**Wide view, timing, saves, recorder.** Two ways, both without knowledge in `src/sim`:

- *Watch or replace a whole function:* `guest::hook()` on its number, as before. It works for native functions because calls by number find the hook
  first. A native function that somebody watches has to be called by number, or through a `Seam` (`src/port/drawing.cpp`), which calls directly as long as nobody watches.
- *Change something inside of a function:* the native function calls a function of `src/game/internal.h`, for example `draw_window_skin()`,
  `draw_room_ground()`, `decoration_chance()`, `merges_only_moves()`, `wait_in_game()`. The patches of the original's instructions call the same functions as long as the original runs.

**Checks.** `compare_without_program` compares every first value, table, phrase number and the kept content with the program.
`scripts/remaining-calls.py` lists every number that native code still uses and whether a native function stands behind it;
with `--program fastfood2.exe` it lists values that native code reads from the program and that have no first value.

## 1. Run the user's original executable directly on the CPU

**Decision.** `fastfood2.exe` is mapped at its fixed base 0x400000 inside a 64-bit Linux process and its code runs on
the CPU through a 32-bit code segment. A far return enters 32-bit code (`CS` = 0x23), a far jump leaves it
(`CS` = 0x33). `FS` points at the guest's thread block through a descriptor installed with `modify_ldt`. Every imported
Windows function is a stub that switches to 64-bit code and calls a native C++ function.

**Reasons.**

- The behaviour of the game *is* the original code. Simulation, AI, economy, random numbers and save format need no
  reconstruction, and x87 results are identical because the same instructions run on the same kind of CPU.
- The program is small and self-contained: 1.5 MB, no relocations (so it must be at 0x400000), ten imported DLLs,
  one DirectDraw interface version.
- A guest to host round trip costs about 62 ns. Ten thousand Windows calls per second would cost 0.6 ms.
- Host code shares the address space: a guest pointer is a host pointer below 4 GiB. No copying at the border.

**Limits.**

| Limit | Effect |
|---|---|
| Only x86-64 CPUs | No ARM build without an emulator |
| Kernel needs `CONFIG_MODIFY_LDT_SYSCALL` | On in all kernels checked: Arch, CachyOS, SteamOS 3.10, Ubuntu 24.04, Debian 13, Fedora rawhide |
| Sandboxes that filter `modify_ldt` | Flatpak returns `EPERM` unless the app has `--allow=multiarch`. Docker's and Podman's default filters allow it |
| `ia32_emulation=0` on the kernel command line | **Does not matter.** It stops 32-bit programs and `int 0x80`, but the 32-bit user segment stays. Tested in a virtual machine |
| x87 transcendental functions | Bits are the CPU's own. `fsin`, `fpatan` and `fyl2x` (6 instructions in the file) may differ in the last bit between AMD and Intel, as they do on Windows |
| x87 control word | Linux starts threads with 64-bit precision, Windows with 53-bit. The runtime must load 0x27F for guest code, or results differ |
| Address space | The host must stay out of 0x400000 to 0x58E000 and the guest heap: position-independent executable |

**Alternatives considered.**

| Alternative | For | Against | Verdict |
|---|---|---|---|
| **Reimplementation** of the engine in C++ | Portable, readable, free of the original program | About 3,000 functions of game logic to reconstruct. openpizza2 has worked on this with names for all of them and, by its own roadmap of 2026-11-18, simulates one customer at a time. Every deviation is a gameplay bug that is hard to see | Rejected: years of work for a result that would be less faithful |
| **Static translation** to x86-64 on the user's computer | Portable to other CPUs in principle; code can be optimised; no segment switch | Indirect calls and jump tables must all be found; x87 with 53-bit precision has to be emulated on SSE or kept; a translator is a product of its own. openpizza2's experiment with pcrecomp lifted 9,275 functions to 101 MB of C, with exception handling left out, and needs a compiler. It did reach the main menu, so the approach is possible | Rejected: same fidelity at much higher cost. The best candidate if ARM is ever needed |
| **Interpreter or JIT** (Unicorn, box86, FEX, own) | Works on ARM; full control over the guest | An interpreter is 10 to 100 times slower *(hypothesis, not measured)*; a good JIT is a large dependency, and Unicorn is GPL-2.0. On x86-64 it only imitates what the CPU does anyway | Rejected for x86-64 |
| **32-bit host process** | No mode switches, usual tool support | Needs 32-bit SDL, Qt, Mesa and NVIDIA drivers on every computer; distributions are removing them | Rejected |
| **Wine or Proton** | Works today, more or less | Excluded by the project goal; would keep the 83 ms picture and the wrapper problems | Rejected |

**Consequences.** No game code is in this repository, not even translated code. The game cannot start without the
user's own executable. Executables are accepted by hash, because hooks use fixed addresses.

## 2. Implement the Windows interfaces natively, only as far as the game uses them

`src/win32` implements the functions that the executable imports, and the COM methods that it calls. An unknown call is
logged by name and is a bug, not something to guess at. Alternative: port Wine's DLLs. Rejected: they expect Wine's
server, loader and window system, and they are LGPL code of several hundred thousand lines for about 170 functions.

Films were the exception until 2026-12-24: `binkw32.dll` ran as guest code. Now `src/port/films.cpp` offers its functions to the
game and `src/video` decodes with FFmpeg. Compared with the DLL: all pixels equal in 2,981 pictures, pictures at most 7 ms apart,
the sound equal and not shifted.

## 3. The guest has its own threads; presentation belongs to the main thread

The simulation runs in four guest threads on wall time and never counts frames
([timing-analysis.md](timing-analysis.md)). SDL video, the GPU and presentation stay on the main thread, which shows the
last complete picture at the display's rate. A slow display cannot slow the game, and a fast one does not speed it up.
Alternative: present inside `Flip` as the original did. Rejected: it ties the display to the 83 ms picture timer.

## 4. Mirror the game's drawing on the GPU

The game draws with its own CPU code into 16-bit surfaces. The runtime lets it do so, because the game reads those
pixels back. In parallel the drawing calls are recorded and repeated on a GPU canvas, where replacement art can appear
in higher resolution. In Classic mode the game's own surface is shown. Alternatives: scaling the final picture only
(kept as the fallback, no new detail); replacing files in the archives (sizes are fixed by the engine).

## 5. Vulkan first, OpenGL as fallback, behind one small canvas

`src/renderer/canvas.h` knows textures, rectangles and presentation, nothing else. Both backends share shaders and
placement code. Alternatives: SDL's 2D renderer (no control over colour keys, palettes and frame timing);
the renderers of our other projects (3D engines, see [reusable-components.md](reusable-components.md)).

## 6. Import with innoextract, never by running the installer

The GOG installer is an Inno Setup archive. innoextract 1.9 reads it completely (`--test` passed for the supplied file,
also with the binary that goes into the AppImage). It runs as a child process, so a crash or a cancel is harmless.
Alternatives: link its code (it has no library interface); write a reader (LZMA, several header versions; no benefit).

## 7. Qt 6 launcher as a separate program

Import, repair, settings and saves need ordinary widgets, file dialogs, translations and accessibility. The launcher is
its own process, so the game carries no Qt. Alternatives: Dear ImGui (no accessibility, no native file dialogs); GTK
(our other launchers and their packaging use Qt).

## 8. AppImage as the distributed format

One file without installation, no root rights, and no filter on `modify_ldt`. Flatpak would need
`--allow=multiarch` and a file-access exception for the installer; it can follow. Details:
[packaging.md](packaging.md).

## 9. Evidence

| Claim | How it was checked | Result |
|---|---|---|
| Cost of a round trip | Prototype: enter 32-bit code, read `FS:[0x18]`, one x87 load, return; 1,000,000 times, 6 runs | 60.9 to 65.9 ns (62.5 ns in the first measurement). It has no register save beyond the ABI and no argument handling, so real calls cost more |
| Works with `ia32_emulation=0` | Same kernel image in QEMU/KVM, booted with and without the option; prototype and a 32-bit ELF program as test | Prototype: both runs correct, 61.2 ns. 32-bit ELF: runs without the option, `Exec format error` with it |
| Why it works | `arch/x86/kernel/cpu/common.c`: `GDT_ENTRY_DEFAULT_USER32_CS` is set for every 64-bit kernel; `ia32_enabled()` guards only the system call entries and the ELF loader | Read in the Linux master branch |
| Kernel options | Configuration files of the packages: Arch `linux`, SteamOS `linux-neptune-618` 6.18.53.valve1, Ubuntu 6.8.0-163, Debian 6.12.117, Fedora rawhide; the running CachyOS kernel | `CONFIG_MODIFY_LDT_SYSCALL=y`, `CONFIG_IA32_EMULATION=y`, not disabled by default, in all six |
| Flatpak | `common/flatpak-run.c`: `modify_ldt` gets `EPERM` inside `if (!multiarch)` | Read in the main branch; not run, Flatpak is not installed here |
| Docker, Podman | Default seccomp profiles list `modify_ldt` as allowed | Read; not run |
| Same x87 bits | One routine with `fdiv`, `fsqrt`, `fsin`, `fpatan`, `fyl2x`, chained 1,000,000 times with control word 0x27F: in a 32-bit process and through the segment | Final value and running hash identical |
| Instruction counts | `objdump` over the executable: `fsin` 1, `fpatan` 2, `fyl2x` 3, `fsqrt` 10, `fldcw` 4 | A linear disassembly; hidden code may exist |
| Security modules, gVisor, CET shadow stacks | – | UNVERIFIED |
