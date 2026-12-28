#!/usr/bin/env bash
# Turns a plain Ubuntu 24.04 into the build environment of the distributed AppImage (glibc 2.39, GCC 14).
# Run as root by the Containerfile and by build-in-container.sh. SDL3, CMake and Qt come from upstream because
# 24.04 has none or older ones, FFmpeg because it builds it with dozens of further libraries; every download is pinned by SHA-256.
set -euo pipefail
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
apt-get install -y -qq --no-install-recommends \
    build-essential g++-14 ninja-build git pkg-config python3 curl ca-certificates p7zip-full file \
    desktop-file-utils appstream librsvg2-bin libgtest-dev nlohmann-json3-dev libssl-dev zlib1g-dev libpng-dev libzstd-dev \
    glslc glslang-tools spirv-tools libvulkan-dev libvulkan-memory-allocator-dev libegl-dev libgl-dev libgles-dev \
    libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev libxss-dev libxtst-dev \
    libxkbcommon-dev libxkbcommon-x11-dev libwayland-dev wayland-protocols libdecor-0-dev libdrm-dev libgbm-dev \
    libasound2-dev libpulse-dev libpipewire-0.3-dev libudev-dev libdbus-1-dev libusb-1.0-0-dev \
    libfontconfig1 libfreetype6 libglib2.0-0t64 libxcb-cursor0 libxcb-icccm4 libxcb-image0 libxcb-keysyms1 \
    libxcb-randr0 libxcb-render-util0 libxcb-shape0 libxcb-sync1 libxcb-xfixes0 libxcb-xinerama0 libxcb-xkb1 \
    libxcb-util1 libwayland-cursor0 libwayland-egl1

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"
get() { curl --fail --silent --show-error --location --proto '=https' --retry 3 -o "$3" "$1"; echo "$2  $3" | sha256sum --check --quiet; }
licence() { # name version licence
    mkdir -p "/opt/licences/$1"
    printf '{"name": "%s", "version": "%s", "licence": "%s"}\n' "$1" "$2" "$3" >"/opt/licences/$1/package.json"
}

get https://github.com/Kitware/CMake/releases/download/v4.4.6/cmake-4.4.6-linux-x86_64.tar.gz \
    6d70949b8a8c62c17cab98491393f25c416928ef55dabd200082a3a62714fe2c cmake.tar.gz
tar -xzf cmake.tar.gz -C /usr/local --strip-components=1 --no-same-owner

get https://github.com/libsdl-org/SDL/releases/download/release-3.4.18/SDL3-3.4.18.tar.gz \
    9c75cf16330322c217dedd2e0609f1124f1b54b8633e763467b4684d0f4334a3 sdl.tar.gz
mkdir sdl && tar -xzf sdl.tar.gz -C sdl --strip-components=1 --no-same-owner
cmake -S sdl -B sdl/build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr/local -DCMAKE_INSTALL_LIBDIR=lib \
    -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF -DSDL_STATIC=OFF >/dev/null
cmake --build sdl/build >/dev/null
cmake --install sdl/build >/dev/null
licence SDL3 3.4.18 Zlib
cp sdl/LICENSE.txt /opt/licences/SDL3/
cp sdl/src/hidapi/LICENSE-bsd.txt /opt/licences/SDL3/hidapi-LICENSE-bsd.txt
cp sdl/src/video/yuv2rgb/LICENSE /opt/licences/SDL3/yuv2rgb-LICENSE

# FFmpeg only for the films: LGPL parts, three small libraries.
get https://ffmpeg.org/releases/ffmpeg-8.1.4.tar.xz 8155bdaf6640bfcec206d543a152832d1737a225eb64edf7d9e4f912f0f04bac ffmpeg.tar.xz
mkdir ffmpeg && tar -xJf ffmpeg.tar.xz -C ffmpeg --strip-components=1 --no-same-owner
ffmpeg_options=(--disable-everything --disable-autodetect --disable-programs --disable-doc --disable-network
    --disable-avdevice --disable-avfilter --disable-swscale --disable-swresample --disable-x86asm --disable-debug
    --enable-shared --disable-static --enable-pic --enable-demuxer=bink '--enable-decoder=bink,binkaudio_rdft,binkaudio_dct')
(
    cd ffmpeg
    ./configure --prefix=/usr/local --cc=gcc-14 "${ffmpeg_options[@]}" >configure.log 2>&1 || { tail -20 configure.log ffbuild/config.log >&2; exit 1; }
    grep -q '^License: LGPL version 2.1 or later' configure.log
    make -j"$(nproc)" >make.log 2>&1 || { tail -30 make.log >&2; exit 1; }
    make install >/dev/null
)
licence ffmpeg 8.1.4 LGPL-2.1-or-later
cp ffmpeg/COPYING.LGPLv2.1 ffmpeg/LICENSE.md /opt/licences/ffmpeg/
printf 'Configured with:\n%s\n' "${ffmpeg_options[*]}" >/opt/licences/ffmpeg/configuration.txt

