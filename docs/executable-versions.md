# Executable versions and startup

Addresses are virtual addresses in the GOG 1.004 image (no relocations, image base 0x400000). "Verified" means the
instruction bytes were read; anything else is marked.

## 1. GOG 1.004 (the supported build)

| Property | Value |
|---|---|
| File | `fastfood2.exe`, 1 568 768 bytes |
| sha256 | `18cfd32e0ac5d6d98162ec016e058a2b51808d9ca49ebee933ce3166ff9922fd` |
| md5 | `5ab1f27a0204385b0810998a5e57f2fa` |
| Version resource | 1.0.0.1, original file name `Pizza2.exe`, language 0x407 (German) |
| PE | PE32 i386, GUI, subsystem 4.0, linked 2000-12-15 03:20:54 UTC, image 0x18E000, entry 0x54FCD4 |
| Stack / heap | reserve 0x100000 / commit 0x1000 each |
| Relocations | none: must be mapped at 0x400000 |
| Toolchain | Visual C++ 6, static single-image CRT (multithreaded: `__beginthread`, per-thread data through TLS) |
| Version evidence | window title `'%s'    Version:%2.3f` with 1.004 (0x404849..0x404861); `FAST FOOD TYCOON II.VER` = `Version=1.004` |
| Imports | KERNEL32, USER32, GDI32, comdlg32, ADVAPI32, ole32, WINMM (`timeGetTime`), DDRAW, COMCTL32 #17, binkw32 |

`dsound.dll` is not imported; DirectSound comes through `CoCreateInstance` (0x53EDEA).

## 2. Startup in execution order

| # | Where | What happens |
|---|---|---|
| 1 | 0x54FCD4 CRT start | `GetVersion`, `HeapCreate(NO_SERIALIZE=0 when multithreaded, 0x1000, 0)`, TLS, `GetStartupInfoA`, handles, `GetCommandLineA`, environment, code page |
| 2 | 0x403D9A | `srand(timeGetTime())` for the main thread |
| 3 | 0x403DB6 | quit event 0x57C0D8 = `CreateEventA(0, manual=1, 0, 0)`; frame event 0x57C5AC = `CreateEventA(0, auto, 0, 0)`; critical section 0x57B788 |
| 4 | 0x403E29 | `RegisterClassA`: name "Pizza Connection 2", **style 0**, WndProc 0x525270, arrow cursor, black stock brush |
| 5 | 0x406A90 | options from the registry (section 3) |
| 6 | 0x403E46 | path of the executable from `GetCommandLineA` (section 4) |
| 7 | 0x403FDF | `chdir(exe directory)`; `mkdir Save`, `chdir Save`, `mkdir Games`, `Menu`, `Piz`, `chdir ..` |
| 8 | 0x40404F | command line split into 0x57B7A0 (never read: **the game has no command line options**) |
| 9 | 0x404500 | two resource managers and their `resources\*.pak` files (section 5) |
| 10 | 0x5145A0 | `language.ldf` |
| 11 | 0x40413A | window thread 0x4047B0; WinMain polls 0x57C5D4 with `Sleep(5)` |
| 12 | 0x404196, 0x4041B1 | `s2000_s.bik`, then intro number `rand() % 7` |
| 13 | 0x404251.. | loading picture, 0x4E64C0 / 0x4EA440 load the iso data, `Names_<lang>.txt` |
| 14 | 0x4043E0 | main menu loop 0x4052C0 until the quit event is set |
| 15 | 0x404373 | options written back (0x406CD0), objects freed, return 0 to the CRT, `exit` |

There is no CD check. The drive letter at 0x57C5C4 is never set to anything but 0, so the CD fallback path
`%c:\resources\%s` (0x4044B0) formats to an **empty string**, and `%c:\menuclass.dll` (0x404227) is never read.

`printf`-like calls to 0x48E0A0 go to a stub (`ret`), so all startup error texts are silent.

## 3. Registry

`HKEY_LOCAL_MACHINE\SOFTWARE\Software2000\Pizza Connection 2`, opened with
`RegOpenKeyExA(…, 0, KEY_READ|KEY_WRITE = 0x2001F)`; `RegCreateKeyA` if that fails (0x4031D4, 0x4031E1).

