#!/usr/bin/env python3
"""Plays the game in a sanitizer build and collects what the sanitizers report. Exit code 77 (skipped) without game data.

    sanitize.py --driver build/linux-asan/tests/widescreen/widescreen_driver --out DIR [--only menu,pages,days,wide,long] [--saves DIR] [--file NAME,...]
                [--minutes N] [--seeds N] [--jobs N]

menu: every page of the main menu. pages: every saved game, every page and everything on it, saving, the results. days: every saved game and a new one of
every kind at eight times the speed under random clicks, with saving and loading. wide: the same in the wide view. long: tests/game/long_play
from every saved game and in new games, as fast as the computer can, with loading again and again (--days). Every kind of report is told once,
with the number of times and the first log that has it.
"""
import argparse, os, random, re, shutil, subprocess, sys, time, traceback
from concurrent.futures import ThreadPoolExecutor
import live
from game import Crashed, Game
from with_original import Play

REPORT = re.compile(r"ERROR: AddressSanitizer|runtime error:|WARNING: ThreadSanitizer|fault in the game|ERROR: game heap|has no native version|Assertion '")
PLACE = re.compile(r"((?:src|tests)/[\w/]+\.(?:cpp|h|S):\d+)")

def settings():
    """The program goes on after a report, so that one run finds many."""
    for name, value in (("ASAN_OPTIONS", "detect_leaks=0:halt_on_error=0:detect_stack_use_after_return=1"), ("UBSAN_OPTIONS", "print_stacktrace=1"),
                        ("TSAN_OPTIONS", f"halt_on_error=0:exitcode=0:second_deadlock_stack=1:history_size=4:suppressions={os.path.dirname(os.path.abspath(__file__))}/tsan.supp")):
        os.environ[name] = ":".join(filter(None, (os.environ.get(name), value)))

def reports(log):
    """(what it is about, its text) for every report of a log."""
    with open(log, errors="replace") as f: lines = f.read().split("\n")
    starts = [i for i, line in enumerate(lines) if REPORT.search(line)] + [len(lines)]
    for a, b in zip(starts, starts[1:]):
        text = lines[a:min(b, a + 120)]
        frames = [PLACE.search(line) for line in text]
        first = re.sub(r"0x[0-9a-f]+|==\d+==|pid=\d+|\b\d{3,}\b", "#", lines[a])[:160]
        if "ThreadSanitizer" in first:                  # both sides of the race
            sides = [i for i, line in enumerate(text) if re.match(r"  (Atomic |Previous )?(atomic )?(write|read) of", line, re.I)]
            places = [next((m[1] for m in frames[i:] if m), "?") for i in sides]
        else: places = list(dict.fromkeys(m[1] for m in frames if m and "heap_check" not in m[1]))
        yield (REPORT.search(first)[0] if REPORT.search(first) else first) + " " + " < ".join(places[:2]), "\n".join(text)

def load(g, file):
    folder = os.path.join(g.dir, "Save", "Games")
    os.makedirs(folder, exist_ok=True)
    shutil.copy(file, os.path.join(folder, "save_999.piz"))
    year = g.u32(g.gle + 0x94) + 4
    g.poke(year, 60000)
    g.ask("quickload")
    def loaded():
        clock = g.u32(g.gle + 0x94) if g.gle else 0
        return clock and g.u32(clock + 4) & 0xFFFF != 60000 and g.scene == 1 and not g.u32(g.gle + 0x2DC)
    g.until(loaded, 120, f"load {file}")

def days(options, file, seed, width, log):
    g = Game(options.driver, options.game, width, log=log)
    check = live.Check(os.path.basename(log))
    try:
        g.menu()
        kind = random.Random(seed).randrange(4)
        if not file and kind == 3: g.campaign()
        else: g.free_game(0 if file else kind)
        if file: load(g, file)
        live.soak(g, check, None, options.minutes, f"{os.path.basename(file)} {seed}", speed=8)
    finally: g.close()

