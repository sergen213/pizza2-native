# Reusable components

What the repositories in [github-research.md](github-research.md) offer for this project, and what we do with it.
Paths are inside the named repository at the named commit.

**Licences.** This project is GPL-3.0. `hotrod-native` and `golazo99` are GPL-3.0 as well, so their code may be copied
with its notices. All others marked SA are "all rights reserved" by the same owner: code may be copied from them only
when he agrees to publish it under GPL-3.0. Rewriting an idea needs no permission. MIT code keeps its notice in
[THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md).

**Decision** column: *adapted* = our own file follows its design; *data* = the file itself is included; *reference* =
read for facts or approach; *rejected* = looked suitable and is not.

## Platform and rendering

| Component | Repository, commit, file | Licence | Purpose | Dependencies | Adaptation needed | Decision |
|---|---|---|---|---|---|---|
| Canvas fit | hotrod-native `1900dc56` `src/render/canvas.{h,cpp}` | GPL-3.0 | Largest centred rectangle of a given aspect ratio; canvas to window mapping used by drawing and by input | glm | Drop glm; our canvas is 16-bit RGB565 content, not menu quads | reference for `src/renderer` |
| Renderer behind one interface | hotrod-native `1900dc56` `src/render/renderer.h`, `src/render_vk`, `src/render_gl` | GPL-3.0 | OpenGL 4.5 and Vulkan 1.3 behind one contract | glm, volk, SDL3 | Its contract is 3D meshes and lights; we need textured rectangles | reference; whole renderer rejected as far too large |
| Swap of backend at run time | hotrod-native `1900dc56` `src/render/swappable_renderer.*` | GPL-3.0 | Keeps CPU copies so that a lost device or a changed setting does not lose resources | the renderer above | The guest's surfaces already are the CPU copy | rejected, not needed |
| Window modes and displays | hotrod-native `1900dc56` `src/platform/platform.*` | GPL-3.0 | SDL3 window, display list, borderless and fullscreen | SDL3 | None beyond names | reference |
| Frame limiter | golazo99 `78052d0f` `renderer/include/f99/renderer/frame_pacer.hpp` | GPL-3.0 | Even deadlines: sleep, then spin the last 1.5 ms; no catch-up burst after a stall | none | None; spinning costs CPU time, so test on battery | suitable as it is for `fps_limit` and `background_fps` |
| Input bits from the original | worldcup98-native `568a634e` `input/` | SA | Pad words exactly as the original read them | SDL3 | Different game | rejected; the principle (deliver what the original API would) is followed |

## Installation and files

| Component | Repository, commit, file | Licence | Purpose | Dependencies | Adaptation needed | Decision |
|---|---|---|---|---|---|---|
| Inno Setup import | citroen-c4-robot-linux `c05095e9` `tools/import_assets.py` | SA | innoextract with staging, process-group cancel, hash check | Python, innoextract | Rewrite in C++, no Python at run time | reference for `src/installer` |
| Import with staging | joan-native `8709901d` `src/install/install.cpp` | SA | `<id>.staging`, marker file, `rename(2)` into place | nlohmann-json | Ours checks a manifest per file | reference |
| innoextract limits | ikv-linux `047bd84b` `src/launcher_extraction.cpp` | SA | Deadline, byte and file-count limits around innoextract | Qt | The importer is free of Qt | reference |
| Upstream innoextract 1.9 binary | kabus22-linux `2b30b166` `packaging/helper-innoextract/PROVENANCE.txt` | zlib and others | Recorded origin, signature check and hashes; needs only glibc 2.6 | none (boost, lzma, bzip2, zlib linked in) | Downloaded and hash-checked at packaging time instead of stored in Git | adapted: `packaging/build-appimage.sh` |
| Case-insensitive lookup | hotrod-native `1900dc56` `src/core/vfs.*` | GPL-3.0 | Windows paths on a case-sensitive file system, with overlays | miniz | We need only the lookup | reference; own version in `src/core/paths.cpp` |
| Settings that keep unknown keys | golazo99 `78052d0f` `config/` | GPL-3.0 | Typed INI settings shared by launcher and game | none | Different keys | reference; own version in `src/core/config.cpp` |

