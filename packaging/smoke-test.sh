#!/usr/bin/env bash
# Starts an AppImage in a clean Ubuntu 24.04 that has none of the bundled libraries, only what a desktop provides.
#
# Usage: packaging/smoke-test.sh [--engine podman|docker|bwrap] IMAGE.AppImage
#
# Checks: both programs load, --version works, the launcher starts on Qt's offscreen platform and keeps running, and the
# bundled innoextract runs. No game data is involved and no window is opened. bwrap reuses the base image cached by
# build-in-container.sh and needs network access for the desktop libraries, like the others.
set -euo pipefail
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
case ${1-} in -h | --help) sed -n '2,/^set /{/^set /d;s/^# \{0,1\}//;p}' "$0"; exit 0 ;; esac
engine=''
if [[ ${1-} == --engine ]]; then engine=${2:?}; shift 2; fi
if [[ -z $engine ]]; then
    for engine in podman docker bwrap none; do command -v "$engine" >/dev/null && break; done
fi
image=$(realpath "${1:?IMAGE.AppImage}")
[[ -x $image ]] || { echo "smoke-test: $image is not executable" >&2; exit 1; }

# shellcheck disable=SC2016
inside='
set -eu
export DEBIAN_FRONTEND=noninteractive
apt-get update -qq >/dev/null
apt-get install -y -qq --no-install-recommends libstdc++6 libgl1 libegl1 libopengl0 libx11-6 libx11-xcb1 libxcb1 \
    libwayland-client0 libwayland-cursor0 libwayland-egl1 libfontconfig1 libfreetype6 libdbus-1-3 fonts-dejavu-core \
    >/dev/null 2>&1
unset LD_PRELOAD
export HOME=/tmp/home QT_QPA_PLATFORM=offscreen LANG=C.UTF-8
mkdir -p $HOME && cd /tmp
ldd --version | head -1
/image.AppImage --appimage-extract >/dev/null
bin=/tmp/squashfs-root/usr/bin
for program in $bin/pizza2-native $bin/pizza2-launcher $bin/innoextract /tmp/squashfs-root/usr/lib/qt6/plugins/platforms/*.so; do
    if ldd "$program" | grep "not found"; then echo "FAIL $program"; exit 1; fi
done
echo "ok   all libraries resolve"
APPIMAGE_EXTRACT_AND_RUN=1 /image.AppImage --version
echo "ok   --version"
$bin/innoextract --version | head -1
status=0
timeout 8 /tmp/squashfs-root/AppRun || status=$?
[ $status = 0 ] || [ $status = 124 ] || { echo "FAIL launcher exit status $status"; exit 1; }
echo "ok   launcher starts (offscreen)"
'
case $engine in
podman | docker)
    "$engine" run --rm --security-opt label=disable -v "$image:/image.AppImage:ro" ubuntu:24.04 bash -c "$inside" ;;
bwrap)
    base=${PC2_TOOLS_CACHE:-${XDG_CACHE_HOME:-$HOME/.cache}/pizza2-native-packaging}/ubuntu-base-24.04.5-base-amd64.tar.gz
    preload=$root/build/container/noble/usr/lib/nochown.so
    [[ -f $base && -f $preload ]] || { echo "smoke-test: run build-in-container.sh --engine bwrap first" >&2; exit 1; }
    clean=$(mktemp -d "$root/build/container/smoke.XXXXXX")
    trap 'rm -rf "$clean"' EXIT
    tar -xzf "$base" -C "$clean" --no-same-owner
    cp "$preload" "$clean/usr/lib/nochown.so"
    echo 'APT::Sandbox::User "root";' >"$clean/etc/apt/apt.conf.d/99single-user"
    install -m755 "$image" "$clean/image.AppImage"
    bwrap --unshare-user --unshare-pid --uid 0 --gid 0 --bind "$clean" / --proc /proc --dev /dev --tmpfs /tmp --clearenv \
        --setenv PATH /usr/sbin:/usr/bin:/sbin:/bin --setenv LD_PRELOAD /usr/lib/nochown.so \
        --ro-bind /etc/resolv.conf /etc/resolv.conf bash -c "$inside" ;;
*) echo "smoke-test: install podman, docker or bubblewrap" >&2; exit 1 ;;
esac
