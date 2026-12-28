# Packaging

| Script in `packaging/` | Purpose |
|---|---|
| `build-appimage.sh` | AppImage from this machine's libraries |
| `build-in-container.sh` | the same inside Ubuntu 24.04: **the image to hand out** |
| `smoke-test.sh` | starts an image in a clean Ubuntu 24.04 |
| `make-art-pack.py` | makes and checks the separate file with the enhanced pictures |
| `content_gate.py` | refuses game files, unannounced art packs and anything unexpected |
| `bundle_runtime.py` | copies libraries, Qt plugins and their licence texts |
| `check_repository.py` | refuses game files, images, art packs and decompiler output among tracked and new files |
| `collect_sources.py` | packs and checks the source code of the bundled LGPL components |

Result: `dist/PizzaConnection2-Native-<version>-x86_64.AppImage` and `.sha256`. `<version>` is the CMake version on a
release tag, otherwise `<version>-dev.<commit>`, with `-dirty` for uncommitted changes. The enhanced pictures are not inside: they are
[a file of their own](#the-art-pack).

## Contents

- `pizza2-launcher`, `pizza2-native`, menu entry, AppStream data, icon
- upstream's innoextract 1.9 binary, with boost, lzma, bzip2 and zlib linked in; it needs only glibc 2.6
- FFmpeg 8.1.4 with nothing but its Bink reader and decoders, built as LGPL shared libraries
- libcurl 8.24.0 with nothing but HTTP and HTTPS, and Ubuntu's OpenSSL for it
- SDL3, Qt 6 with the Wayland, xcb and offscreen platforms, and what these need
- licence texts in `usr/share/licenses`; library versions in `usr/share/doc/pizza2-native/bundled-libraries.json`

Taken from the host: C and C++ runtime, GPU drivers and loaders, X11 and Wayland client libraries, audio, D-Bus,
fontconfig and freetype.

The C++ runtime of the host must offer GLIBCXX_3.4.32 (GCC 13 or newer).

For the download of the art pack and for `https://` addresses of a language model the certificates of the host are used, never some of our own: the program looks for the
files of Debian, Ubuntu and Arch, Fedora and RHEL, and openSUSE (`src/llm/http.cpp`). Without the host's package `ca-certificates`
every `https://` address is refused, so the art pack has to be downloaded by hand.

Without arguments, or with `--launcher`, the image starts the launcher. Any other first argument goes with all others
to `pizza2-native`. No library path is exported to child programs.

## Which image for whom

| Build | glibc | CPU | Use |
|---|---|---|---|
| Container | 2.38; the build fails above 2.39 | x86-64 | distribution |
| Directly on CachyOS | 2.43 or newer | x86-64-v3, because CachyOS packages need it | this computer |

`build-in-container.sh` uses podman, docker or bubblewrap, in this order. The bubblewrap path needs no daemon and no
root: it unpacks Ubuntu's base image below `build/container` and runs the same `container/setup-noble.sh`.

The container compiles with GCC 14, which is older than the compiler of most development computers. Code that builds there can
still fail here, so build the image after larger changes.

## Checking an image

```sh
packaging/smoke-test.sh IMAGE.AppImage                                    # clean Ubuntu 24.04, without a game
packaging/content_gate.py --originals .local/extracted IMAGE.AppImage     # also searches our programs for pieces of the game
```

The container cannot see `.local/extracted` in a separate worktree; there the build only compares hashes, and the second command
has to be run by hand. The game itself is checked with your own copy on a private display:

```sh
export APPIMAGE_EXTRACT_AND_RUN=1
IMAGE.AppImage --data-dir T/data --config-dir T/config --import-gog setup_pizza_connection_2_….exe
scripts/headless.sh IMAGE.AppImage --data-dir T/data --config-dir T/config --skip-launcher --windowed --script FILE --output T/pictures
```

The game must also start after `fastfood2.exe` is deleted from the imported copy, and continue a game that an older image saved.

The connection to a language model is checked without a model, with the server of the tests:

```sh
build/linux-release/tests/llm/fake_llm_server 18434 good &
IMAGE.AppImage --test-llm 127.0.0.1:18434
```

For `https://`, put a TLS proxy with a certificate of your own in front of it. A self-signed certificate must be refused; one whose
authority was added to the trusted ones of the system (`update-ca-certificates` or `update-ca-trust`) must be accepted.

`src/app/script.h` lists the commands of a script; `scripts/path-to-script.py scripts/reference/paths/boot.json` makes one that shows
the opening films and the main menu.

## The art pack

The enhanced pictures are derived from the game, so they are not in the repository, not under the GPL, and always come with
`licences/art-notice.txt`. The owner of the project decided on 2026-12-28 that they are a separate download; the images of 0.1.0 and 0.2.0 had them
inside.

```sh
.local/art/venv/bin/python tools/art/art.py ship .local/art/ship      # large backgrounds at 3x instead of 4x
cmake -S . -B build/port -DPC2_BUILD_ART_TOOL=ON && cmake --build build/port --target pc2-art-bc7
build/port/tools/art/bc7/pc2-art-bc7 --report .local/art/ship-bc7.txt .local/art/ship .local/art/ship-bc7   # for the graphics card
packaging/make-art-pack.py .local/art/ship-bc7 --number 2 --out .local/art/release
packaging/make-art-pack.py --check .local/art/release/PizzaConnection2-Native-Art-2.tar
```

The number belongs to the pictures, not to the program. **Every change of the pictures needs a new number; a published file is never replaced**, because the
programs that are out there know its address, size and SHA-256. Pack 1 has the pictures of 0.2.0: 3574 files, 888463360 bytes, SHA-256
`aa44991c1c332915c9c7fad49da5419c0fde17bd0c148b7ec9269c6176db33af`. The program knows its pack from `src/installer/art_pack.h`; the script prints size
and SHA-256 for it. A release with the same pictures leaves that header alone and does not upload the pack again. So the release that has the pack must
stay: for pack 1 this is v0.2.1.

The file is an uncompressed ustar archive (the pictures in it are compressed already) with fixed order, owner and time: the same pictures always give the same
bytes. `index.json` comes last and has the number as `"pack"`. The script refuses a file that breaks this form, lacks a picture of the index, has one
that the index does not name, or breaks a rule of the content gate for art.

`pc2-art-bc7` makes BC7 blocks with all mipmap levels out of the PNG files and compresses them with zstd; the grounds of the ten cities become BC1
(`docs/mirror.md`, "City ground"). With four threads it takes 25 minutes. The report has a line for each picture, the worst first after `sort -n`: decibels, worst block, size, file. A picture below
`--least` decibels (36, for grounds 30) stays a PNG file. Look at the worst ones beside the PNG files before a release. A pack of PNG files can still be
packaged; it needs four times as much memory on the card.

The program looks for the pack in `~/.local/share/pizza2-native/art`, then beside itself in `../share/pizza2-native/art`. An image with the
pictures inside is still possible, for example for a computer without internet; it gets `-with-art` in its name:

```sh
packaging/build-in-container.sh --with-art .local/art/ship-bc7
```

The gate accepts an art folder in an image only with `--art`, and in it only PNG, `.bc7` and `.bc1` files, the index and the notice.

## Content gate

It runs on the directory and again on the finished image, and stops the build when a file

- is identical to an original game file (SHA-256; `original-files.sha256` holds hashes only, so CI needs no game),
- is not on the list of expected paths, or its content does not match its type (x86-64 ELF, text, project icon),
- has a game or media extension, is larger than 48 MiB, or takes the total above 320 MiB (1200 MiB with art: the ten grounds alone have about 370 MB),
- is one of our programs and contains a 32-bit Windows program, a Bink movie or, when an extracted game is available, a
  sample from an original file.

Limit: art that was altered *and* compiled into one of our programs would not be recognised.
Refresh the hashes with `packaging/content_gate.py --write-hashes .local/extracted`.

## Releases

`.github/workflows/appimage.yml` builds a test image for every push to `main`. `release.yml` starts only by hand, from a
tag, with a typed confirmation, and waits for approval of the `release` environment. **That environment must be created
with required reviewers in the repository settings first; without them GitHub does not ask.** It creates a draft
with the image and its sources. A release can also be built on the owner's computer, checked with `content_gate.py` and
`collect_sources.py --check`, and published with `gh release create`.

GitHub does not have the pictures, so a release with a **new** art pack needs one more step: upload `PizzaConnection2-Native-Art-<number>.tar` and its
`.sha256` to the draft (`gh release upload TAG FILES`) before it is published. Its size and SHA-256 must be those in
`src/installer/art_pack.h` of the tag, and the tag must be the one in the address there. Otherwise the button in the launcher fails.

The release job needs a passed CI run, a passed content gate, release notes in `docs/release-notes/<tag>.md` without the
`DRAFT` line, and a complete source archive. It stops when one of them is missing.

## Licences and source code

`bundle_runtime.py` puts into the image:

- the notice of each library, and every text in Debian's `common-licenses` that a notice refers to
- notices for code compiled into our programs (`licences/compiled-in`) and for third-party code inside Qt and SDL
- `bundled-libraries.json` with name, version, licence and origin of each library. The licence of an Ubuntu library comes
  from `component-licences.json`; a library that is not in it stops the build
- `SOURCES.md`: exact source packages of the LGPL components, a written offer, and how to replace a library

FFmpeg is LGPL-2.1-or-later because it is configured without `--enable-gpl` and `--enable-nonfree`; `setup-noble.sh` stops when its
`configure` reports anything else. The options are in `usr/share/licenses/ffmpeg/configuration.txt`, so that the same build can be repeated.
Another film format needs its reader and decoder added there.

```sh
packaging/collect_sources.py IMAGE.AppImage IMAGE-sources.tar
packaging/collect_sources.py --check IMAGE.AppImage IMAGE-sources.tar
```

The first command downloads those sources (Qt, FFmpeg, GLib, the AppImage runtime with libfuse) and checks their hashes. When a
server does not answer it tries the `mirrors` of `sources.json`. Publish the archive beside the image. Images built directly on Arch or Fedora are refused here, because they are for local use.

## Problems

| Symptom | Remedy |
|---|---|
| "Cannot mount AppImage" | Install fuse3, or set `APPIMAGE_EXTRACT_AND_RUN=1` |
| "version `GLIBC_…` not found" | The image was built directly on a newer system; use the container image |
| "error adding trust anchors from file" with an `https://` model | Install the package `ca-certificates` |
| "SSL certificate problem" with an `https://` model | The certificate of the server is self-signed or its authority is unknown to this system. Add the authority to the trusted ones of the system |

Test results: [TEST_RESULTS.md](../TEST_RESULTS.md).
