#!/usr/bin/env bash
# Installs what is needed to build and test pizza2-native. Supports Arch and CachyOS, Ubuntu 24.04+, Debian 13+ and
# Fedora 41+, and their derivatives.
#
# Usage: scripts/install-deps.sh [options]
#   --check        only report what is installed, missing or replaced by an alternative; changes nothing.
#                  Exit status 1 when something required is missing
#   --dry-run      print the package manager command instead of running it
#   --packaging    also the tools of packaging/build-appimage.sh
#   --headless     also the private test desktop of scripts/headless.sh (KWin, Spectacle)
#   --yes          do not ask before installing
#
# Installed packages are detected first and left alone. When the distribution's SDL3 or CMake is missing or too old, or
# it has no Vulkan Memory Allocator (Arch), a pinned upstream release goes into build/deps, where scripts/build.sh
# finds it.
set -euo pipefail
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
prefix=$root/build/deps
sdl_minimum=3.2.0 cmake_minimum=3.30
check=0 dry=0 packaging=0 headless=0 yes=0
for option in "$@"; do
    case $option in
        --check) check=1 ;; --dry-run) dry=1 ;; --packaging) packaging=1 ;; --headless) headless=1 ;; --yes) yes=1 ;;
        -h | --help) sed -n '2,/^set /{/^set /d;s/^# \{0,1\}//;p}' "$0"; exit 0 ;;
        *) echo "unknown option: $option (see --help)" >&2; exit 2 ;;
    esac
done
[[ $(uname -sm) == "Linux x86_64" ]] || { echo "Only Linux on x86-64 is supported." >&2; exit 1; }

# shellcheck disable=SC1091
. /etc/os-release
family=
for id in ${ID-} ${ID_LIKE-}; do
    case $id in
        arch | cachyos) family=arch ;; debian | ubuntu) family=debian ;; fedora) family=fedora ;; *) continue ;;
    esac
    break
done

# "purpose: package|alternative|..." The first installed one satisfies the line, else the first available one is installed.
case $family in
arch) list='compiler: gcc
linker and make tools: binutils
CMake: cmake
Ninja: ninja
pkg-config: pkgconf
Python: python
SDL3: sdl3|sdl3-git
Qt 6 (launcher): qt6-base
Qt 6 SVG: qt6-svg
Qt 6 translations: qt6-tools
OpenSSL: openssl
zlib: zlib|zlib-ng-compat
PNG: libpng
Zstandard (finished art): zstd
FFmpeg (films): ffmpeg
JSON: nlohmann-json
HTTP (language model): curl
Vulkan headers: vulkan-headers
Vulkan memory allocator: vulkan-memory-allocator
shader compiler: shaderc|glslang
OpenGL headers: libglvnd
unit tests: gtest
GOG installer import: innoextract'
    ((packaging)) && list+='
packaging: desktop-file-utils
packaging: appstream
packaging: librsvg
packaging: curl
container build: podman|docker|bubblewrap'
    ((headless)) && list+='
test desktop: kwin
screenshots: spectacle' ;;
debian) list='compiler: g++-15|g++-14
linker and make tools: binutils
CMake: cmake
Ninja: ninja-build
pkg-config: pkgconf|pkg-config
Python: python3
SDL3: libsdl3-dev
Qt 6 (launcher): qt6-base-dev
Qt 6 SVG: qt6-svg-dev
Qt 6 translations: qt6-l10n-tools
Qt 6 translations: qt6-tools-dev
Qt 6 on Wayland: qt6-wayland
OpenSSL: libssl-dev
zlib: zlib1g-dev
PNG: libpng-dev
Zstandard (finished art): libzstd-dev
FFmpeg (films): libavformat-dev
FFmpeg (films): libavcodec-dev
FFmpeg (films): libavutil-dev
JSON: nlohmann-json3-dev
HTTP (language model): libcurl4-openssl-dev|libcurl4-gnutls-dev
Vulkan headers: libvulkan-dev
Vulkan memory allocator: libvulkan-memory-allocator-dev
shader compiler: glslc|glslang-tools
OpenGL headers: libgl-dev
OpenGL headers: libegl-dev
unit tests: libgtest-dev
GOG installer import: innoextract'
    ((packaging)) && list+='
packaging: desktop-file-utils
packaging: appstream
packaging: librsvg2-bin
packaging: curl
packaging: libxcb-cursor0
container build: podman|docker.io|docker-ce|bubblewrap'
    ((headless)) && list+='