| Value | Type | Size | Memory |
|---|---|---|---|
| `Options` | REG_BINARY | 0x164 | 0x57B8A8 |
| `Sound` | REG_BINARY | 0x10 | 0x575090 |

Reading (0x403200) calls `RegQueryValueExA` twice: first with data NULL and size 0, which must succeed and return
the size, then with the buffer. A missing value must return a non-zero error. There is no size or version check:
`Options` of any length is copied (at most 0x164 bytes). The dword at +0 is set to 0x3EE on writing (0x406D21) and
never checked on reading.

Written with `RegSetValueExA` on normal exit and when the sound page, options page, free-game page or character page
is closed (callers of 0x406CD0: 0x403D90, 0x4A1250, 0x4C7F30, 0x4CC640, 0x4C75A0).

Defaults when `Options` is missing (0x406AAD..0x406BA3); every other byte is 0:

| Offset | Default | Meaning |
|---|---|---|
| +0x90, +0x94..+0xA0 | random | character: +0x90 in 0..1, then four parts |
| +0xBC, +0xC4, +0xC8 | 1 | free-game switches (+0xC0 = 0) |
| +0xD0 | 6 | free-game value |
| +0xD4..+0xE8 | 100 ×6 | per-opponent value |
| +0x104, +0x108 | 1, 1 | per-opponent flag (the other four are 0) |
| +0x120 / +0x124 | 250 / 11 | free-game start values |
| +0x128..+0x130 | −1 ×3 | free-game goals |
| +0x134 | 3 | graphics detail, copied to the iso engine at +0x2BF48 (0x4042AD) |
| +0x148 | 5 | autosave interval (−1 = off), see `save-compatibility.md` |
| +0x14C | 0 | autosave counter |
| +0x150 | 4 | number of autosave slots |
| +0x154 | 0 | next autosave slot |
| +0x160 | 0 | inverts right-button scrolling (0x57BA08) |

`Sound` default from `.data`: 1, 10000, 5000, 5000 (dwords).

## 4. Command line and working directory

