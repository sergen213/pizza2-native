#!/usr/bin/env bash
# Builds dist/PizzaConnection2-Native-<version>-x86_64.AppImage and its .sha256.
#
# Usage: packaging/build-appimage.sh [options]
#   --build-dir DIR    CMake build directory             (default: build/appimage)
#   --bin-dir DIR      package pizza2-native and pizza2-launcher from DIR instead of building
#   --out DIR          where the image goes              (default: dist)
#   --version V        override the version in the file name
#   --with-art DIR     embed a locally generated enhanced art pack. The art is derived from the game: the image is
#                      named "-local", is for the owner of that game only and must never be published
#   --originals DIR    extracted game for the content gate (default: .local/extracted when it exists)
#   --max-glibc V      fail when a bundled file needs a newer glibc than V
#   -- ARGS...         extra CMake configure arguments
#
# The image runs on systems whose glibc and libstdc++ are at least as new as this machine's; the script prints that
# floor. For an image to hand out use packaging/build-in-container.sh. Tools are downloaded once, checked by SHA-256
# and kept in ${XDG_CACHE_HOME:-~/.cache}/pizza2-native-packaging (PC2_TOOLS_CACHE overrides).
set -euo pipefail

root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
build=$root/build/appimage out=$root/dist bin_dir='' art='' originals='' version='' max_glibc='' cmake_args=()
while (($#)); do
    case $1 in
        --build-dir) build=$(realpath -m "${2:?}"); shift 2 ;;
        --bin-dir) bin_dir=$(realpath "${2:?}"); shift 2 ;;
        --out) out=$(realpath -m "${2:?}"); shift 2 ;;
        --version) version=${2:?}; shift 2 ;;
        --with-art) art=$(realpath "${2:?}"); shift 2 ;;
        --originals) originals=$(realpath "${2:?}"); shift 2 ;;
        --max-glibc) max_glibc=${2:?}; shift 2 ;;
        --) shift; cmake_args=("$@"); break ;;
        -h | --help) sed -n '2,/^set /{/^set /d;s/^# \{0,1\}//;p}' "$0"; exit 0 ;;
        *) echo "unknown option: $1 (see --help)" >&2; exit 2 ;;
    esac
done
die() { echo "build-appimage: $*" >&2; exit 1; }
[[ -z $originals && -d $root/.local/extracted ]] && originals=$root/.local/extracted
[[ -z $art || -n $(find "$art" -type f -print -quit) ]] || die "no files in the art pack $art"

