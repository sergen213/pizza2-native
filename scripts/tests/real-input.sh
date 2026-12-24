#!/bin/bash
# Real compositor input against the real program: every click must arrive on the intended guest pixel.
#   scripts/headless.sh --size WxH [--scale S] scripts/tests/real-input.sh BUILD_DIR GAME_DIR S W H [--enhanced [ART_DIR]]
#   With an art pack, clicks on the menus go to the column at the right edge of a wide window, and the recipe,
#   statistics and computer pages are checked as well.
# PC2_RENDERER=vulkan|opengl chooses the backend. Exit status 0 when all logged positions match, 1 otherwise. A picture is left in $PC2_SHOT when set.
set -u
build=$1 game=$2 scale=$3 width=$4 height=$5 mode=${6:---classic} art=${7:-}
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
[ -n "$art" ] && mkdir -p "$work/d" && ln -s "$(realpath "$art")" "$work/d/art"
program=$(find "$build" -name pizza2-native -type f -perm -u+x | head -1)
feeder=$(find "$build" -name pc2-fake-input -type f | head -1)
"$program" --game-dir "$game" --config-dir "$work/c" --data-dir "$work/d" --log-level debug --borderless "$mode" --renderer "${PC2_RENDERER:-auto}" 2> "$work/log" &
pid=$!
sleep 3
for _ in 1 2 3; do printf 'key 1 1\nsleep 60\nkey 1 0\nsleep 900\n'; done | "$feeder"
sleep 3
python3 - "$scale" "$width" "$height" "$work/expected" "$mode" "$art" <<'P' | "$feeder"
import sys
S, W, H = map(float, sys.argv[1:4])
s = min(W / 800, H / 600)
ox, oy = round((W - 800 * s) / 2), round((H - 600 * s) / 2)
expected = open(sys.argv[4], "w")
def press(px, py, x, y, wait):
    print(f"move {px / S} {py / S}\nsleep 80\ndown left\nsleep 90\nup left\nsleep {wait}")
    expected.write(f"0 down at {x}.0,{y}.0\n")
def click(x, y, wait=250): press(ox + (x + .5) * s, oy + (y + .5) * s, x, y, wait)
column = round(W - 204 * s)                                         # the menu's column 596 in the window
split = sys.argv[6] != "" and W * 600 > H * 800
def menu(x, y, wait=250):
    if split and x >= 596: press(column + (x - 596 + .5) * s, oy + (y + .5) * s, x, y, wait)
    else: click(x, y, wait)
for p in ((3, 3), (796, 3), (3, 596), (796, 560), (400, 300), (597, 300), (799, 1)):
    menu(*p)
if split and column - ox > 640 * s:                                 # where the column used to be there is no control
    press(ox + 700.5 * s, oy + 180.5 * s, 595, 180, 250) if ox + 701 * s < column else None
    press(column - 2 * s, oy + 200.5 * s, 595, 200, 250) if column - 2 * s > ox + 596 * s else None
menu(698, 110, 900); menu(698, 153, 900); menu(698, 153, 500)       # load list, then options: the column stays
if len(sys.argv) > 7: print("sleep 1500")
menu(698, 27, 1800)                                                 # character selection: both sides of the split
for p in ((191, 151), (478, 217), (572, 3), (596, 60), (750, 219), (799, 599)): menu(*p)
menu(698, 530, 1500)
menu(698, 68, 1500); menu(698, 571, 1500); menu(698, 571, 5000)     # free game
print(f"move {(ox + 300.5 * s) / S} {(oy + 300.5 * s) / S}\nsleep 80\ndown right\nsleep 100")
for _ in range(20):
    print("rel 6 4\nsleep 16")                                        # the pointer is locked while the map is dragged
print("up right\nsleep 600")
view = min(max(800, int(W * 600 / H) & ~1), 2250) if sys.argv[5] == "--enhanced" else 800
s = min(W / view, H / 600)
ox, oy = round((W - view * s) / 2), round((H - 600 * s) / 2)
click(20, 300, 600); click(view - 230, 450, 600)                     # both ends of the city view
click(view - 218, 327, 600)                                         # tab of the sidebar
if split:                                                           # pages that are wide with an art pack
    for icon in (697, 737, 777):
        click(icon + view - 800, 197, 1800)
        click(300 + (view - 800) // 2, 275, 400); click(view - 210, 300, 400)
P
[ -n "${PC2_SHOT:-}" ] && "$(dirname "$0")/../headless.sh" shot "$PC2_SHOT"
kill -TERM $pid; wait $pid; status=$?
grep -oE '0 down at [0-9.,-]+' "$work/log" > "$work/got"
diff "$work/expected" "$work/got" && [ $status = 0 ]
