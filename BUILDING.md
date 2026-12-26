# Building

```sh
scripts/install-deps.sh          # Arch, CachyOS, Ubuntu, Debian, Fedora; --check only reports
scripts/build.sh                 # builds and tests build/linux-release
build/linux-release/src/launcher/pizza2-launcher
```

No game files are needed to build. The films need FFmpeg's libraries (libavformat, libavcodec, libavutil), the language model
needs libcurl; `install-deps.sh` installs them. Presets, options, distribution notes and what was tested: [docs/building.md](docs/building.md).

Tests that compare the native code with the original program need your own copy. **Without these two variables they skip
themselves, and `ctest` still reports "100% tests passed"**, so look at the list of tests that did not run:

```sh
export PC2_GAME_DIR=/path/to/the/imported/game    # the folder with fastfood2.exe
export PC2_SAVE_DIR=/path/to/saved/games          # some comparisons load saved games
ctest --test-dir build/linux-release -LE live -E '^renderer\.'   # quick tests only
```

An AppImage that runs on glibc 2.38 and newer (needs podman, docker or bubblewrap):

```sh
packaging/build-in-container.sh
packaging/smoke-test.sh dist/PizzaConnection2-Native-*-x86_64.AppImage
```

Contents, checks, licences and source code: [docs/packaging.md](docs/packaging.md).
