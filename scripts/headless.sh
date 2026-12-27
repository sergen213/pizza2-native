#!/bin/bash
# Runs a program in a private, invisible desktop: a KWin with a virtual output (Wayland, plus X11 through its own
# Xwayland), its own D-Bus session and runtime directory, no sound device. Nothing reaches the user's desktop.
#
#   scripts/headless.sh [options] [--] <command> [args...]
#   scripts/headless.sh shot <out.png>          inside a session: picture of the whole virtual output
#
#   --size WxH          pixel size of the output                      (PC2_HEADLESS_SIZE, default 1920x1200)
#   --scale S           desktop scale, may be fractional              (PC2_HEADLESS_SCALE, default 1)
#   --refresh HZ        refresh rate of the output                    (PC2_HEADLESS_REFRESH, default 60)
#   --x11               point SDL at Xwayland instead of Wayland      (PC2_HEADLESS_DRIVER=x11)
#   --shot-after S:PNG  take a picture S seconds after the start; repeatable
#   --keep-log FILE     copy the compositor log to FILE
#
# The exit status is the command's own; 77 means that no private session could be started (ctest: skipped).
# WAYLAND_DISPLAY and DISPLAY are both set. A call made inside a session reuses that session.
# Without kwin_wayland the command runs on SDL's offscreen driver. OpenGL works there through EGL; Vulkan needs
# VK_EXT_headless_surface, which the NVIDIA driver 580.196.11 lacks.
set -uo pipefail
self=$(realpath "${BASH_SOURCE[0]}")
die() { echo "headless: $*" >&2; exit 77; }
usage() { sed -n '2,/^set /{/^set /d;s/^# \{0,1\}//;p}' "$self" >&2; exit 2; }

if [ "${1:-}" = shot ]; then
    out=${2:?headless: shot needs an output file}
    [ -n "${PC2_HEADLESS_ID:-}" ] || { echo "headless: shot works only inside a session" >&2; exit 2; }
    rm -f "$out"
    env -u DISPLAY -u QT_QPA_PLATFORM timeout 20 spectacle -b -n -f -o "$(realpath -m "$out")" >/dev/null 2>&1
    [ -s "$out" ] || { echo "headless: no picture was taken" >&2; exit 1; }
    exit 0
fi

size=${PC2_HEADLESS_SIZE:-1920x1200}
scale=${PC2_HEADLESS_SCALE:-1}
refresh=${PC2_HEADLESS_REFRESH:-60}
driver=${PC2_HEADLESS_DRIVER:-wayland}
keep_log=
shots=()
while [ $# -gt 0 ]; do
    case $1 in
        --size) size=${2:?}; shift 2 ;;
        --scale) scale=${2:?}; shift 2 ;;
        --refresh) refresh=${2:?}; shift 2 ;;
        --x11) driver=x11; shift ;;
        --shot-after) shots+=("${2:?}"); shift 2 ;;
        --keep-log) keep_log=${2:?}; shift 2 ;;
        --) shift; break ;;
        -*) usage ;;
        *) break ;;
    esac
