# Dependencies

## Of the original program

| Library | Functions | Used for | In the port |
|---|---|---|---|
| KERNEL32 | 95 | files, threads, events, heap, C runtime | native, `src/win32` |
| USER32 | 49 | window, messages, cursor, `GetAsyncKeyState` | native |
| GDI32 | 8 | `BitBlt`, `CreateDIBSection` | native |
| ADVAPI32 | 5 | registry | native |
| ole32 | 3 | `CoCreateInstance` (0x53EDEA) for DirectSound | native |
| DDRAW | 1 | `DirectDrawCreate` | native |
| WINMM | 1 | `timeGetTime` | native |
| comdlg32 | 1 | `GetSaveFileNameA`, developer dialog | native |
| COMCTL32 | 1 (ordinal 17, `InitCommonControls`) | | native |
| binkw32 | 10 | videos | the user's own DLL, see below |

`dsound.dll` is not imported. The name `WS2_32.dll` is in the file, but no import descriptor refers to it.

`binkw32.dll` 1.0t itself imports KERNEL32 (51), USER32 (27), GDI32 (12) and WINMM (10: nine `waveOut*` functions and
`timeGetTime`). It also contains the names `DDRAW.DLL`, `DSOUND.DLL` and `MSS32.DLL`, which it would load at run time
(inferred).

## Of the port

Run time:

| Library | Used by | Licence |
|---|---|---|
| SDL 3 | window, input, audio | zlib |
| Qt 6.5+ (Widgets, Svg, Concurrent) | launcher | LGPL-3.0 |
| OpenSSL libcrypto | SHA-256 of game files and installer; MD5 for GOG's published checksums | Apache-2.0 |
| zlib | asset tool and formats (`src/formats`) | zlib |
| libpng | replacement art | libpng-2.0 |
| Vulkan loader or OpenGL | renderer | system |
| innoextract 1.9 | child process, only for import and repair | zlib |

Build only: CMake 3.30, Ninja, a C++26 compiler, nlohmann-json 3.9+ (MIT, headers only: manifest, Heroic and Minigalaxy
files), GoogleTest, Qt LinguistTools.

`scripts/install-deps.sh` holds the package names for Arch/CachyOS, Debian/Ubuntu and Fedora and installs what is missing.
Packages the import code needs:

| | Arch, CachyOS | Debian, Ubuntu | Fedora |
|---|---|---|---|
| SHA-256 | `openssl` | `libssl-dev` | `openssl-devel` |
| JSON | `nlohmann-json` | `nlohmann-json3-dev` | `json-devel` |
| extractor | `innoextract` | `innoextract` | `innoextract` |

innoextract is looked for beside the program, in `../libexec/pizza2-native` and `../lib/pizza2-native`, then in `PATH`. The
AppImage carries the official static build.

## Why these

* **innoextract as a program, not a library.** It has no library interface. As a process it can be killed at any time, and a
  crash on a damaged installer cannot take the launcher down.
* **OpenSSL** instead of own hash code: uses the CPU's SHA instructions (450 MB in 0.27 s) and is present on every
  distribution.
* **nlohmann-json** instead of an own parser: the files of other launchers are untrusted input.
