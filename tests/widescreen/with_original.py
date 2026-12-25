#!/usr/bin/env python3
"""Plays the same clicks in the game and with native code in the original program (original_driver), and compares windows, pictures and saved games. Exit code 77 (skipped) without game data.

    with_original.py --drivers build/.../tests/widescreen --game .local/extracted --saves DIR [--only NAME,...] [--shots DIR] [--jobs N]

First every page of the main menu ("menu" for --only). Then, for every saved game: load it, stop the clock and the computer players, open every page and press everything on it, save, end the game. People on the
map and animations go on, at another moment in each run, so of the map only the share of different points is told. One page of the glossary has
moving icons, which can be told as a difference.
"""
import argparse, os, shutil, struct, sys, traceback
from concurrent.futures import ThreadPoolExecutor
from game import Crashed, Game

ICONS = {1: (618, 197), 4: (658, 197), 5: (697, 197), 6: (737, 197), 7: (777, 197)}
TABS = [266, 297, 327, 357, 387, 417]
WALKERS = range(204000, 204100)
RESULTS = 9                                             # view
VERMIN = 150                                            # points of an animal that crawls over the bars now and then
STEP_MS = 0x14                                          # of the clock
PANEL = 596                                             # the map is left of it
MOST_LINES = 25                                              # lines about one game
REST = (790, 235)                                       # the mouse waits where no hint appears


def freeze(g):
    game = g.gle
    if not game or not g.u32(game + 0x94): return
    g.poke(g.u32(game + 0x90) + 8, 1)                   # the computer players shall pause


def load(g, file):
    folder = os.path.join(g.dir, "Save", "Games")
    os.makedirs(folder, exist_ok=True)
    shutil.copy(file, os.path.join(folder, "save_999.piz"))
    year = g.u32(g.gle + 0x94) + 4
    before = g.u32(year)
    g.poke(year, 60000)                                 # only the loaded game has another year
    g.ask("speed 0.25")
    g.ask("quickload")
    def loaded():
        clock = g.u32(g.gle + 0x94) if g.gle else 0
        return clock and g.u32(clock + 4) & 0xFFFF != 60000 and g.scene == 1 and not g.u32(g.gle + 0x2DC)
    g.until(loaded, 60, f"load {file} (year was {before})")
    # The clock reads the length of a step when one ends. So one more comes, in a moment, and the next one never.
    freeze(g)
    clock = g.u32(g.gle + 0x94)
    step = g.u32(clock + 0x10)
    g.poke(clock + STEP_MS, 0x7FFFFFFF)
    g.ask("speed 8")
    g.until(lambda: g.u32(clock + 0x10) != step, 30, "the last step")
    freeze(g)
    g.wait(1)


def saved(g):
    path = os.path.join(g.dir, "Save", "Games", "save_999.piz")
    os.path.exists(path) and os.remove(path)
    g.ask("quicksave")
    g.until(lambda: os.path.exists(path), 15, "quick save")
    g.wait(0.5)
    with open(path, "rb") as f: return f.read()


def shot(g, name):
    path = os.path.join(g.dir, name + ".png")
    g.shot(path)
    return path


