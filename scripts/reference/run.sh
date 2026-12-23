#!/bin/bash
# Runs a script of the original game under Wine in a private, invisible session (development reference only).
#
#   scripts/reference/run.sh <pc2ref.py arguments...>       PC2_REF_KEEP=1 keeps settings and saves of earlier runs
#
# Uses .local/reference-game (writable copy of .local/extracted) and the prefix .local/reference-prefix; creates both
# when they are missing. The game sees an 800x600 X screen of its own (rootful Xwayland inside scripts/headless.sh)
# and a sound device that ends in a null sink, so nothing reaches the user's desktop or speakers.
set -euo pipefail
here=$(dirname "$(realpath "${BASH_SOURCE[0]}")")
root=$(realpath "$here/../..")
local_dir=$root/.local
export PC2_REF_GAME=${PC2_REF_GAME:-$local_dir/reference-game}
export WINEPREFIX=${PC2_REF_PREFIX:-$local_dir/reference-prefix}
export PC2_REF_OUT=${PC2_REF_OUT:-$local_dir/captures/reference}
export WINEDLLOVERRIDES="winemenubuilder.exe=d;mscoree=d;mshtml=d"

if [ -z "${PC2_REF_INNER:-}" ]; then
    export PC2_REF_INNER=1
    exec "$root/scripts/headless.sh" --size 1280x1024 -- "$0" "$@"
fi
[ -n "${PC2_HEADLESS_ID:-}" ] && [ "$PC2_HEADLESS_ID" != offscreen ] || { echo "reference: no private session" >&2; exit 77; }
command -v wine >/dev/null || { echo "reference: wine is not installed" >&2; exit 77; }

export HOME=$XDG_RUNTIME_DIR/home
mkdir -p "$HOME" "$PC2_REF_OUT"
unset XDG_CONFIG_HOME XDG_DATA_HOME XDG_CACHE_HOME XDG_STATE_HOME

exec 8>"$WINEPREFIX.lock"
flock -w 600 8 || { echo "reference: the prefix is in use" >&2; exit 1; }

if [ ! -d "$PC2_REF_GAME" ]; then
    cp -a --reflink=auto "$local_dir/extracted" "$PC2_REF_GAME"
    chmod -R u+w "$PC2_REF_GAME"
    rm -rf "$PC2_REF_GAME/__redist"
fi

# A screen of its own: XTEST input and XGetImage of the root window work here, unlike under a rootless Xwayland.
display_file=$XDG_RUNTIME_DIR/display
for _ in 1 2 3; do     # two sessions that start together may pick the same display number; the loser gives up
    : > "$display_file"
    Xwayland -displayfd 6 -geometry 800x600 -ac -noreset 6>"$display_file" 2>>"$XDG_RUNTIME_DIR/xwayland.log" 8>&- &
    server=$!
    for _ in {1..200}; do
        [ -s "$display_file" ] && break 2
        kill -0 "$server" 2>/dev/null || break
        sleep 0.05
    done
    kill "$server" 2>/dev/null || true
done
[ -s "$display_file" ] || { cat "$XDG_RUNTIME_DIR/xwayland.log" >&2; echo "reference: no X server" >&2; exit 77; }
DISPLAY=:$(tr -d '\n' < "$display_file")
export DISPLAY

# Sound: a private PipeWire whose only device is a null sink. The policy profile keeps WirePlumber off real hardware.
if [ -z "${PC2_REF_NO_AUDIO:-}" ] && command -v pipewire-pulse >/dev/null; then
    pipewire >"$XDG_RUNTIME_DIR/pipewire.log" 2>&1 8>&- &
    for _ in {1..200}; do [ -S "$XDG_RUNTIME_DIR/pipewire-0" ] && break; sleep 0.05; done
    { wireplumber --profile=policy & pipewire-pulse & } >>"$XDG_RUNTIME_DIR/pipewire.log" 2>&1 8>&-
    for _ in {1..100}; do
        pactl load-module module-null-sink sink_name=pc2ref rate=44100 channels=2 >/dev/null 2>&1 && break
        sleep 0.05
    done
    # WirePlumber may still be starting. Wine's sound driver hangs for minutes when it meets a server without a sink.
    ready=
    for _ in {1..100}; do
        pactl set-default-sink pc2ref 2>/dev/null || true
        [ "$(pactl get-default-sink 2>/dev/null)" = pc2ref ] && { ready=1; break; }
        sleep 0.05
    done
    [ -n "$ready" ] || { cat "$XDG_RUNTIME_DIR/pipewire.log" >&2; echo "reference: no sound server" >&2; exit 77; }
fi

unset WAYLAND_DISPLAY
if [ ! -f "$WINEPREFIX/system.reg" ]; then
    WINEDEBUG=-all wineboot -i 8>&- >/dev/null 2>&1
    WINEDEBUG=-all wineserver -w
fi
# Wine links the user folders to the real home directory: replace every such link by a plain directory.
find "$WINEPREFIX/drive_c/users" -maxdepth 2 -type l | while read -r link; do rm "$link"; mkdir "$link"; done

# Every run starts like the first one, without settings, highscores or saves (the folders are working copies).
if [ -z "${PC2_REF_KEEP:-}" ]; then
    WINEDEBUG=-all wine reg delete 'HKLM\Software\Software2000' /f /reg:32 8>&- >/dev/null 2>&1 || true
    WINEDEBUG=-all wineserver -w
    rm -rf "${PC2_REF_GAME:?}/Save"
fi

status=0
python3 "$here/pc2ref.py" "$@" 8>&- || status=$?
WINEDEBUG=-all wineserver -k 2>/dev/null || true
exit "$status"
