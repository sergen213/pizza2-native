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
| binkw32 | 10 | films | nine native, `src/port/films.cpp` and `src/video`; the tenth, `BinkGetSummary`, is never called |

`dsound.dll` is not imported. The name `WS2_32.dll` is in the file, but no import descriptor refers to it.

The DLL itself is neither loaded nor required. `tests/port/compare_films.cpp` loads it to compare pictures, time and sound.
`binkw32.dll` 1.0t imports KERNEL32 (51), USER32 (27), GDI32 (12) and WINMM (10: nine `waveOut*` functions and
`timeGetTime`). It also contains the names `DDRAW.DLL`, `DSOUND.DLL` and `MSS32.DLL`, which it would load at run time
(inferred).

## Of the port

Run time:

| Library | Used by | Licence |
|---|---|---|
| SDL 3 | window, input, audio | zlib |
| Qt 6.5+ (Widgets, Svg, Concurrent) | launcher | LGPL-3.0 |
| FFmpeg 6.1+ (libavformat, libavcodec, libavutil) | films (`src/video`): Bink picture and sound decoders | LGPL-2.1+ |
| OpenSSL libcrypto | SHA-256 of game files and installer; MD5 for GOG's published checksums | Apache-2.0 |
| libcurl 7.87+ | connection to a language model (`src/llm`), only while one is switched on; download of the art pack, only after a click on its button | curl (like MIT) |
| zlib | asset tool and formats (`src/formats`) | zlib |
| libpng | replacement art | libpng-2.0 |
| libzstd 1.4+ | finished replacement art (`src/formats/blocks.cpp`) | BSD-3-Clause |
| Vulkan loader or OpenGL | renderer | system |
| innoextract 1.9 | child process, only for import and repair | zlib |

Build only: CMake 3.30, Ninja, pkg-config (finds FFmpeg), a C++26 compiler (GCC 14 or newer, or Clang), nlohmann-json 3.9+ (MIT, headers only: manifest, Heroic and Minigalaxy
files, language model), GoogleTest, Qt LinguistTools.

Only for `tools/art/bc7`, which makes the [art pack](packaging.md#the-art-pack): Convection Texture Tools (MIT), the BC7 and BC1 encoder. CMake downloads the
version with a fixed SHA-256 when `PC2_BUILD_ART_TOOL` is on. The game contains only our own decoder.

`scripts/install-deps.sh` holds the package names for Arch/CachyOS, Debian/Ubuntu and Fedora and installs what is missing.
Packages that the import, the films, the language model and the finished art need:

| | Arch, CachyOS | Debian, Ubuntu | Fedora |
|---|---|---|---|
| SHA-256 | `openssl` | `libssl-dev` | `openssl-devel` |
| JSON | `nlohmann-json` | `nlohmann-json3-dev` | `json-devel` |
| extractor | `innoextract` | `innoextract` | `innoextract` |
| finished art | `zstd` | `libzstd-dev` | `libzstd-devel` |
| films | `ffmpeg` | `libavformat-dev`, `libavcodec-dev`, `libavutil-dev` | `ffmpeg-free-devel` or `ffmpeg-devel` |
| language model | `curl` | `libcurl4-openssl-dev` | `libcurl-devel` |

innoextract is looked for beside the program, in `../libexec/pizza2-native` and `../lib/pizza2-native`, then in `PATH`. The
AppImage carries the official static build.

## Why these

* **FFmpeg** instead of an own Bink decoder: its decoder gives exactly the planes of the original DLL. The conversion to the game's
  colours is ours, because the DLL rounds in its own way; every pixel is equal. The AppImage carries a small LGPL build with only the
  Bink parts: three shared libraries of together 1.7 MB, which can be replaced ([packaging.md](packaging.md)).
* **innoextract as a program, not a library.** It has no library interface. As a process it can be killed at any time, and a
  crash on a damaged installer cannot take the launcher down.
* **OpenSSL** instead of own hash code: uses the CPU's SHA instructions (450 MB in 0.27 s) and is present on every
  distribution.
* **libcurl** for the language model: on every distribution, HTTPS included, and a request can be cancelled at any time. The AppImage
  carries a small build with only HTTP and HTTPS, because the one of Ubuntu needs twenty further libraries.
* **nlohmann-json** instead of an own parser: the files of other launchers are untrusted input.