test desktop: kwin-wayland
screenshots: kde-spectacle' ;;
fedora) list='compiler: gcc-c++
linker and make tools: binutils
CMake: cmake
Ninja: ninja-build
pkg-config: pkgconf-pkg-config
Python: python3
SDL3: SDL3-devel
Qt 6 (launcher): qt6-qtbase-devel
Qt 6 SVG: qt6-qtsvg-devel
Qt 6 translations: qt6-linguist
Qt 6 translations: qt6-qttools-devel
Qt 6 on Wayland: qt6-qtwayland
OpenSSL: openssl-devel
zlib: zlib-ng-compat-devel|zlib-devel
PNG: libpng-devel
Zstandard (finished art): libzstd-devel
FFmpeg (films): ffmpeg-free-devel|ffmpeg-devel
JSON: json-devel
HTTP (language model): libcurl-devel
Vulkan headers: vulkan-headers
Vulkan memory allocator: VulkanMemoryAllocator-devel
shader compiler: glslc|glslang
OpenGL headers: libglvnd-devel
unit tests: gtest-devel
GOG installer import: innoextract'
    ((packaging)) && list+='
packaging: desktop-file-utils
packaging: appstream
packaging: librsvg2-tools
packaging: curl
packaging: xcb-util-cursor
container build: podman|docker-ce|moby-engine|bubblewrap'
    ((headless)) && list+='
test desktop: kwin
screenshots: spectacle' ;;
*)
    echo "Unsupported distribution '${ID-unknown}'. docs/building.md lists what to install by hand." >&2
    exit 1 ;;
esac

installed() {
    case $family in
        arch) pacman -Q "$1" ;;
        debian) [[ $(dpkg-query -W -f='${db:Status-Status}' "$1" 2>/dev/null) == installed ]] ;;
        fedora) rpm -q "$1" ;;
    esac >/dev/null 2>&1
}
available() {
    case $family in
        arch) pacman -Si "$1" ;;
        debian) [[ $(apt-cache policy "$1" 2>/dev/null) == "$1:"*Candidate:\ [^\(]* ]] ;; # apt also matches names as patterns
        fedora) dnf -q info "$1" ;;
    esac >/dev/null 2>&1
}
at_least() { [[ $(printf '%s\n' "$1" "$2" | sort -V | head -1) == "$1" ]]; } # minimum found
cmake_ok() { command -v cmake >/dev/null && at_least $cmake_minimum "$(cmake --version | sed -nE '1s/[^0-9]*([0-9.]+).*/\1/p')"; }
vma_ok() {
    local header
    for header in {"$prefix",/usr,/usr/local}/include/{,vma/}vk_mem_alloc.h; do [[ ! -f $header ]] || return 0; done
    return 1
}
sdl_ok() { PKG_CONFIG_PATH=$prefix/lib/pkgconfig:${PKG_CONFIG_PATH-} pkg-config --atleast-version=$sdl_minimum sdl3 2>/dev/null; }

root_do=()
((EUID == 0)) || root_do=(sudo)
if [[ $family == debian ]] && ((!check && !dry)) && [[ -z $(find /var/lib/apt/lists -name '*Packages*' -print -quit 2>/dev/null) ]]; then
    "${root_do[@]}" apt-get update
fi

echo "${PRETTY_NAME-$ID}"
wanted=() missing=0
while IFS= read -r line; do
    purpose=${line%%: *}
    IFS='|' read -ra candidates <<<"${line#*: }"
    found='' offer=''
    for package in "${candidates[@]}"; do installed "$package" && { found=$package; break; }; done
    if [[ -n $found ]]; then
        note=; [[ $found == "${candidates[0]}" ]] || note=" (instead of ${candidates[0]})"
        printf '  ok       %-26s %s%s\n' "$purpose" "$found" "$note"
        continue
    fi
    if [[ $purpose == SDL3 ]] && sdl_ok; then
        printf '  ok       %-26s from upstream\n' "$purpose"
        continue
    fi
    for package in "${candidates[@]}"; do available "$package" && { offer=$package; break; }; done
    if [[ -n $offer ]]; then
        note=; [[ $offer == "${candidates[0]}" ]] || note=" (${candidates[0]} is not available here)"
        printf '  missing  %-26s %s%s\n' "$purpose" "$offer" "$note"
        wanted+=("$offer")
        missing=1
    elif [[ $purpose == SDL3 || $purpose == 'Vulkan memory allocator' ]]; then
        printf '  missing  %-26s not packaged here: upstream release goes into build/deps\n' "$purpose"
    else
        printf '  MISSING  %-26s none of: %s\n' "$purpose" "${candidates[*]}"
        missing=1
    fi
