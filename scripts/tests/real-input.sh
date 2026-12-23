#!/bin/bash
# Real compositor input against the real program: every click must arrive on the intended guest pixel.
#   scripts/headless.sh --size WxH [--scale S] scripts/tests/real-input.sh BUILD_DIR GAME_DIR S W H [--enhanced]
# Exit status 0 when all logged positions match, 1 otherwise. A picture is left in $PC2_SHOT when set.
set -u
build=$1 game=$2 scale=$3 width=$4 height=$5 mode=${6:---classic}
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
program=$(find "$build" -name pizza2-native -type f -perm -u+x | head -1)
feeder=$(find "$build" -name pc2-fake-input -type f | head -1)
"$program" --game-dir "$game" --config-dir "$work/c" --data-dir "$work/d" --log-level debug --borderless "$mode" 2> "$work/log" &
pid=$!
sleep 3
for _ in 1 2 3; do printf 'key 1 1\nsleep 60\nkey 1 0\nsleep 900\n'; done | "$feeder"
sleep 3
python3 - "$scale" "$width" "$height" "$work/expected" "$mode" <<'P' | "$feeder"
import sys
S, W, H = map(float, sys.argv[1:4])
s = min(W / 800, H / 600)
ox, oy = round((W - 800 * s) / 2), round((H - 600 * s) / 2)
expected = open(sys.argv[4], "w")
def click(x, y, wait=250):
    print(f"move {(ox + (x + .5) * s) / S} {(oy + (y + .5) * s) / S}\nsleep 80\ndown left\nsleep 90\nup left\nsleep {wait}")
    expected.write(f"0 down at {x}.0,{y}.0\n")
for p in ((3, 3), (796, 3), (3, 596), (796, 560), (400, 300)):
    click(*p)
click(698, 68, 900); click(698, 571, 1100); click(698, 571, 4000)   # free game
print(f"move {(ox + 300.5 * s) / S} {(oy + 300.5 * s) / S}\nsleep 80\ndown right\nsleep 100")
for _ in range(20):
    print("rel 6 4\nsleep 16")                                        # the pointer is locked while the map is dragged
print("up right\nsleep 600")
view = min(max(800, int(W * 600 / H) & ~1), 2250) if sys.argv[5] == "--enhanced" else 800
s = min(W / view, H / 600)
ox, oy = round((W - view * s) / 2), round((H - 600 * s) / 2)
click(20, 300, 600); click(view - 230, 450, 600)                     # both ends of the city view
click(view - 218, 327, 600)                                         # tab of the sidebar
P
[ -n "${PC2_SHOT:-}" ] && "$(dirname "$0")/../headless.sh" shot "$PC2_SHOT"
kill -TERM $pid; wait $pid; status=$?
grep -oE '0 down at [0-9.,-]+' "$work/log" > "$work/got"
diff "$work/expected" "$work/got" && [ $status = 0 ]