done
[ $# -gt 0 ] || usage
[[ $size =~ ^[0-9]+x[0-9]+$ ]] || die "bad size $size"

if [ -n "${PC2_HEADLESS_ID:-}" ]; then
    exec "$@"
fi
if ! command -v kwin_wayland >/dev/null || ! command -v dbus-run-session >/dev/null; then
    echo "headless: kwin_wayland or dbus-run-session is missing, using SDL's offscreen driver" >&2
    exec env -u DISPLAY -u WAYLAND_DISPLAY PC2_HEADLESS_ID=offscreen SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy "$@"
fi

dir=$(mktemp -d "${TMPDIR:-/tmp}/pc2-headless.XXXXXX") || die "no temporary directory"
export PC2_HEADLESS_ID=${dir##*.}
mkdir -m 700 "$dir/run"
mkdir "$dir/home"
child=
kwin=
# D-Bus services started in the session detach from every process group, so find them by the session's marker.
members() {
    local environ pid
    for environ in /proc/[0-9]*/environ; do
        pid=${environ#/proc/}; pid=${pid%/environ}
        [ "$pid" = $$ ] || [ "$pid" = "$BASHPID" ] && continue
        [ -r "$environ" ] && grep -qzx "PC2_HEADLESS_ID=$PC2_HEADLESS_ID" "$environ" 2>/dev/null && echo "$pid"
    done
}
cleanup() {
    trap - EXIT INT TERM HUP
    local pids
    pids=$(members); [ -n "$pids" ] && kill $pids 2>/dev/null
    for _ in {1..20}; do
        pids=$(members); [ -z "$pids" ] && break
        sleep 0.05
    done
    [ -n "$pids" ] && kill -9 $pids 2>/dev/null
    [ -n "$keep_log" ] && cp "$dir/kwin.log" "$keep_log" 2>/dev/null
    rm -rf "$dir"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM HUP

cat > "$dir/session.sh" <<EOF
#!/bin/sh
printf 'export DISPLAY=%s DBUS_SESSION_BUS_ADDRESS=%s XAUTHORITY=%s\n' "'\$DISPLAY'" "'\$DBUS_SESSION_BUS_ADDRESS'" "'\$XAUTHORITY'" > "$dir/env.tmp"
mv "$dir/env.tmp" "$dir/env"
exec sleep infinity
EOF
chmod +x "$dir/session.sh"
sessions_home=(HOME="$dir/home" XDG_CONFIG_HOME="$dir/home/config" XDG_DATA_HOME="$dir/home/data"
               XDG_CACHE_HOME="$dir/home/cache" XDG_STATE_HOME="$dir/home/state")
export XDG_RUNTIME_DIR="$dir/run"
setsid env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u QT_QPA_PLATFORM "${sessions_home[@]}" \
    KWIN_SCREENSHOT_NO_PERMISSION_CHECKS=1 KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 \
    dbus-run-session -- kwin_wayland --virtual --xwayland --socket pc2-headless \
    --width "${size%x*}" --height "${size#*x}" \
    --no-lockscreen --no-global-shortcuts --no-kactivities --exit-with-session "$dir/session.sh" \
    > "$dir/kwin.log" 2>&1 < /dev/null &
kwin=$!
for _ in {1..300}; do
    [ -f "$dir/env" ] && break
    kill -0 "$kwin" 2>/dev/null || break
    sleep 0.05
done
if [ ! -f "$dir/env" ]; then
    tail -5 "$dir/kwin.log" >&2
    die "the private KWin did not start"
fi
. "$dir/env"
export WAYLAND_DISPLAY=pc2-headless SDL_VIDEODRIVER=$driver SDL_AUDIODRIVER=${SDL_AUDIODRIVER:-dummy}
export QT_QPA_PLATFORM=${QT_QPA_PLATFORM:-wayland} XDG_SESSION_TYPE=wayland
[ "$driver" = x11 ] && XDG_SESSION_TYPE=x11

if [ "$refresh" != 60 ]; then # the output has only 60 Hz until another mode is added; that becomes mode 2
    command -v kscreen-doctor >/dev/null || die "a refresh rate needs kscreen-doctor"
    timeout 20 kscreen-doctor "output.Virtual-0.addCustomMode.${size%x*}.${size#*x}.${refresh}000.full" >> "$dir/kwin.log" 2>&1
    timeout 20 kscreen-doctor output.Virtual-0.mode.2 >> "$dir/kwin.log" 2>&1 || die "a refresh rate of $refresh Hz was refused"
fi
if [ "$scale" != 1 ]; then # kwin_wayland --scale enlarges the output instead of scaling it
    command -v kscreen-doctor >/dev/null || die "a desktop scale needs kscreen-doctor"
    timeout 20 kscreen-doctor "output.Virtual-0.scale.$scale" >> "$dir/kwin.log" 2>&1 || die "scale $scale was refused"
fi

for shot in "${shots[@]}"; do
    ( sleep "${shot%%:*}"; exec "$self" shot "${shot#*:}" ) &
done
"$@" <&0 &
child=$!
wait "$child"
status=$?
exit "$status"