## Diagnostics and tests

| Component | Repository, commit, file | Licence | Purpose | Dependencies | Adaptation needed | Decision |
|---|---|---|---|---|---|---|
| Self-test scenarios | openunderworld `467400c2` `src/app/game/SelfTest.cpp`, hotrod-native `src/devtools/selftest.cpp` | SA / GPL-3.0 | JSON steps with assertions, JSON result | nlohmann-json | Steps must drive guest input and read guest memory | reference |
| Input record and replay | toyota-trafik-oyunu `52d51466` `src/app/diagnostics.cpp` | SA | Text recording of input per tick | none | Our guest runs on wall time, so a replay is not deterministic by itself | reference |
| Frame pacing check | kabus22-linux `2b30b166` `tools/check_frame_pacing.py` | SA | Runs a generated program for a fixed number of frames | Python | Needs our `--benchmark` output | reference |
| Performance report rules | golazo99 `78052d0f` `docs/PERFORMANCE.md` | GPL-3.0 | Definitions of average, 1 % low and queued frames | – | – | adapted in [PERFORMANCE.md](../PERFORMANCE.md) |

## Build and packaging

| Component | Repository, commit, file | Licence | Purpose | Dependencies | Adaptation needed | Decision |
|---|---|---|---|---|---|---|
| Container recipe | openunderworld `467400c2` `packaging/appimage/{Containerfile,build-in-container.sh}` | SA | Ubuntu 24.04, GCC 14, pinned SDL3 3.4.18 and official Qt 6.8.3 | podman or docker | Added a rootless bubblewrap path; no FFmpeg | adapted: `packaging/container`, `packaging/build-in-container.sh` (rewritten, pins kept) |
| AppImage build | openunderworld `packaging/appimage/build-appimage.sh`, hotrod-native `scripts/build-appimage.sh` | SA / GPL-3.0 | Pinned tools, RUNPATH, glibc floor | linuxdeploy | linuxdeploy replaced by `bundle_runtime.py`, which also records the source and licence of each library | adapted (rewritten) |
| Payload allow list | golazo99 `78052d0f` `packaging/check-payload.py` | GPL-3.0 | Refuses every file that nobody reviewed | Python | Extended by hashes of the original files, extension and size rules and a search inside our executables | adapted: `packaging/content_gate.py` |
| Notices per library | golazo99 `packaging/bundle-notices.py`, citroen-c4-robot-linux `packaging/runtime_bundle.py` | GPL-3.0 / SA | Licence text and version from the owning package | pacman, dpkg | Added rpm and hand-installed prefixes | adapted: `packaging/bundle_runtime.py` |
| Dependency script | citroen-c4-robot-linux `scripts/install-deps.sh` | SA | apt, dnf and pacman, SDL3 fallback build | – | Detection per package, alternatives, `--check` | adapted: `scripts/install-deps.sh` |
| AppImage runtime licences | joan-native `8709901d` `packaging/appimage/runtime-licenses/*` | MIT, LGPL-2.1, BSD, zlib | Texts for the static parts of the AppImage runtime | – | None | data: `packaging/licences/appimage-runtime/` |

## Outside projects

| Component | Source | Licence | Purpose | Adaptation needed | Decision |
|---|---|---|---|---|---|
| Hook addresses | pc2fix `f1ad4484` `main.cpp`, `types.h` | MIT | Timer, clock and window addresses | All checked against our executable | facts used, no code copied |
| Function names | pc2fix `idapro/*.idc` | MIT | About 1,800 function and data names, C library included | Imported into the private Ghidra project | reference |
| Widescreen addresses | Jodkas-Patch `544a1b9b` `docs/WIDESCREEN_DE.md`, `CAMERA_BOUNDS_DE.md` | MIT | Camera, culling and clipping addresses for 1920×1080 | Confirm each one; other sizes were not tested there | reference |
| Function names and formats | openpizza2 `3c006252` | **none** | 3,029 names, save schema | – | facts only; copying is not allowed |