# curl only for the language model: HTTP and HTTPS. Ubuntu's own brings twenty further libraries. Not in /usr/local, where the
# curl program of the system would take it.
get https://github.com/curl/curl/releases/download/curl-8_24_0/curl-8.24.0.tar.xz \
    fc2186817a3966cc99567da5d7284bcd5ed0538d654a634f666ebeeeebe4b174 curl.tar.xz
mkdir curl && tar -xJf curl.tar.xz -C curl --strip-components=1 --no-same-owner
curl_options=(-DBUILD_CURL_EXE=OFF -DBUILD_STATIC_LIBS=OFF -DBUILD_LIBCURL_DOCS=OFF -DBUILD_MISC_DOCS=OFF -DENABLE_CURL_MANUAL=OFF
    -DBUILD_TESTING=OFF -DBUILD_EXAMPLES=OFF -DCURL_USE_LIBPSL=OFF -DCURL_USE_LIBSSH2=OFF -DUSE_NGHTTP2=OFF -DUSE_LIBIDN2=OFF
    -DCURL_ZLIB=OFF -DCURL_BROTLI=OFF -DCURL_ZSTD=OFF -DCURL_CA_BUNDLE=/etc/ssl/certs/ca-certificates.crt -DCURL_CA_PATH=none)
for protocol in DICT FILE FTP GOPHER IMAP IPFS LDAP MQTT POP3 RTSP SMTP TELNET TFTP WEBSOCKETS; do curl_options+=("-DCURL_DISABLE_$protocol=ON"); done
cmake -S curl -B curl/build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/opt/curl -DCMAKE_INSTALL_LIBDIR=lib "${curl_options[@]}" >/dev/null
cmake --build curl/build >/dev/null
cmake --install curl/build >/dev/null
licence curl 8.24.0 curl
cp curl/COPYING /opt/licences/curl/

# Official Qt binaries (built on RHEL 8, so they need less than 24.04 has).
qt=https://download.qt.io/online/qtsdkrepository/linux_x64/desktop/qt6_683/qt6_683/qt.qt6.683.linux_gcc_64/6.8.3-0-202503201345
rhel=Linux-RHEL_8_10-GCC-Linux-RHEL_8_10-X86_64.7z
mkdir -p /opt/qt/lib
get "${qt}qtbase-$rhel" d8fe882cae71284a7ca906b70b42840376882fe96f22fce1ba5a7a70ceeec799 qtbase.7z
get "${qt}qtwayland-$rhel" da40cc32c95aa9bf96fcf3e2bfe19055c93cc1ae297bd7cd3cf532aaef634cff qtwayland.7z
get "${qt}qtsvg-$rhel" e330eb3abed3e0b9c9a278da971ec67306969f35020a3d54350a6ee86d57983d qtsvg.7z
get "${qt}qttools-$rhel" a39477caa537743afb5575e5c65018a7d62e47ccf15a4e3444ecc43208ac1047 qttools.7z
get "${qt}icu-linux-Rhel8.6-x86_64.7z" a2543496e1280c6fa348e0791def5026d5bde9e5749d9fc2244866ab0bee8aed icu.7z
for part in qtbase qtwayland qtsvg qttools; do 7z x -y -bd -o/opt/qt "$part.7z" >/dev/null; done
7z x -y -bd -o/opt/qt/lib icu.7z >/dev/null
echo /opt/qt/lib >/etc/ld.so.conf.d/qt6.conf
ln -sf /opt/qt/bin/qmake6 /usr/local/bin/qmake6
ldconfig
licence qt 6.8.3 LGPL-3.0-only
# Licence texts from the matching sources (hashes as in ../sources.json), copyrights from the bill of materials.
sources=https://download.qt.io/archive/qt/6.8/6.8.3/submodules
get $sources/qtbase-everywhere-src-6.8.3.tar.xz 56001b905601bb9023d399f3ba780d7fa940f3e4861e496a7c490331f49e0b80 qtbase.tar.xz
get $sources/qtwayland-everywhere-src-6.8.3.tar.xz 20fe385887d21190165a3180c17dcfc8b9a0e1da4ec76865b6334bdc709994b0 qtwayland.tar.xz
get $sources/qtsvg-everywhere-src-6.8.3.tar.xz 35eb516460f00f264eb504baa253432384351cf23fb9980a5857190e8deef438 qtsvg.tar.xz
for part in qtbase qtwayland qtsvg; do
    tar -xJf $part.tar.xz -C /opt/licences/qt --no-same-owner --strip-components=2 --wildcards '*/LICENSES/*.txt'
done
rm -f /opt/licences/qt/{LicenseRef-Qt-Commercial,GFDL-*}.txt
python3 "$here/qt_notices.py" /opt/qt/sbom >/opt/licences/qt/THIRD-PARTY.txt
licence icu 73.2 Unicode-DFS-2016
get https://raw.githubusercontent.com/unicode-org/icu/release-73-2/icu4c/LICENSE \
    f3005e195ff74d8812cc1f182a1c446fab678d70a10e3dada497585befee5416 /opt/licences/icu/LICENSE
apt-get clean
rm -rf /var/lib/apt/lists/*