done <<<"$list"

if ((check)); then
    sdl_ok || { echo "  SDL3 $sdl_minimum or newer was not found by pkg-config"; missing=1; }
    cmake_ok || { [[ -x $prefix/cmake/bin/cmake ]] || { echo "  CMake $cmake_minimum or newer was not found"; missing=1; }; }
    vma_ok || { echo "  vk_mem_alloc.h (Vulkan Memory Allocator) was not found"; missing=1; }
    exit $missing
fi
if ((${#wanted[@]})); then
    case $family in
        # -Syu: installing single packages on a system that is not up to date is unsupported on Arch.
        arch) command=(pacman -Syu --needed) ; ((!yes)) || command+=(--noconfirm) ;;
        debian) command=(apt-get install) ; ((!yes)) || command+=(-y) ;;
        fedora) command=(dnf install) ; ((!yes)) || command+=(-y) ;;
    esac
    command=("${root_do[@]}" "${command[@]}" "${wanted[@]}")
    echo "+ ${command[*]}"
    ((dry)) || "${command[@]}"
fi

# ---- pinned fallbacks ------------------------------------------------------------------------------------
fetch() { # url sha256 file
    curl --fail --location --proto '=https' --retry 3 -o "$3" "$1"
    echo "$2  $3" | sha256sum --check
}
if ! cmake_ok && [[ ! -x $prefix/cmake/bin/cmake ]]; then
    echo "CMake $cmake_minimum or newer is not packaged here: installing 4.4.6 into build/deps/cmake"
    if ((!dry)); then
        work=$(mktemp -d)
        fetch https://github.com/Kitware/CMake/releases/download/v4.4.6/cmake-4.4.6-linux-x86_64.tar.gz \
            6d70949b8a8c62c17cab98491393f25c416928ef55dabd200082a3a62714fe2c "$work/cmake.tar.gz"
        mkdir -p "$prefix/cmake"
        tar -xzf "$work/cmake.tar.gz" -C "$prefix/cmake" --strip-components=1
        rm -rf "$work"
    fi
fi
if ! vma_ok; then
    echo "Vulkan Memory Allocator is not packaged here: installing the 3.3.0 header into build/deps"
    if ((!dry)); then
        mkdir -p "$prefix/include"
        fetch https://raw.githubusercontent.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator/v3.3.0/include/vk_mem_alloc.h \
            90ce12fc4a2466235a09ae02905dd0c13aee80c1bbf11b331ab61230c2ceb112 "$prefix/include/vk_mem_alloc.h"
    fi
fi
if ((dry)); then
    sdl_ok || available libsdl3-dev || [[ $family != debian ]] || echo "SDL 3.4.18 would be built into build/deps"
    exit 0
fi
if ! sdl_ok; then
    echo "SDL3 $sdl_minimum or newer is not packaged here: building 3.4.18 into build/deps"
    if [[ $family == debian ]]; then # headers of the display, input and audio systems that SDL loads at run time
        "${root_do[@]}" apt-get install -y libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev \
            libxss-dev libxtst-dev libxkbcommon-dev libwayland-dev libdecor-0-dev libdrm-dev libgbm-dev \
            libasound2-dev libpulse-dev libpipewire-0.3-dev libudev-dev libdbus-1-dev
    fi
    work=$(mktemp -d)
    fetch https://github.com/libsdl-org/SDL/releases/download/release-3.4.18/SDL3-3.4.18.tar.gz \
        9c75cf16330322c217dedd2e0609f1124f1b54b8633e763467b4684d0f4334a3 "$work/sdl.tar.gz"
    tar -xzf "$work/sdl.tar.gz" -C "$work"
    cmake_program=$(cmake_ok && command -v cmake || echo "$prefix/cmake/bin/cmake")
    "$cmake_program" -S "$work/SDL3-3.4.18" -B "$work/build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$prefix" -DCMAKE_INSTALL_LIBDIR=lib -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF -DSDL_STATIC=OFF
    "$cmake_program" --build "$work/build"
    "$cmake_program" --install "$work/build"
    rm -rf "$work"
    sdl_ok
fi
qt=$(pkg-config --modversion Qt6Core 2>/dev/null || echo 0)
if at_least 6.5 "$qt"; then
    echo "Ready. Build with scripts/build.sh"
else
    echo "Qt $qt is older than 6.5, which the launcher needs. Without the launcher:"
    echo "  scripts/build.sh -- -DPC2_BUILD_LAUNCHER=OFF"
    echo "With it: packaging/build-in-container.sh, which brings Qt 6.8"
fi
