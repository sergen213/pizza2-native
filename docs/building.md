# Building

No game files are needed to build or to run the tests.

## Quick start

```sh
scripts/install-deps.sh          # shows what is missing, then installs it; --check only reports
scripts/build.sh                 # configure, build and test the linux-release preset
```

`scripts/build.sh --clang` uses Clang, `--preset linux-asan` and the other presets build diagnostic versions,
`--no-test` skips the tests. The same by hand:

```sh
cmake --preset linux-release
cmake --build --preset linux-release
ctest --preset linux-release --output-on-failure
```

| Preset | Use |
|---|---|
| `linux-release`, `linux-debug`, `linux-relwithdebinfo` | ordinary builds |
| `linux-asan` | AddressSanitizer and UndefinedBehaviorSanitizer, with a heap of the game that they can check; all quick tests pass. For the whole game see [testing.md](testing.md#sanitizers) |
| `linux-tsan` | finds races. Not usable for everything: tests that run the original program crash (`tests/original`, `tests/port`), and the launcher's tests report races inside the system's Qt, which is not built for it |
| `linux-profile` | optimised, with frame pointers for `perf` |

CMake options: `PC2_BUILD_TESTS` (on), `PC2_BUILD_LAUNCHER` (on, needs Qt), `PC2_WERROR` (off).

## Requirements

Linux on x86-64, CMake 3.30, Ninja, and a compiler with C++26 mode: GCC 14 or newer, or Clang. Libraries and licences:
[dependencies.md](dependencies.md).

| System | Notes |
|---|---|
| Arch, CachyOS | The repositories have no Vulkan Memory Allocator; the script puts the 3.3.0 header into `build/deps` |
| Ubuntu 24.04 | Qt 6.4 is too old for the launcher (6.5): build with `scripts/build.sh -- -DPC2_BUILD_LAUNCHER=OFF`, or everything with `packaging/build-in-container.sh`. g++-14 is a separate package. CMake is too old and SDL3 is missing: the script installs CMake 4.4.6 and builds SDL 3.4.18 in `build/deps` |
| Debian 13 | Everything is packaged |
| Fedora | Everything is packaged |

Downloads are pinned and checked by SHA-256. `scripts/build.sh` finds `build/deps` by itself; for plain CMake add
`-DCMAKE_PREFIX_PATH=$PWD/build/deps`. An ordinary build uses no network.

**What was tested:** the full `install-deps.sh` in a clean Ubuntu 24.04 root file system, followed by `build.sh` without
the launcher; `--check` and `--dry-run` on CachyOS. For Ubuntu 26.04 and Debian 13 the package names were compared with
the package indexes, for Fedora with its package database; the script was not run there.

## Tests that need more

- Tests that need the original game skip themselves without it. Which variables they read is in the test sources.
- Renderer tests need a private display session, see `scripts/headless.sh`. They skip without one.

## Install

```sh
cmake --install build/linux-release --prefix ~/.local
```

installs both programs, the menu entry, the icon and the licences. For a file to pass on, see
[packaging.md](packaging.md).