class Play:
    """One run: a list of steps, each with what is visible after it."""

    def __init__(self, options, file, driver, clicks=None):
        self.steps, self.clicks, self.replay, self.in_game = [], [], clicks, None
        self.random = 0
        self.shots = os.path.join(options.shots, os.path.basename(file) or "menu", driver)
        os.makedirs(self.shots, exist_ok=True)
        self.g = Game(os.path.join(options.drivers, driver), options.game, 0, log=os.path.join(self.shots, "log.txt"))

    def step(self, name, x, y, wait=0.5):
        g = self.g
        if not self.random: self.random = g.call(0x552398, 0) + 0x14        # state of the random numbers, of the thread that serves the windows
        g.poke(self.random, len(self.steps) + 1)        # the same names and proposals in both runs
        self.clicks.append((name, x, y))
        g.click(x, y, wait=0.15)
        freeze(g)
        g.move(*REST, wait=wait)
        freeze(g)
        windows = [(i, r, [e for e in elements if e[2]]) for i, r, elements in g.windows()]
        picture = os.path.join(self.shots, f"{len(self.steps):04d}-{name}.png")
        g.shot(picture)
        self.steps.append((name, g.scene, windows, picture))
        return windows

    def pages(self):
        """Every page; on it everything in the panel that can be pressed."""
        for scene, (x, y) in ICONS.items():
            self.step(f"scene{scene}", x, y, wait=1.2)
            if self.g.scene != scene: continue          # there is no restaurant to show, for example
            tabs = {t + b for _, _, elements in self.g.windows() for _, _, visible, (l, t, r, b) in elements if visible and l < 580 < r and b - t < 50}
            for tab, ty in enumerate(TABS):
                if not any(abs(m // 2 - ty) < 12 for m in tabs): continue
                windows = self.step(f"scene{scene}-tab{tab}", 580, ty)
                done = set()
                for _, _, elements in windows:
                    for number, kind, _, (l, t, r, b) in elements:
                        place = ((l + r) // 2, (t + b) // 2)
                        if place in done or l < PANEL or t < 250 or r - l > 130 or b - t > 60 or not (0 <= place[0] < 800 and place[1] < 600): continue
                        done.add(place)
                        self.step(f"scene{scene}-tab{tab}-element{number}", *place, wait=0.25)
                        if self.g.scene != scene or number in (1, 2): self.step("back", *ICONS[scene], wait=0.8); self.step("again", 580, ty)

    def main_menu(self):
        for i, y in enumerate((27, 68, 111, 153, 195)):
            self.press_all(f"menu{i}", self.step(f"menu{i}", 698, y, wait=1))
            self.step("back", 698, 195 if y == 27 else 27, wait=1)

    def press_all(self, name, windows, most=60):
        """Everything but the buttons at the edges that lead away."""
        done = set()
        for _, _, elements in windows:
            for number, _, _, (l, t, r, b) in elements:
                place = ((l + r) // 2, (t + b) // 2)
                if place in done or len(done) == most or t < 215 and l > 540 or t > 505 or r - l > 300 or b - t > 200 or place[0] >= 800: continue
                done.add(place)
                self.step(f"{name}-element{number}", *place, wait=0.25)

    def results(self):
        """The game is over: its pages, then the main menu."""
        g = self.g
        g.call(0x4850A0, g.gle, RESULTS, 0)
        for i in range(8):
            g.wait(1.5)
            if not g.gle: break
            self.press_all(f"results{i}", self.step(f"results{i}", *REST, wait=0.5), most=25)
            if not g.gle: break
            self.step("next", 698, 571, wait=1.5)

    def run(self, file):
        g = self.g
        if not file:
            g.menu()
            self.main_menu()
            return
        g.menu(); g.free_game(); load(g, file)
        self.first = saved(g)
        if self.replay is None: self.pages()
        else:
            for name, x, y in self.replay: self.step(name, x, y, wait=1.2 if name.startswith("scene") and "-" not in name else 0.8 if name == "back" else 0.5 if name == "again" or "element" not in name else 0.25)
        self.in_game = list(self.clicks)
        self.step("end", *ICONS[1], wait=1.2)
        self.last = saved(g)
        self.results()


def points(path):
    from PIL import Image
    return Image.open(path).convert("RGB")


def different(a, b):
    """Share of different points of the map, and the area of the panel that differs. The small map shows moving people, too."""
    from PIL import Image, ImageChops
    x, y = points(a), points(b)
    d = ImageChops.difference(x, y).convert("L").point(lambda v: 255 if v else 0)
    left = d.crop((0, 0, PANEL - 30, 551))
    for (l, t, r, b), most in (((PANEL, 0, 800, 28), 0), ((PANEL, 170, 800, 212), VERMIN), ((PANEL, 212, 800, 551), 0), ((0, 551, 800, 600), VERMIN)):
        if d.crop((l, t, r, b)).histogram()[255] > most and (box := d.crop((l, t, r, b)).getbbox()): return left.histogram()[255] / (left.width * left.height), (box[0] + l, box[1] + t, box[2] + l, box[3] + t)
    return left.histogram()[255] / (left.width * left.height), None


def compare(options, file):
    name, problems = os.path.basename(file) or "main menu", []
    plays = []
    try:
        for driver in ("original_driver", "widescreen_driver"):
            p = Play(options, file, driver, plays[0].in_game if plays else None)
            plays.append(p)
            try: p.run(file)
            finally: p.g.close()
    except Exception as e:
        problems.append("".join(traceback.format_exception(e, limit=-3)))
        try:
            with open(plays[-1].g.logfile) as f: problems.append("".join(f.readlines()[-12:]))
        except OSError: pass
    if len(plays) == 2:
        a, b = plays
        most = 0
        for i, (x, y) in enumerate(zip(a.steps, b.steps)):
            hide_walkers(x, y)
            if (x[1], [w[1:] for w in x[2]]) != (y[1], [w[1:] for w in y[2]]):      # their numbers only count how many there were
                problems.append(f"step {i} {x[0]}: other windows (scene {x[1]} and {y[1]}): " + first_difference(x[2], y[2]))
            share, area = different(x[3], y[3])
            most = max(most, share)
            if not area and x[1] not in ICONS and share > 0.0005: area = f"the left, {share:.2%}"
            if area: problems.append(f"step {i} {x[0]}: other picture at {area}, {os.path.basename(x[3])}")
        for what in ("first", "last"):
            if hasattr(b, what):
                x, y = getattr(a, what), getattr(b, what)
                print(f"[{name}] saved game ({what}): {len(x)} and {len(y)} bytes; different: {different_parts(x, y)}", flush=True)
        print(f"[{name}] {len(b.steps)} of {len(a.steps)} steps, at most {most:.1%} of the map different", flush=True)
    for p in problems[:MOST_LINES]: print(f"[{name}] {p}", flush=True)
    if len(problems) > MOST_LINES: print(f"[{name}] and {len(problems) - MOST_LINES} more", flush=True)
    return not problems


def hide_walkers(*steps):
    """The page about renting a building shows who walks past at the moment: figures in a table."""
    from PIL import ImageDraw
    figures = [e for _, _, windows, _ in steps for _, _, elements in windows for e in elements if e[0] in WALKERS]
    if not figures: return
    for _, _, windows, picture in steps:
        for _, _, elements in windows: elements[:] = [e for e in elements if e[0] not in WALKERS]
        image = points(picture)
        for *_, place in figures: ImageDraw.Draw(image).rectangle(place, fill=0)
        image.save(picture)


def different_parts(a, b):
    """Of two saved games, by the parts that the directory behind their head names."""
    HEAD, NAMES = 0xF0, ("cities", "game and maps", "characters", "players", "cars", "companies", "people", "end")
    def parts(save):                                    # the directory has the ends of the parts
        found, at = {"head": save[:HEAD]}, HEAD + 32
        for end, i in sorted((end, i) for i, end in enumerate(struct.unpack_from("<8I", save, HEAD))):
            found[NAMES[i]] = save[at:end]
            at = end
        return found
    x, y = parts(a), parts(b)
    return ", ".join(f"{n} ({len(x[n])} and {len(y.get(n, b''))} bytes, {sum(p != q for p, q in zip(x[n], y.get(n, b'')))} different)" for n in x if x[n] != y.get(n)) or "nothing"


def first_difference(a, b):
    if len(a) != len(b): return f"{[w[1] for w in a]} and {[w[1] for w in b]}"
    for (n, r, e), (_, s, f) in zip(a, b):
        if r != s: return f"window {n} at {r} and {s}"
        only = [x for x in e if x not in f][:3], [x for x in f if x not in e][:3]
        if any(only): return f"window {n}: {only[0]} and {only[1]}"
    return "order"


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--drivers", required=True, help="folder with widescreen_driver and original_driver")
    p.add_argument("--game", default=os.environ.get("PC2_GAME_DIR", ""))
    p.add_argument("--saves", default=os.environ.get("PC2_SAVE_DIR", ""))
    p.add_argument("--only", default="")
    p.add_argument("--shots", required=True)
    p.add_argument("--jobs", type=int, default=4)
    options = p.parse_args()
    if not os.path.isdir(options.game) or not os.path.isdir(options.saves):
        print("SKIPPED: no game or no saved games")
        return 77
    options.drivers, options.game = os.path.abspath(options.drivers), os.path.abspath(options.game)
    files = [""] * (not options.only or "menu" in options.only.split(",")) + [os.path.join(options.saves, f) for f in sorted(os.listdir(options.saves)) if f.endswith(".piz") and (not options.only or f[:-4] in options.only.split(","))]
    with ThreadPoolExecutor(options.jobs) as pool: results = list(pool.map(lambda f: compare(options, f), files))
    print(f"{sum(results)} of {len(results)} saved games equal")
    return not all(results)


if __name__ == "__main__":
    sys.exit(main())