app_id=io.github.sergen213.Pizza2Native
if [[ -z $version ]]; then
    version=$(sed -nE 's/^project\(pizza2_native VERSION ([0-9.]+).*/\1/p' "$root/CMakeLists.txt")
    [[ -n $version ]] || die "no project version in CMakeLists.txt"
    # PC2_GIT_DESCRIBE: set by build-in-container.sh, where git cannot see the repository.
    describe=${PC2_GIT_DESCRIBE:-$(git -C "$root" describe --tags --match 'v[0-9]*' --always --dirty 2>/dev/null || echo nogit)}
    [[ $describe == "v$version" ]] || version=$version-dev.${describe##*-g}
fi
name=PizzaConnection2-Native-$version${art:+-local}-x86_64.AppImage

# ---- pinned tools ----------------------------------------------------------------------------------------
cache=${PC2_TOOLS_CACHE:-${XDG_CACHE_HOME:-$HOME/.cache}/pizza2-native-packaging}
fetch() { # url sha256 file -> prints the path
    local file=$cache/$3
    if ! echo "$2  $file" | sha256sum --check --status 2>/dev/null; then
        mkdir -p "$cache"
        curl --fail --silent --show-error --location --proto '=https' --retry 3 -o "$file.part" "$1"
        echo "$2  $file.part" | sha256sum --check --quiet >&2 || { rm -f "$file.part"; die "checksum mismatch: $1"; }
        mv "$file.part" "$file"
    fi
    chmod +x "$file"
    echo "$file"
}
appimagetool=$(fetch https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage \
    ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0 appimagetool-1.9.1)
runtime=$(fetch https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64 \
    2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d type2-runtime-20251108)
# Older patchelf versions corrupt libraries that use DT_RELR, which current Arch packages do.
patchelf=$(fetch https://github.com/NixOS/patchelf/releases/download/0.19.2/patchelf-0.19.2-x86_64.tar.gz \
    2abdc34fbe949c995a1baa4ec310896a085588a45a99cd0d726851bdfac2a4bb patchelf-0.19.2.tar.gz)
# Upstream's own build: boost, lzma, bzip2 and zlib are linked in, so it needs only glibc 2.6.
innoextract=$(fetch https://constexpr.org/innoextract/files/innoextract-1.9-linux.tar.xz \
    008efe5011476ccc4aae17c3e22038b5a1bc5c7aad2b9d4d869537bf3874d21f innoextract-1.9-linux.tar.xz)
export APPIMAGE_EXTRACT_AND_RUN=1 # the tools need no FUSE this way (containers, CI)

# ---- programs --------------------------------------------------------------------------------------------
if [[ -z $bin_dir ]]; then
    cmake -S "$root" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DPC2_BUILD_TESTS=OFF "${cmake_args[@]}"
    cmake --build "$build"
fi
mkdir -p "$build" "$out"
appdir=$build/AppDir
rm -rf "$appdir"
for program in pizza2-native pizza2-launcher; do
    if [[ -n $bin_dir ]]; then file=$bin_dir/$program
    else file=$(find "$build/src" -type f -name "$program" -perm -u+x -print -quit); fi
    [[ -x $file ]] || die "$program was not built"
    [[ $(head -c4 "$file" | tr -d '\0') == $'\x7fELF' ]] || die "$file is not a Linux program"
    install -Dm755 "$file" "$appdir/usr/bin/$program"
    strip --strip-unneeded "$appdir/usr/bin/$program"
done
tar --no-same-owner -xJf "$innoextract" -C "$build" innoextract-1.9-linux
install -Dm755 "$build/innoextract-1.9-linux/bin/amd64/innoextract" "$appdir/usr/bin/innoextract"
tar --no-same-owner -xzf "$patchelf" -C "$build" ./bin/patchelf
PATCHELF=$build/bin/patchelf python3 "$root/packaging/bundle_runtime.py" "$appdir"

# ---- desktop files, icon, notices ------------------------------------------------------------------------
install -m755 "$root/packaging/AppRun" "$appdir/AppRun"
install -Dm644 "$root/packaging/pizza2-native.desktop" "$appdir/usr/share/applications/pizza2-native.desktop"
install -Dm644 "$root/packaging/$app_id.metainfo.xml" "$appdir/usr/share/metainfo/$app_id.appdata.xml"
icon=$root/packaging/icon/pizza2-native.svg
install -Dm644 "$icon" "$appdir/usr/share/icons/hicolor/scalable/apps/pizza2-native.svg"
ln -s usr/share/applications/pizza2-native.desktop "$appdir/pizza2-native.desktop"
if command -v rsvg-convert >/dev/null; then # many file managers show only PNG thumbnails
    mkdir -p "$appdir/usr/share/icons/hicolor/256x256/apps"
    rsvg-convert -w 256 -h 256 "$icon" -o "$appdir/usr/share/icons/hicolor/256x256/apps/pizza2-native.png"
    ln -s usr/share/icons/hicolor/256x256/apps/pizza2-native.png "$appdir/pizza2-native.png"
    ln -s pizza2-native.png "$appdir/.DirIcon"
else
    ln -s usr/share/icons/hicolor/scalable/apps/pizza2-native.svg "$appdir/pizza2-native.svg"
    ln -s pizza2-native.svg "$appdir/.DirIcon"
fi
licences=$appdir/usr/share/licenses
install -Dm644 "$root/LICENSE" "$licences/pizza2-native/LICENSE"
install -Dm644 -t "$licences/innoextract" "$build"/innoextract-1.9-linux/license/*
install -Dm644 -t "$licences/compiled-in" "$root"/packaging/licences/compiled-in/*.txt
install -Dm644 -t "$licences/appimage-runtime" "$root"/packaging/licences/appimage-runtime/*.txt
for document in THIRD_PARTY_NOTICES.md README.md; do
    install -Dm644 "$root/$document" "$appdir/usr/share/doc/pizza2-native/$document"
done
if [[ -n $art ]]; then
    mkdir -p "$appdir/usr/share/pizza2-native/art"
    cp -RL --no-preserve=ownership "$art/." "$appdir/usr/share/pizza2-native/art/"
fi

# ---- checks ----------------------------------------------------------------------------------------------
if command -v desktop-file-validate >/dev/null; then desktop-file-validate "$root/packaging/pizza2-native.desktop"; fi
if command -v appstreamcli >/dev/null; then appstreamcli validate --no-net "$root/packaging/$app_id.metainfo.xml" >&2; fi
for program in pizza2-native pizza2-launcher innoextract; do # the loader must accept the patched files
    if ldd "$appdir/usr/bin/$program" | grep 'not found' >&2; then die "$program has unresolved libraries"; fi
done
mapfile -t elf < <(find "$appdir/usr" -type f \( -path '*/bin/*' -o -name '*.so*' \) ! -name '*.conf')
floor() { objdump -T "${elf[@]}" 2>/dev/null | grep -oE "\($1_[0-9.]+\)" | tr -d '()' | sort -uV | tail -1; }
glibc=$(floor GLIBC) glibcxx=$(floor GLIBCXX)
isa=$(readelf -nW "${elf[@]}" 2>/dev/null | grep -oE 'x86 ISA needed: .*' | grep -oE 'x86-64-(baseline|v[234])' | sort -u | tail -1 || true)
echo "floor: ${glibc:-none} ${glibcxx:-none} cpu ${isa:-unmarked}"
if [[ -n $max_glibc && $(printf '%s\n' "$max_glibc" "${glibc#GLIBC_}" | sort -V | tail -1) != "$max_glibc" ]]; then
    die "needs $glibc, more than the allowed $max_glibc"
fi
gate=(python3 "$root/packaging/content_gate.py" ${art:+--local-art} ${originals:+--originals "$originals"})
"${gate[@]}" "$appdir"

# ---- image -----------------------------------------------------------------------------------------------
work=$build/$name
rm -f "$work" "$out/$name" "$out/$name.sha256"
ARCH=x86_64 VERSION=$version "$appimagetool" --no-appstream --runtime-file "$runtime" "$appdir" "$work" >"$build/appimagetool.log" 2>&1 ||
    { cat "$build/appimagetool.log" >&2; die "appimagetool failed"; }
"${gate[@]}" "$work" # the finished file, not only the directory it was made from
mv "$work" "$out/$name"
(cd "$out" && sha256sum "$name" >"$name.sha256")
echo "$out/$name ($(du -h "$out/$name" | cut -f1))"
if [[ -n $art ]]; then echo "LOCAL IMAGE: contains art derived from your game. Do not publish or share it."; fi