The program directory is taken from `GetCommandLineA`, not from `GetModuleFileNameA`. If the string starts with `"`,
the text up to the next `"` is used; otherwise the whole string is used, arguments included. It is then cut after the
last `\` or `:`. The native host must therefore return a **quoted** Windows path, for example
`"C:\PizzaConnection2\fastfood2.exe"`. The executable is opened with `fopen(…, "rb")` and 64 bytes are read; the
result is not used.

`chdir` calls `SetCurrentDirectoryA` and then `GetCurrentDirectoryA(0x105, …)`; both must return non-zero. It then
calls `SetEnvironmentVariableA("=C:", dir)`. A failed `mkdir` is ignored.

The program directory (with trailing `\`) stays in 0x57C278 and is used for `resources\` and the iso maps
(0x4EB167, 0x4EB5C0, 0x4EB658). Everything else is opened relative to the current directory.

## 5. Files probed

`GetFileAttributesA("<dir>resources\<name>")` must return a value other than −1 without the directory bit 0x10. If it
fails, `GetFileAttributesA("")` follows and must return −1.

| Manager | Archives in order | Loose extensions (relative to cwd) |
|---|---|---|
| 0x57C5D8 | `update.pak`, `main.pak`, `movie.pak`, PE resource `SPRITERESOURCE` of type `RESOURCEFILES` | `sprites\` spr ani; `fonts\` fnt; `pictures\` tga pcx; `daten\` tab ini bin; `movies\` bik; `update\` txt |
| 0x57C5DC | `iso.pak` | `Isodaten\` spr ani db idx, `Backgrounds\` tga pcx, `Isokarten\` iso |

Lookup (0x402290) tries the archives first; a loose file is used only when no archive has the name (the flag at
+0x1AB8 that reverses this is set to 0). Movies are opened with `CreateFileA(GENERIC_READ, FILE_SHARE_READ,
OPEN_EXISTING, 0x80)` on the archive plus `SetFilePointer` (0x4025E0); the handle goes to Bink.

## 6. Window and message thread (0x4047B0)

1. `CreateWindowExA(0x40000, "Pizza Connection 2", same, style, …)`.
   Full screen (0x563860 = 1, default): style 0x90000000, position 0,0, size `GetSystemMetrics(0)` ×
   `GetSystemMetrics(1)`. Windowed (0x563860 = 0): style 0x80CA0000, position from the rectangle 0x573D38, outer size
   800×600, so the client area is smaller than 800×600 unless the host corrects it.
2. `SetWindowTextA`, `ShowWindow(1)`, `SetForegroundWindow`, `UpdateWindow`, `InitCommonControls`, `UpdateWindow`,
   `SetFocus`.
3. Sound object, DirectDraw (0x537C40), then the menu object (0x523100), which does
   `SetWindowLongA(hwnd, GWL_USERDATA, object)` (0x52330E) and creates the named event `mousesetevent`
   (manual, initially set).
4. 0x57C5D4 = 1 releases WinMain; `srand(timeGetTime())` for this thread.
5. Loop until 0x57C480: `PeekMessageA(PM_NOREMOVE)`; if non-zero `GetMessageA` (0 ends the loop),
   `TranslateMessage`, `DispatchMessageA`; otherwise `WaitMessage`.
6. `DestroyWindow`, `UnregisterClassA`.

Before step 3 `GetWindowLongA` returns 0 and every message goes to `DefWindowProcA`, except that WndProc always
stores the wParam of `WM_ACTIVATEAPP` in 0x584504 (0x525287).

## 7. What the native user32/kernel32 must get right

| Call | Requirement |
|---|---|
| `WM_ACTIVATEAPP` (0x1C) | **Must be delivered with wParam 1.** 0x584504 starts at 0 and only this message sets it. While it is 0 nothing is presented (0x5244F5) and the back buffer cannot be locked (0x538FAB). The simulation does not stop on 0. With wParam 1 the game calls `SetDisplayMode(800, 600, 16)` and restores surfaces (0x53A110) |
| `CreateWindowExA` | must not return NULL: WinMain would continue with null objects |
| `CreateThread` / `ResumeThread` | `_beginthread` uses CREATE_SUSPENDED and requires `ResumeThread` ≠ −1. Stack size 0 = 1 MB from the PE header. The returned handle is waited on only by the sound thread |
| TLS | the CRT keeps `rand()` state per thread; each `CreateThread` thread needs its own TLS slots |
| `CreateEventA` | manual and auto reset must be exact. The quit event is polled from every thread and never reset |
| `WaitForSingleObject` | 0 = signalled, 0x102 = timeout. 0x5391B2 compares with 0x102 exactly, others test for 0 |
| `WaitForMultipleObjects(2, …, FALSE, 20)` | 0 = quit; anything else is a frame. Index order matters |
| Critical sections | recursive; the wrapper writes the owner after entering (0x401320) |
| `PeekMessageA` / `WaitMessage` | per-thread queue. A message posted from another guest thread must wake `WaitMessage`; if a message is already queued it must not block |
| `PostMessageA(hwnd, 0x400, 0, hcursor)` | cursor changes run on the window thread. 0x527D10 waits up to 500 ms for `mousesetevent` and repeats until it is set |
| `SetClassLongA(hwnd, −12, cursor)`, `SetCursor` | system cursor. NULL hides it during right-button scrolling and movies |
| `LoadCursorA(0, 0x7F00 / 0x7F02)` | arrow / hourglass; the value only has to be a stable non-zero handle |
| `BeginPaint` / `GetUpdateRect` | `BeginPaint` must validate the window or WM_PAINT repeats for ever |
| `ClientToScreen`, `SetCursorPos` | see `input-analysis.md`: right-button scrolling recentres the cursor on every move |
| `GetWindowRect(GetDesktopWindow())` | read after `SetDisplayMode`; gives the surface size 800×600 (0x537C40) |
| `timeGetTime` | milliseconds, monotonic, 1 ms resolution |
| `RegQueryValueExA` | size query with NULL data, see section 3 |
| `GetFileAttributesA("")` | −1 |
| `GetDateFormatA(0x800, 1, …)`, `GetTimeFormatA(0x800, 2, …)` | non-empty text; used for autosave names and the save list |
| `FindResourceA(0, "SpriteResource", "RESOURCEFILES")` | names compare case-insensitively |
| `GetSaveFileNameA` | return 0. Only a developer dialog uses it: Shift + right click in windowed mode (0x524AC8, 0x524F99) |

### Exit

* Alt+F4 and Alt+X reach the game as `WM_SYSKEYDOWN` and set the quit event through the menu callback
  (0x40652A) or directly (0x526037).
* `WM_CLOSE` calls `DestroyWindow`; `WM_DESTROY` sets the quit event and posts `WM_QUIT` (0x52528F). No confirmation
  and no save.
* The menu loop sees the event within 10 ms (0x40537C), frees the main objects and returns; `EnterMainMenu` sets
  0x57C480 and the process ends through the CRT `exit`. The window thread can still be blocked in `WaitMessage`: the
  host must not wait for it.

### Threads

| Thread | Entry | Lifetime | `rand()` seed |
|---|---|---|---|
| main (WinMain) | 0x403D90 | process | `timeGetTime()` |
| window | 0x4047B0 | process | `timeGetTime()` |
| timer (iso rendering, entity logic) | 0x4039C0 → 0x403C50 | per game | 1, then `timeGetTime()` at the first ambient sound (0x546FD0) |
| world clock | 0x4DD2D0 → 0x4DD300 | per game | 1 |
| computer players | 0x4F6DA0 → 0x4F7090 | per game | `timeGetTime()` |
| sound streaming | 0x5427B0 → 0x5428C0 | process | 1 |

## 8. Other builds

### GOG (verified from the public build manifests)

[Build list](https://content-system.gog.com/products/1175067557/os/windows/builds?generation=2). All three builds
list the **same** `fastfood2.exe` (md5 above), the same `FAST FOOD TYCOON II.VER` and the same `binkw32.dll`.

| Build | Date | Store version | Languages |
|---|---|---|---|
| 49776585092270050 | 2017-01-03 | 1.004 | en |
| 49857001519743320 | 2017-01-31 | 1.004 (1.006 DE) | de, en |
| 51199057373375775 | 2018-05-09 | same, hotfix | de, en |

"1.006 DE" is a store label for the German data, not another executable. Comparing every file of the manifests, German
and English differ in five game files; each language is identical in all builds that carry it:

| File | English md5, size | German md5, size |
|---|---|---|
| `language.ldf` | `e71d891c4f6011d74524c06ce27fd2b0`, 123 641 | `ae584dd03425295524f0687b49716e50`, 132 828 |
| `main.pak` | `f31eb58193a59d1aefad01b3433ba48a`, 50 439 167 | `66df7d79cfc970726e3807bed3cc0442`, 50 429 859 |
| `movie.pak` | `06b05a33d002d9dba9d7988043fcb115`, 143 582 272 | `9b093a70cbf19f3b86834d3a84535535`, 157 178 708 |
| `sound.pak` | `b869b064136fab20619e00c11c5b93d4`, 101 793 940 | `4b837b6ca081c3d865ce82a7b6f1cda9`, 102 889 732 |
| `update.pak` | `da5b4d9e2018c5b9f8e6556a00d115aa`, 245 120 | `604523d080a449817e19886011099fc5`, 235 576 |

`iso.pak` is the same in both languages.

One set of addresses and hooks therefore covers these GOG builds. Identify the program by the executable hash and the
language by `language.ldf`; never by the store version.

### Others (not examined, no file available)

| Build | What is known | Source |
|---|---|---|
| Steam, app 599000 | depots 599001 (English) and 599002 (German) | [SteamDB](https://steamdb.info/app/599000/depots) |
| | pc2fix writes to a Steam folder and its fixed addresses match our file, so the code is probably the same (inferred) | `.references/pc2fix/pc2fix.vcxproj:47` |
| Retail 1.0, German 2000, English 2001 | `PIZZA2.EXE` with CD check | [GameCopyWorld](https://gamecopyworld.com/games/pc_pizza_connection_2.shtml), unverified |
| Retail US "Fast Food Tycoon 2" | the digital release is said to be based on it; the VER file name agrees | [PCGamingWiki](https://www.pcgamingwiki.com/wiki/Fast_Food_Tycoon_2) |

Policy: accept only the sha256 above. Refuse any other file with its hash and size in the message, because every hook
and patch uses fixed addresses. A Steam file with the same hash works without changes.
