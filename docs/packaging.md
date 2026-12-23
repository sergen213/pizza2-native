# Packaging

| Script in `packaging/` | Purpose |
|---|---|
| `build-appimage.sh` | AppImage from this machine's libraries |
| `build-in-container.sh` | the same inside Ubuntu 24.04: **the image to hand out** |
| `smoke-test.sh` | starts an image in a clean Ubuntu 24.04 |
| `content_gate.py` | refuses game files, art packs and anything unexpected |
| `bundle_runtime.py` | copies libraries, Qt plugins and their licence texts |
| `check_repository.py` | refuses game files, images, art packs and decompiler output among tracked and new files |
| `collect_sources.py` | packs and checks the source code of the bundled LGPL components |

Result: `dist/PizzaConnection2-Native-<version>-x86_64.AppImage` and `.sha256`. `<version>` is the CMake version on a
release tag, otherwise `<version>-dev.<commit>`, with `-dirty` for uncommitted changes.

## Contents

- `pizza2-launcher`, `pizza2-native`, menu entry, AppStream data, icon
- upstream's innoextract 1.9 binary, with boost, lzma, bzip2 and zlib linked in; it needs only glibc 2.6
- SDL3, Qt 6 with the Wayland, xcb and offscreen platforms, and what these need
- licence texts in `usr/share/licenses`; library versions in `usr/share/doc/pizza2-native/bundled-libraries.json`

Taken from the host: C and C++ runtime, GPU drivers and loaders, X11 and Wayland client libraries, audio, D-Bus,
fontconfig and freetype.

Without arguments, or with `--launcher`, the image starts the launcher. Any other first argument goes with all others
to `pizza2-native`. No library path is exported to child programs.

## Which image for whom

| Build | glibc | CPU | Use |
|---|---|---|---|
| Container | 2.38; the build fails above 2.39 | x86-64 | distribution |
| Directly on CachyOS | 2.43 or newer | x86-64-v3, because CachyOS packages need it | this computer |

`build-in-container.sh` uses podman, docker or bubblewrap, in this order. The bubblewrap path needs no daemon and no
root: it unpacks Ubuntu's base image below `build/container` and runs the same `container/setup-noble.sh`.

## Images with enhanced art

Public images contain no replacement art. Its scope is the user interface and the main menu.

```sh
packaging/build-appimage.sh --with-art DIR
```

copies a locally generated art pack to `usr/share/pizza2-native/art`. The art is derived from the game. The file name
gets `-local`, and such an image must never be published or shared. The gate refuses an art pack without this option
and refuses to accept the option for a file without `-local` in its name.

## Content gate

It runs on the directory and again on the finished image, and stops the build when a file

- is identical to an original game file (SHA-256; `original-files.sha256` holds hashes only, so CI needs no game),
- is not on the list of expected paths, or its content does not match its type (x86-64 ELF, text, project icon),
- has a game or media extension, is larger than 48 MiB, or takes the total above 320 MiB,
- is one of our programs and contains a 32-bit Windows program, a Bink movie or, when an extracted game is available, a
  sample from an original file.

Limit: art that was altered *and* compiled into one of our programs would not be recognised.
Refresh the hashes with `packaging/content_gate.py --write-hashes .local/extracted`.

## Releases

`.github/workflows/appimage.yml` builds a test image for every push to `main`. `release.yml` starts only by hand, from a
tag, with a typed confirmation, and waits for approval of the `release` environment. **That environment must be created
with required reviewers in the repository settings first; without them GitHub does not ask.** It creates a draft.

The release job needs a passed CI run, a passed content gate, release notes in `docs/release-notes/<tag>.md` without the
`DRAFT` line, and a complete source archive. It stops when one of them is missing.

## Licences and source code

`bundle_runtime.py` puts into the image:

- the notice of each library, and every text in Debian's `common-licenses` that a notice refers to
- notices for code compiled into our programs (`licences/compiled-in`) and for third-party code inside Qt and SDL
- `bundled-libraries.json` with name, version, licence and origin of each library. The licence of an Ubuntu library comes
  from `component-licences.json`; a library that is not in it stops the build
- `SOURCES.md`: exact source packages of the LGPL components, a written offer, and how to replace a library

```sh
packaging/collect_sources.py IMAGE.AppImage IMAGE-sources.tar
packaging/collect_sources.py --check IMAGE.AppImage IMAGE-sources.tar
```

The first command downloads those sources (Qt, GLib, the AppImage runtime with libfuse) and checks their hashes. Publish
the archive beside the image. Images built directly on Arch or Fedora are refused here, because they are for local use.

## Problems

| Symptom | Remedy |
|---|---|
| "Cannot mount AppImage" | Install fuse3, or set `APPIMAGE_EXTRACT_AND_RUN=1` |
| "version `GLIBC_…` not found" | The image was built directly on a newer system; use the container image |
| `modify_ldt` error | The kernel or a sandbox blocks it, see [architecture-decisions.md](architecture-decisions.md) |

Test results: [TEST_RESULTS.md](../TEST_RESULTS.md).
