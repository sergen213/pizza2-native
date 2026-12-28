# Third-party notices

pizza2-native is licensed under GPL-3.0 (see `LICENSE`). The source code contains no part of
*Pizza Connection 2*, and neither does the AppImage of a release. The separate art pack, `PizzaConnection2-Native-Art-<number>.tar`, contains
replacement art, which is **not** under the GPL:

> Redrawn and extended versions of pictures of the game: the interface, the backgrounds, the ground of the towns and what stands and drives in them,
> made with GPT Image 2, Kandinsky ImageSR 2.0 and Real-ESRGAN.
> The rights in the originals belong to their owners. Full notice: `NOTICE.txt` in the pack, `packaging/licences/art-notice.txt`
> in the source code. Versions 0.1.0 and 0.2.0 had these pictures inside the AppImage.

## Compiled into the programs

| Component | Licence |
|---|---|
| [nlohmann/json](https://github.com/nlohmann/json) | MIT, © Niels Lohmann. Parts: © Björn Hoehrmann (MIT), © Florian Loitsch (MIT), © The Abseil Authors (Apache-2.0), © Evan Nemerson (CC0-1.0) |
| [Vulkan Memory Allocator](https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator) | MIT, © Advanced Micro Devices, Inc. |

## Shared libraries

| Component | Licence |
|---|---|
| [SDL 3](https://www.libsdl.org/) | zlib |
| [Qt 6](https://www.qt.io/) (Widgets, Svg, Concurrent) | LGPL-3.0; third-party parts are listed in `usr/share/licenses/qt/THIRD-PARTY.txt` |
| [FFmpeg](https://ffmpeg.org/) (libavformat, libavcodec, libavutil), for the films | LGPL-2.1-or-later. The AppImage carries a build with only the Bink reader and decoders; how it was configured is in `usr/share/licenses/ffmpeg/configuration.txt` |
| [GLib](https://gitlab.gnome.org/GNOME/glib) (needed by Qt) | LGPL-2.1-or-later |
| [OpenSSL](https://www.openssl.org/) (libcrypto; libssl for libcurl) | Apache-2.0 |
| [curl](https://curl.se/) (libcurl), © Daniel Stenberg and many contributors, for the connection to a language model and the download of the art pack | curl (like MIT). The AppImage carries a build with only HTTP and HTTPS, which needs nothing but OpenSSL |
| [zlib](https://zlib.net/) | zlib |
| [libpng](http://www.libpng.org/) | libpng-2.0 |
| [Zstandard](https://facebook.github.io/zstd/) (libzstd), © Meta Platforms, Inc. and affiliates | BSD-3-Clause |

The AppImage also contains libraries that these need. Each one is listed with version and licence in
`usr/share/doc/pizza2-native/bundled-libraries.json`; the texts are in `usr/share/licenses`. `SOURCES.md` in the same
directory names the source code of the LGPL components and contains the offer to provide it. Full notices for the code
compiled in are in `packaging/licences/compiled-in`.

## Separate programs in the AppImage

| Component | Licence |
|---|---|
| [innoextract 1.9](https://constexpr.org/innoextract/), © Daniel Scharrer | zlib; contains Boost (BSL-1.0), liblzma (public domain), bzip2, zlib and libstdc++ (GPL-3.0 with runtime exception) |
| [AppImage runtime](https://github.com/AppImage/type2-runtime) 20251108 | MIT; contains libfuse (LGPL-2.1), squashfuse (BSD-2-Clause), musl (MIT), zstd (BSD-3-Clause), zlib, mimalloc (MIT) |

## Only for making the art pack

| Component | Licence |
|---|---|
| [Convection Texture Tools](https://github.com/elasota/ConvectionKernels), © Eric Lasota: the BC7 encoder of `tools/art/bc7`, in no program of ours that is handed out | MIT |
| [Kandinsky ImageSR 2.0](https://huggingface.co/kandinskylab/Kandinsky-ImageSR-2.0), © 2026 kandinskylab, © 2026 gen-ai-team: redrew the towns. Neither the model nor its code is handed out | MIT; its image decoder comes from [FLUX.1 schnell](https://huggingface.co/black-forest-labs/FLUX.1-schnell), © Black Forest Labs, Apache-2.0 |
| [Real-ESRGAN](https://github.com/xinntao/Real-ESRGAN), © Xintao Wang: templates and enlarged pictures. Neither the model nor its code is handed out | BSD-3-Clause |

## MIT licence text (nlohmann/json, Vulkan Memory Allocator)

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
documentation files (the "Software"), to deal in the Software without restriction, including without limitation the
rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit
persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the
Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

## Knowledge, no code

Addresses and names were cross-checked with [pc2fix](https://github.com/mallgrab/pc2fix) (MIT, © mallgrab) and
[Jodkas Patch](https://github.com/JoDka22/Pizza-Connection-2-Jodkas-Patch) (MIT).