def long(options, file, seed, log):
    rnd = random.Random(f"{os.path.basename(file)} {seed}")
    command = [options.long_play, options.game, "--seed", seed, "--days", options.days, "--user", "both", "--every", rnd.choice((3, 5, 6)), "--reload", rnd.choice((7, 13, 30)), "--out", log[:-4] + ".jsonl"]
    if file: command += ["--load", file]
    else: command += ["--city", rnd.choice(("lon", "ber", "mad", "mos", "par", "rio", "rom", "syd", "tok", "yor")), "--rivals", rnd.randrange(1, 6), "--headquarters", rnd.choice((3, 6)), "--difficulty", rnd.randrange(1, 6),
                      "--money", rnd.choice((0, 50000))]
    with open(log, "w") as f: code = subprocess.run([str(c) for c in command], stdout=f, stderr=subprocess.STDOUT, timeout=3600).returncode
    if code: raise Crashed(f"long_play ended with {code}, see {log}")

def play(options, kind, file, seed):
    name = "-".join(filter(None, (kind, os.path.basename(file)[:-4], str(seed) if kind in ("days", "wide", "long") else "")))
    log = os.path.join(options.out, name + ".log")
    try:
        if kind in ("menu", "pages"):
            options.shots = os.path.join(options.out, "shots")
            p = Play(options, file, os.path.basename(options.driver))
            log = p.g.logfile
            try: p.run(file)
            finally: p.g.close()
        elif kind == "long": long(options, file, seed, log)
        else: days(options, file, seed, 0 if kind == "days" else 1066, log)
        problem = ""
    except Exception as e: problem = "".join(traceback.format_exception(e, limit=-3))
    found = list(reports(log))
    print(f"[{name}] {len(found)} reports" + (f"\n{problem}" if problem else ""), flush=True)
    return log, found, problem

def main():
    p = argparse.ArgumentParser()
    p.add_argument("--driver", required=True)
    p.add_argument("--game", default=os.environ.get("PC2_GAME_DIR", ""))
    p.add_argument("--saves", default=os.environ.get("PC2_SAVE_DIR", ""))
    p.add_argument("--out", required=True)
    p.add_argument("--only", default="menu,pages,days,wide")
    p.add_argument("--file", default="", help="only these saved games; new: a new game")
    p.add_argument("--minutes", type=float, default=5, help="of random clicks")
    p.add_argument("--seeds", type=int, default=1)
    p.add_argument("--first-seed", type=int, default=0)
    p.add_argument("--jobs", type=int, default=6)
    p.add_argument("--days", type=int, default=2, help="of a long game")
    options = p.parse_args()
    if not os.path.isdir(options.game) or not os.path.isdir(options.saves):
        print("SKIPPED: no game or no saved games")
        return 77
    settings()
    os.makedirs(options.out, exist_ok=True)
    options.driver, options.game = os.path.abspath(options.driver), os.path.abspath(options.game)
    options.drivers = os.path.dirname(options.driver)
    options.long_play = os.path.join(options.drivers, "../game/long_play")
    names = options.file.split(",") if options.file else []
    files = [os.path.join(options.saves, f) for f in sorted(os.listdir(options.saves)) if f.endswith(".piz") and (not names or f[:-4] in names)]
    parts, new = options.only.split(","), [""] * (not names or "new" in names)
    jobs = [("menu", "", 0)] * ("menu" in parts) + [("pages", f, 0) for f in files if "pages" in parts]
    seeds = range(options.first_seed, options.first_seed + options.seeds)
    jobs += [(kind, f, seed) for kind in ("days", "wide", "long") if kind in parts for f in files for seed in seeds]
    jobs += [(kind, "", seed) for kind in ("days", "wide", "long") if kind in parts and new for seed in range(options.first_seed, options.first_seed + 4 * options.seeds)]
    with ThreadPoolExecutor(options.jobs) as pool: results = list(pool.map(lambda j: play(options, *j), jobs))
    kinds = {}
    for log, found, _ in results:
        for kind, text in found: kinds.setdefault(kind, []).append((log, text))
    for kind, all_of_it in sorted(kinds.items(), key=lambda k: -len(k[1])): print(f"{len(all_of_it)} x {kind}   [{all_of_it[0][0]}]")
    ended = sum(bool(problem) for _, _, problem in results)
    print(f"{len(results)} runs, {ended} of them ended early, {len(kinds)} kinds of reports")
    return bool(kinds or ended)

if __name__ == "__main__":
    sys.exit(main())
