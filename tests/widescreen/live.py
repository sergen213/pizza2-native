#!/usr/bin/env python3
"""Plays the user's own game at several widths and checks the wide view. Exit code 77 (skipped) without game data.

    live.py --driver build/.../widescreen_driver --game .local/extracted [--widths 960,1066,1400,2234] [--shots DIR]
            [--only layout,pizza,cities,rooms,windows,campaign,soak] [--minutes N] [--cities N]

The run at 800 columns without the module is the reference for positions and for the effect of clicks.
"""
import argparse, os, random, sys, time, traceback
from concurrent.futures import ThreadPoolExecutor
from game import CITY, INTERIOR, PAGES, WM, Crashed, Game, s32

LEASE = [(582, 327), (745, 503), (745, 576)]            # rent panel, lease, yes
ICONS = {1: (618, 197), 4: (658, 197), 5: (697, 197), 6: (737, 197), 7: (777, 197)}
MAX_ZOOM = lambda width: 2 if (width - 204) * 4 <= 4062 else 1


class Check:
    def __init__(self, name):
        self.name, self.failures, self.done = name, [], 0

    def that(self, ok, text):
        self.done += 1
        if not ok:
            self.failures.append(text)
            print(f"[{self.name}] FAILED {text}", flush=True)


def lease(g):
    for p in LEASE:
        g.ui(*p)
    g.wait(0.7)


# ---- positions and clicks ------------------------------------------------------------------------------------------
def tour(g):
    """Clicks every icon and tab once; yields a name after each step."""
    yield "city"
    for i, y in enumerate((266, 297, 327, 357)):
        g.ui(582, y); yield f"city-tab{i}"
    g.ui(698, 15); yield "town-list"
    g.ui(698, 15)
    lease(g); yield "leased"
    for step, (scene, tabs) in enumerate(((4, 4), (5, 4), (6, 6), (7, 5), (1, 0), (5, 0), (4, 0), (6, 0), (4, 0), (7, 0), (4, 0), (1, 0))):
        g.ui(*ICONS[scene], wait=1.2)
        yield f"{step}-scene{scene}"
        for i in range(1, tabs):
            g.ui(580, 266 + 30 * i); yield f"{step}-scene{scene}-tab{i}"
        if tabs:
            g.ui(580, 266)


def snapshot(g):
    gle = g.gle
    return dict(scene=g.scene, tabs=g.peek(gle + 0x298, 8), wide=g.state()["wide"], windows=g.windows())


def check_layout(g, base, check, shots):
    for name in tour(g):
        now = snapshot(g)
        if shots: g.shot(f"{shots}/layout-{name}.png")
        if base is None:
            continue
        want = base[name]
        check.that(now["scene"] == want["scene"], f"{name}: scene {now['scene']} instead of {want['scene']}")
        check.that(now["tabs"] == want["tabs"], f"{name}: panel state {now['tabs']} instead of {want['tabs']}")
        page = now["scene"] in PAGES and g.dx > 0
        wide = now["scene"] in CITY or now["scene"] == INTERIOR or page
        check.that(now["wide"] == int(wide and g.dx > 0), f"{name}: wide={now['wide']} in scene {now['scene']}")
        dx = g.dx if wide else 0
        check.that(len(now["windows"]) == len(want["windows"]), f"{name}: number of windows")
        for (_, r, gadgets), (_, r0, gadgets0) in zip(now["windows"], want["windows"]):
            main = r0 == [0, 0, 800, 600]
            expected = [0, 0, 800 + dx, 600] if main else [r0[0] + dx, r0[1], r0[2] + dx, r0[3]]
            check.that(r == expected, f"{name}: window {r0} is at {r}")
            old = {(i, t): q for i, t, _, q in gadgets0}
            bottom = gadgets is now["windows"][0][2]
            for i, t, visible, q in gadgets:
                if (i, t) not in old or i >= 100000 or t == 3:
                    continue  # food in random places and sizes; the width of texts depends on their contents
                q0 = old[i, t]
                if page and main:                      # content in the middle, sidebar at the right, status bar stays
                    if now["scene"] == 7 and i == 0x1F4C: shift, grow = 0, g.width - 204 - q0[2]
                    elif bottom and q0[1] >= 545: shift, grow = 0, 0
                    else: shift, grow = dx if q0[0] >= (525 if bottom else 565) else dx // 2, 0
                elif i == 42: shift, grow = 0, dx
                elif main and i == 8014 and q0[0] == 0: shift, grow = 0, dx
                elif main: shift, grow = dx if q0[0] >= 534 and q0[1] < 551 else 0, 0
                else: shift, grow = dx, 0
                check.that(q == [q0[0] + shift, q0[1], q0[2] + shift + grow, q0[3]], f"{name}: gadget {i} {q0} is at {q}")


