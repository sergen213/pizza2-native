# Test results

PASS, FAIL, SKIPPED, BLOCKED or UNVERIFIED. A test that did not run is never PASS.

Machine: Ryzen 7 5700X3D, NVIDIA GTX 1080 Ti (580.196.11), CachyOS, Linux 7.4.0-2. Date: 2026-12-23. The sources were
under active development (commit `372a9de` with uncommitted changes), so **repeat everything on a release commit**.

## Builds and automated tests

| Test | Result |
|---|---|
| Snapshot without `src/app` and `src/mirror`, GCC 16.2 and `-Werror`, CachyOS | PASS: 101 tests, 0 failed, 4 skipped; renderer tests were left out |
| The same with Clang 23.1 | Tests: 101, 0 failed, 4 skipped. **Build with `-Werror`: FAIL**, unused constant in `src/win32/dsound.cpp`; reported |
| The same with GCC 14, Ubuntu 24.04, dependencies from `install-deps.sh`, without the launcher | PASS: 80 tests, 0 failed, 15 skipped (9 renderer, 3 without game data or installer, 2 as root, 1 locale) |
| Content gate unit tests | PASS: 13 |
| shellcheck, actionlint, desktop file and AppStream validation | PASS |
| The GitHub workflows themselves | UNVERIFIED, never run |

## AppImage

Built with `build-in-container.sh`, bubblewrap, Ubuntu 24.04: 33 MB, needs glibc 2.38 and GLIBCXX 3.4.32, baseline CPU.

| Test | Result |
|---|---|
| Clean Ubuntu 24.04 root file system: libraries resolve, `--version`, launcher starts offscreen | PASS |
| Launcher window on Wayland, private session | PASS, with the launcher and a stub game program |
| `--import-gog` with the supplied installer, no innoextract in `PATH`, fresh home | PASS: 4.8 s |
| `--verify-installation` afterwards | PASS: 52 files, 0 problems |
| Importing again | keeps the installation |
| `--skip-launcher`: original main menu appears, private Wayland session, Vulkan | PASS, checked in a screenshot |
| `--self-test` | 8 PASS, gameplay UNVERIFIED. An earlier build of the same day crashed here; fixed in the runtime |
| Import through the launcher's buttons | UNVERIFIED |
| Playing, saving, loading, restarting | UNVERIFIED |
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