# ---- the pages of a game: pizza editor, statistics, computer ---------------------------------------------------------
def ingredients(g):
    """What the open recipe stores: [(x, y)] on the original screen."""
    recipe = g.u32(0x57CDA0)
    items, count = g.u32(recipe + 0x48 + 4), g.i32(recipe + 0x48 + 0xC)
    items = g.peek(items, count) if count else []
    return [(g.i32(p + 8), g.i32(p + 12)) for p in items]


SPOTS = [(265, 275), (180, 200), (350, 350), (100, 260), (430, 270), (265, 120), (20, 20), (500, 60)]  # the last two miss the dough


def bake(g, shots=None):
    """A new recipe with tomatoes at fixed places; returns what is stored after every click."""
    lease(g)
    g.ui(*ICONS[5], wait=1.2)
    g.ui(580, 297); g.ui(745, 503)                      # ingredients, new recipe
    g.ui(644, 304, wait=0.4)                            # tomatoes stay on the pointer
    stored = []
    for x, y in SPOTS:
        g.move(g.x(x), y, wait=0.3)
        g.ui(x, y, wait=0.4)
        stored.append(ingredients(g))
        if shots and x == 350: g.shot(f"{shots}/pizza.png")
    return stored


def check_pizza(g, base, check, shots):
    now = bake(g, shots)
    for spot, a, b in zip(SPOTS, now, base):
        check.that(a == b, f"tomato at {spot}: stored {a} instead of {b}")
    check.that(len(base[-1]) == 6, f"the original stores {base[-1]}")
    drawn = {i: q for _, _, gadgets in g.windows() for i, _, _, q in gadgets if i >= 100000}
    check.that(len(drawn) == len(now[-1]), f"{len(drawn)} tomatoes shown")
    for i, (x, y) in enumerate(now[-1]):
        q = drawn.get(100000 + i)
        check.that(q and abs(q[0] - x - g.dx // 2) <= 60 and abs(q[1] - y) <= 60, f"tomato {i} stored at {x},{y} is shown at {q}")


def record_layout(g):
    return {name: snapshot(g) for name in tour(g)}


# ---- cities --------------------------------------------------------------------------------------------------------
def check_city(g, check, shots, tag):
    top = MAX_ZOOM(g.width)
    for zoom in range(top + 1):
        if zoom:
            g.ui(782, 107)
        check.that(g.camera()["zoom"] == zoom, f"{tag}: zoom {g.camera()['zoom']} instead of {zoom}")
        for corner, (mx, my) in dict(nw=(636, 34), ne=(761, 34), se=(761, 159), sw=(636, 159), mid=(699, 97)).items():
            edge = {"w": "min_x", "e": "max_x"}.get(corner[-1])
            g.ui(mx, my, wait=0.2)
            c = g.camera()
            for _ in range(20):                        # a busy machine may take longer
                if not edge or c["x"] == c[edge]: break
                g.wait(0.1)
                c = g.camera()
            check.that(c["min_x"] <= c["max_x"], f"{tag} zoom {zoom}: the view is wider than the picture ({c})")
            check.that(c["min_x"] <= c["x"] <= c["max_x"] and c["x"] + c["w"] <= c["art_right"], f"{tag} zoom {zoom} {corner}: camera outside ({c})")
            if edge: check.that(c["x"] == c[edge], f"{tag} zoom {zoom} {corner}: edge not reached ({c})")
            left, w, h = g.unpainted()
            hidden = (512 << 2) - 6 if zoom == 2 else h       # the original also misses up to six rows above the bar
            check.that(left[0] == 0 or left[2] >= hidden, f"{tag} zoom {zoom} {corner}: {left} of {w}x{h} not painted")
            if shots: g.shot(f"{shots}/{tag}-z{zoom}-{corner}.png")
        if zoom == 0: g.ui(782, 142); g.ui(782, 142)   # map with and without ground
    # One more click must not zoom any further.
    g.ui(782, 107)
    check.that(g.camera()["zoom"] == top, f"{tag}: zoomed beyond {top}")
    for _ in range(top):
        g.ui(782, 76)
    check.that(g.camera()["zoom"] == 0, f"{tag}: zooming in")
    # Dragging with the right button from the middle, past two opposite edges.
    for dx, dy in ((-300, -200), (300, 200)):
        for _ in range(3):
            g.drag(400, 300, 400 + dx, 300 + dy, "right", ms=160)
    c = g.camera()
    check.that(c["min_x"] <= c["x"] <= c["max_x"] and c["min_y"] <= c["y"] <= c["max_y"], f"{tag}: dragged outside ({c})")


# ---- restaurants ---------------------------------------------------------------------------------------------------
def try_cell(g, check, tag, x, y):
    """Points at a place with a piece of furniture; true if it may be put down there."""
    game, view = g.gle, g.view
    g.poke(game + 0x348, -1)
    g.move(x, y, wait=0.05)
    col, row = g.i32(game + 0x348), g.i32(game + 0x34C)
    if col == -1:
        return False
    x0, y0 = [s32(q) for q in g.peek(g.u32(view + 0x4C), 2)]
    cx, cy = x0 + (col - row) * 8 + 8 - g.i32(view + 0x24), y0 + (col + row) * 4 + 8 - g.i32(view + 0x28)
    check.that(abs(cx - x) <= 24 and abs(cy - y) <= 24, f"{tag}: pointer {x},{y} selects the cell at {cx},{cy}")
    return True


def check_room(g, check, shots, tag):
    left, w, h = g.unpainted()
    check.that(left[0] == 0, f"{tag}: {left} of {w}x{h} not painted")
    c = g.camera()
    check.that(c["min_x"] <= c["x"] <= c["max_x"], f"{tag}: camera outside ({c})")
    if shots: g.shot(f"{shots}/{tag}.png")
    g.ui(580, 327)                                     # furniture
    game, free = g.gle, 0
    g.wait(0.5)
    # Chairs and tables; the later pages are empty at the start of a game.
    for item, page in enumerate((675, 705)):
        g.ui(page, 267); g.ui(675, 304)
        if g.i32(game + 0x344) == -1:
            continue
        ys = [2, 80 + item * 9, 160 + item * 9, 235 + item * 9, 310 + item * 9, 390 + item * 9, 470 + item * 9, 548]
        xs = sorted({3, w // 2, w - 40, w - 31, w - 2} | set(range(40 + item * 25, w - 40, 110)))
        for y in ys:
            for x in xs:
                g.move(x, y, wait=0.03)
            for x in [x for x in xs if x < w - 36][::3]: # the tabs lie over the right end of the view
                free += try_cell(g, check, tag, x, y)
                g.click(x, y, wait=0.05)
        g.click(w // 2, 60, "right", wait=0.2)
        g.key("Space")
    if not free:                                       # a small room comes furnished: look for a gap
        g.ui(705, 267); g.ui(675, 304)
        free = any(try_cell(g, check, tag, w // 2 - 300 + i % 20 * 31, 200 + i // 20 * 21 + i % 2 * 9) for i in range(300))
        g.key("Space")
    check.that(free > 0, f"{tag}: furniture fits nowhere")
    if shots: g.shot(f"{shots}/{tag}-furniture.png")
    g.ui(580, 266)


def rooms(g, check, shots):
    lease(g)
    g.ui(*ICONS[4], wait=1.5)
    restaurant = g.u32(g.gle + 0x9C)
    for size, name in enumerate(("small", "medium", "large")):
        if size:
            g.call(0x47F780, restaurant)               # the builders' work: enlarges and shows the building site
            g.wait(0.8)
            if shots: g.shot(f"{shots}/site-{name}.png")
            g.call(0x47FB40, restaurant)               # and its end
            g.ui(*ICONS[1], wait=1); g.ui(*ICONS[4], wait=1.2)
        check.that(g.u32(restaurant + 0x38) == size, f"{name}: size")
        check_room(g, check, shots, name)


# ---- tooltips, menus, dialogs --------------------------------------------------------------------------------------
def dialog(g):
    """Rectangle of the question box on the screen, if any."""
    boxes = [r for _, r, _ in g.windows() if r[1] == 248 and r[2] - r[0] == 426]
    return boxes[-1] if boxes else None


def check_windows(g, check, shots):
    wm = g.u32(WM)
    name = g.u32(g.gle + 8)                             # list of cities; any text will do
    text = g.u32(name) + 4
    lease(g)
    for scene in (1, 7, 5, 1, 4):
        g.ui(*ICONS[scene], wait=1.2)
        wide, width = True, g.width
        check.that(g.i32(wm + 0x270) == width and g.i32(0x574734) == width, f"scene {scene}: menu width {g.i32(wm + 0x270)}")
        for x in (3, width // 2, width - 5):
            tip = g.u32(wm + 0x244)
            g.poke(tip + 0x14, 0)
            g.call(0x5272F0, wm, text, x, 300)
            left, sprite = g.i32(tip + 0xC), g.u32(tip + 0x20)
            size = (g.u32(sprite + 6) & 0xFFFF) // 2
            check.that(size > 8 and left == min(x, width - size), f"scene {scene}: tooltip for {x} is at {left}, {size} wide")
            g.wait(0.2)
            if shots and x > 900: g.shot(f"{shots}/tooltip-{scene}.png")
        g.move(300, 300); g.move(320, 300)
        if scene == 7:
            continue                                   # the game is paused here, the key does nothing
        g.key("Pause", wait=0.8)
        r = dialog(g)
        left = 187 + (g.dx // 2 if wide else 0)
        check.that(r == [left, 248, left + 426, 352], f"scene {scene}: pause box at {r}")
        if shots: g.shot(f"{shots}/pause-{scene}.png")
        if r:
            g.click((r[0] + r[2]) // 2, r[3] - 20, wait=0.6)
            check.that(not dialog(g), f"scene {scene}: pause box does not close")
    g.ui(*ICONS[1], wait=1)
    g.click(300, 520, "right", wait=0.6)               # list of buildings
    if shots: g.shot(f"{shots}/building-list.png")
    before = g.scene
    g.key("Escape")
    check.that(before == g.scene == 1, "the city is still open")


# ---- introduction of the campaign ----------------------------------------------------------------------------------
def campaign(g, check, shots):
    def step(): return g.u32(g.u32(g.u32(g.gle + 0x224) + 0xAC) + 0xD4)
    boxes = [r for _, r, gadgets in g.windows() if any(i == 1075 for i, *_ in gadgets) and r[1] == 0 and r[2] - r[0] == 800]
    check.that([g.dx, 0, g.dx + 800, 600] in boxes, f"introduction at {boxes}")
    if shots: g.shot(f"{shots}/introduction.png")
    before = step()
    g.click(535 + g.dx, 154)
    check.that(step() == before + 1, "the button of the introduction does not react")
    g.ui(582, 266)                                     # the box covers the whole screen but only its picture takes clicks
    check.that(g.peek(g.gle + 0x298, 2)[1] == 1, "tabs do not react below the introduction")
    for scene in (5, 1):
        g.ui(*ICONS[scene], wait=1.2)
        check.that(g.scene == scene, f"scene {g.scene} instead of {scene}")
        if shots: g.shot(f"{shots}/introduction-{scene}.png")


# ---- long random session -------------------------------------------------------------------------------------------
def soak(g, check, shots, minutes, seed, speed=4):
    rnd = random.Random(seed)
    saved = False
    end, n, painted = time.monotonic() + minutes * 60, 0, time.monotonic()
    next_shot = time.monotonic() + 60
    lease(g)
    g.ask(f"speed {speed}")                                   # see a whole day and what happens in it
    while time.monotonic() < end:
        n += 1
        if g.scene == 0:                               # a results page or the end of the game
            g.wait(1)
            if g.gle and g.scene == 0: raise TimeoutError("the game loop has stopped")
            if not g.gle:
                g.until(lambda: g.u32(0x56386C) == 0, 60, "main menu"); g.wait(1)
                g.click(698, 529, wait=0.6)
                g.free_game(rnd.randrange(3)); lease(g)
            continue
        scene, view = g.scene, g.state()
        wide = scene in (1, 2, 3, 4, *PAGES) and g.dx > 0
        if view["wide"] != int(wide):
            g.wait(0.5)
            check.that(g.state()["wide"] == int(g.scene in (1, 2, 3, 4, *PAGES) and g.dx > 0), f"wide={view['wide']} in scene {scene}")
        width = g.width if wide else 800
        roll = rnd.random()
        if scene > 7:                                  # results and briefings: use the way out
            g.click(698, 529, wait=0.6); g.click(698, 571, wait=0.6)
        elif roll < 0.12: g.ui(*ICONS[rnd.choice((1, 4, 5, 6, 7, 1, 4))], wait=0.5)
        elif roll < 0.25: g.ui(580, 266 + 30 * rnd.randrange(5), wait=0.2)
        elif roll < 0.35: g.ui(rnd.randrange(636, 762), rnd.randrange(34, 160), wait=0.1)
        elif roll < 0.42: g.ui(782, rnd.choice((76, 107, 142)), wait=0.1)
        elif roll < 0.52 and scene < 5:
            x, y = rnd.randrange(20, width - 260), rnd.randrange(20, 540)
            g.drag(x, y, rnd.randrange(0, width - 210), rnd.randrange(0, 550), "right", ms=rnd.choice((60, 250)))
        elif roll < 0.75: g.click(rnd.randrange(0, width - 210), rnd.randrange(0, 550), wait=0.05)
        elif roll < 0.80 and scene != 7: g.click(rnd.randrange(0, width), rnd.randrange(551, 600), wait=0.1)
        elif roll < 0.83: g.key(rnd.choice(("F1", "F2", "F3", "F4", "F5", "Left", "Space")))
        elif scene == 7: g.ui(rnd.randrange(600, 798), rnd.randrange(260, 480), wait=0.1)
        else: g.ui(rnd.randrange(600, 798), rnd.randrange(260, 598), wait=0.1)
        if rnd.random() < 0.03: g.key("Return")
        if rnd.random() < 0.004: g.ask("quicksave"); saved = True; g.wait(1)
        elif saved and rnd.random() < 0.004: g.ask("quickload"); g.wait(4)
        if rnd.random() < 0.05:                        # an open question box blocks everything else
            r = dialog(g)
            if r: g.click(r[0] + rnd.choice((100, 320)), r[3] - 20, wait=0.3)
        if time.monotonic() - painted > 20 and g.scene in (1, 2, 3, 4) and g.view and not g.u32(g.gle + 0x300):
            painted = time.monotonic()
            left, w, h = g.unpainted()
            hidden = (512 << 2) - 6 if h > 2000 else h
            if g.scene in (1, 2, 3, 4): check.that(left[0] == 0 or left[2] >= hidden, f"scene {g.scene}: {left} of {w}x{h} not painted")
        if shots and time.monotonic() > next_shot:
            next_shot += 60
            g.shot(f"{shots}/soak-{n:05d}.png")
    print(f"[{check.name}] {n} actions in {minutes} minutes", flush=True)


# ---- running -------------------------------------------------------------------------------------------------------
def run(options, width, part, base):
    check = Check(f"{width}:{part}")
    shots = os.path.join(options.shots, str(width)) if options.shots else None
    if shots: os.makedirs(shots, exist_ok=True)
    log = os.path.join(shots, f"{part}.log") if shots else None
    kind, _, index = part.partition("#")
    g = Game(options.driver, options.game, width, log=log, without_program=options.without_program)
    try:
        g.menu()
        if kind == "campaign": g.campaign()
        else: g.free_game(int(index or 0))
        if kind == "layout": check_layout(g, base["layout"], check, shots)
        elif kind == "pizza": check_pizza(g, base["pizza"], check, shots)
        elif kind == "cities": check_city(g, check, shots, f"city{index}")
        elif kind == "rooms": rooms(g, check, shots)
        elif kind == "windows": check_windows(g, check, shots)
        elif kind == "campaign": campaign(g, check, shots)
        elif kind == "soak": soak(g, check, shots, options.minutes, width + int(index or 0))
    except Exception as e:
        check.that(False, "".join(traceback.format_exception(e, limit=-3)))
        try: shots and g.shot(f"{shots}/{part}-failure.png")
        except Exception: pass
        try:
            with open(g.logfile) as f: print("".join(f.readlines()[-40:]), flush=True)
        except OSError: pass
    finally:
        g.close()
    print(f"[{check.name}] {check.done} checks, {len(check.failures)} failed", flush=True)
    return check


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--driver", required=True)
    p.add_argument("--game", default=os.environ.get("PC2_GAME_DIR", ""))
    p.add_argument("--widths", default="960,1066,1400,2234")
    p.add_argument("--only", default="layout,pizza,cities,rooms,windows,campaign")
    p.add_argument("--shots", default="")
    p.add_argument("--without-program", action="store_true", help="play without fastfood2.exe; the reference still has it")
    p.add_argument("--minutes", type=float, default=10)
    p.add_argument("--cities", type=int, default=1)
    p.add_argument("--jobs", type=int, default=min(12, os.cpu_count() or 1))
    options = p.parse_args()
    if not options.game or not os.path.isdir(options.game):
        print("SKIPPED: no game directory (PC2_GAME_DIR)")
        return 77
    options.driver, options.game = os.path.abspath(options.driver), os.path.abspath(options.game)
    parts = []
    for name in options.only.split(","):
        parts += [f"cities#{i}" for i in range(options.cities)] if name == "cities" else [name]
    base = {}
    for part, record in (("layout", record_layout), ("pizza", bake)):
        if part not in parts: continue
        g = Game(options.driver, options.game, 0)
        try:
            g.menu(); g.free_game(); base[part] = record(g)
        finally:
            g.close()
    jobs = [(int(w), part) for w in options.widths.split(",") for part in parts]
    with ThreadPoolExecutor(options.jobs) as pool:
        checks = list(pool.map(lambda j: run(options, *j, base), jobs))
    failed = [c.name for c in checks if c.failures]
    print("failed: " + ", ".join(failed) if failed else f"all {sum(c.done for c in checks)} checks passed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
