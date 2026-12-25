#!/usr/bin/env python3
"""Runs many long games with long_play and tells what went wrong and what differs from the original. Exit code 77 (skipped) without game data.

    long_play.py play     --program build/.../long_play --out DIR [--days N] [--only TEXT,...] [--jobs N] [--code alone]
    long_play.py compare  --program ... --out DIR --runs N --days N     distributions, original against native, from the same saved games
    long_play.py exchange --program ... --out DIR                       saved with one, played on with the other
    long_play.py speed    --program ... --out DIR                       processor time, start and memory
    long_play.py report   --out DIR                                     the comparison once more from what is there

Each run leaves NAME.jsonl (a line for every played day) and NAME.log. All of them use the saved games in PC2_SAVE_DIR.
"""
import argparse, json, math, os, statistics, subprocess, sys, time
from concurrent.futures import ThreadPoolExecutor

TOWNS = ("lon", "ber", "mad", "mos", "par", "rio", "rom", "syd", "tok", "yor")
MISSIONS = 10
INCOMES = {20: "former restaurants", 21: "furniture sold", 23: "other income", 24: "prizes", 25: "protection money"}
EXPENSES = ("warehouse rent", "rent", "building", "headquarters", "furniture", "repairs", "cooks", "waiters", "managers", "planning", "guards", "training", "ingredients", "helpers", "expense 14",
            "company advertising", "restaurant advertising", "posters", "free meals", "purchasing", "mayor", "police", "interest", "crime", "penalties")
GROUPS = ("kids", "teens", "students", "louts", "yuppies", "big shots", "gothics", "tourists")
ROLES = {10: "officials", 13: "policemen", 14: "cleaners", 16: "job seekers", 17: "cooks", 18: "managers", 19: "waiters", 20: "errand boys", 22: "punks", 23: "guards", 26: "rats", 27: "cockroaches",
         28: "woodworms", 29: "gangsters", 30: "thugs", 31: "couriers", 32: "exterminators"}


def run(options, name, arguments, code=None):
    """One game. Returns its days, its events and what it says at the end."""
    out, log = (os.path.join(options.out, name + end) for end in (".jsonl", ".log"))
    if os.path.exists(out): os.remove(out)
    command = [options.program, options.game, "--out", out, "--code", code or options.code]
    for key, value in arguments.items(): command += ["--" + key.replace("_", "-"), str(value)]
    begun = time.time()
    with open(log, "w") as f:
        try: status = subprocess.run(command, stdout=f, stderr=f, timeout=options.timeout, env=dict(os.environ, SDL_AUDIO_DRIVER="dummy")).returncode
        except subprocess.TimeoutExpired: status = "timeout"
    result = read(out)
    result.update(name=name, status=status, seconds=time.time() - begun)
    return result


def read(out):
    days, events = [], []
    if os.path.exists(out):
        with open(out) as f:
            for line in f:
                try: entry = json.loads(line)
                except ValueError: continue
                (events if "event" in entry else days).append(entry)
    end = next((e for e in events if e["event"] == "end"), {"text": "no end", "result": 1})
    return dict(days=days, events=events, end=end)


def warnings(options, name):
    """What the program told in its log, without what is usual."""
    with open(os.path.join(options.out, name + ".log")) as f:
        return [line.strip() for line in f if (" error " in line or " warning " in line)]


def saves(options):
    found = {f[:-4]: os.path.join(options.saves, f) for f in sorted(os.listdir(options.saves)) if f.endswith(".piz")}
    return found


# ---- playing everything -------------------------------------------------------------------------------------------------------------
def games(options):
    d = options.days
    for m in range(MISSIONS):
        for end in ("win", "lose"): yield f"mission-{m}-{end}", dict(mission=m, days=d, user="both", end=end, money=30_000, seed=m + 1)
        yield f"mission-{m}-poor", dict(mission=m, days=d, user="both", end="bankrupt", seed=m + 101)
    yield "campaign", dict(mission=0, missions=MISSIONS, days=1, user="owner", end="win", money=30_000)
    for i, town in enumerate(TOWNS):
        for rivals in range(1, 6): yield f"free-{town}-{rivals}", dict(city=town, rivals=rivals, headquarters=(i + rivals) % 7, days=d, user="both", money=100_000 if rivals % 2 else 0, seed=i * 10 + rivals)
    for name, path in saves(options).items():
        yield f"save-{name}", dict(load=path, days=d * 3, user="both", every=6, money=50_000)
        yield f"months-{name}", dict(load=path, days=d * 10, user="none")
        yield f"reload-{name}", dict(load=path, days=d * 2, user="owner", every=4, reload=8, money=50_000)
    yield "crime", dict(city="yor", rivals=5, headquarters=6, difficulty=5, days=d * 5, user="both", money=2_000_000, every=4)
    yield "debts", dict(city="ber", rivals=3, days=d, user="visitor", end="bankrupt")
    yield "years", dict(city="lon", rivals=5, headquarters=4, days=d * 25, user="owner", every=12, money=50_000)


def play(options):
    wanted = [(n, a) for n, a in games(options) if not options.only or any(o in n for o in options.only.split(","))]
    with ThreadPoolExecutor(options.jobs) as pool: results = list(pool.map(lambda g: run(options, *g), wanted))
    bad = 0
    print(f"{'game':28} {'days':>5} {'games':>5} {'pressed':>7} {'pages':>5} {'memory MB':>14} {'seconds':>8}  end")
    for r in results:
        end, failed = r["end"], r["status"] != 0 or r["end"].get("result", 1)
        bad += bool(failed)
        first = r["days"][0]["memory"] if r["days"] else 0
        print(f"{r['name']:28} {end.get('days', len(r['days'])):5} {end.get('games', 0):5} {end.get('presses', 0):7.0f} {end.get('pages', 0):5.0f} {first:6.0f} to {end.get('memory', 0):4.0f} {r['seconds']:8.0f}  "
              + (f"FAILED ({r['status']}): {end['text'][:100]}" if failed else "ok"))
        for line in warnings(options, r["name"])[:3]: print("    " + line[:200])
    seen = sorted({p for r in results for p in r["end"].get("seen", [])})
    done = {}
    for r in results:
        for what, n in r["end"].get("done", {}).items(): done[what] = done.get(what, 0) + n
    print(f"{len(results) - bad} of {len(results)} games ended well; {sum(len(r['days']) for r in results)} days; {len(seen)} different pages: {' '.join(seen)}")
    print("the user", ", ".join(f"{what} {int(n)}" for what, n in sorted(done.items())))
    return bad


# ---- comparing rules ------------------------------------------------------------------------------------------------------------------
def values(days):
    """What a run came to: a number for every name. Sums over the days, or the state at the end."""
    v, last = {}, days[-1]
    def add(name, x): v[name] = v.get(name, 0) + (x or 0)
    for day in days:
        for c in day["companies"]:
            who = "user" if c["is_user"] else "rivals"
            for i, x in enumerate(c["income"]): add(f"{who}: " + INCOMES.get(i, "sales"), x)
            for i, x in enumerate(c["expenses"]): add(f"{who}: " + EXPENSES[i], x)
            for p in c["places"]:
                for key in ("guests", "sales", "no_seat", "waited", "sold_out", "open"): add(f"{who}: {key}", p[key])
        add("people, mean", day["people"] / len(days))
        add("unemployed, mean", day["unemployed"] / len(days))
        for i, role in ROLES.items(): add(f"{role}, mean", day["roles"][i] / len(days))
        for city in day["cities"]: add("applicants, mean", city["applicants"] / len(days))
    for c in last["companies"]:
        who = "user" if c["is_user"] else "rivals"
        for key in ("money", "restaurants", "warehouses", "recipes", "campaigns", "criminals", "headquarters", "annoyances", "attacks", "fights", "police_calls", "gangsters_lost", "gangsters_arrested", "bombs_set",
                    "kills", "contests_won", "contests_started", "reputation", "guard_level", "thug_level", "gangster_level", "anger"):
            if key in c: add(f"{who} at the end: {key}", c[key])
        places = c["places"]
        for key in ("staff", "furniture", "size", "stars"): add(f"{who} at the end: {key}", sum(p[key] for p in places))
        v.setdefault(f"{who} means", []).extend(places)
    for who in ("user", "rivals"):
        places = v.pop(f"{who} means", [])
        for key in ("rating", "menu_rating", "price_rating", "staff_rating", "room_rating", "margin"):
            if places: v[f"{who} at the end: {key}, mean"] = statistics.fmean(p[key] for p in places)
    for city in last["cities"]:
        for key in ("killed", "jailed", "fire_bombs", "police", "violations"): add(f"city at the end: {key}", city[key])
    return v


def rank_test(a, b):
    """Mann-Whitney with ties, two-sided p by the normal approximation."""
    both = sorted([(x, 0) for x in a] + [(x, 1) for x in b])
    n, m, ranks, ties, i = len(a), len(b), 0.0, 0.0, 0
    while i < len(both):
        j = i
        while j < len(both) and both[j][0] == both[i][0]: j += 1
        mean = (i + j + 1) / 2
        ranks += mean * sum(1 for k in range(i, j) if both[k][1] == 0)
        ties += (j - i) ** 3 - (j - i)
        i = j
    u = ranks - n * (n + 1) / 2
    total = n + m
    spread = math.sqrt(max(n * m / 12 * (total + 1 - ties / (total * (total - 1))), 0))
    return 1.0 if spread == 0 else math.erfc(max(abs(u - n * m / 2) - 0.5, 0) / spread / math.sqrt(2))


def comparison_runs(options):
    for name, path in saves(options).items():
        if options.only and not any(o in name for o in options.only.split(",")): continue
        for seed in range(options.runs):
            for code in ("original", options.code): yield f"{name}.{code}.{seed}", dict(load=path, days=options.days, user="none", seed=seed), code


def compare(options):
    wanted = list(comparison_runs(options))
    with ThreadPoolExecutor(options.jobs) as pool: results = list(pool.map(lambda w: run(options, *w), wanted))
    failed = [r for r in results if r["status"] != 0]
    for r in failed: print(f"{r['name']} FAILED ({r['status']}): {r['end']['text'][:200]}")
    return report(options) or len(failed)


def report(options):
    """A table of all values that differ more than chance explains. Bonferroni for the number of values of all games together."""
    groups = {}
    for f in sorted(os.listdir(options.out)):
        parts = f.split(".")
        if len(parts) != 4 or parts[3] != "jsonl": continue
        r = read(os.path.join(options.out, f))
        if r["days"] and not r["end"].get("result", 1): groups.setdefault(parts[0], {}).setdefault("original" if parts[1] == "original" else "native", []).append(values(r["days"]))
    rows = []
    for game, both in groups.items():
        if len(both) != 2: continue
        for key in sorted(set().union(*both["original"], *both["native"])):
            a, b = ([v.get(key, 0) for v in both[code]] for code in ("original", "native"))
            rows.append((rank_test(a, b), game, key, a, b))
        print(f"{game}: {len(both['original'])} runs of the original, {len(both['native'])} native")
    limit = 0.01 / max(len(rows), 1)
    # The same value in all games together (Fisher), which finds small differences that always go the same way.
    together = {}
    for p, _, key, a, b in rows: together.setdefault(key, []).append((max(p, 1e-300), statistics.fmean(b) >= statistics.fmean(a)))
    print(f"\n{len(rows)} values; a difference counts below p = {limit:.1e}\n{'p':>8}  {'game':18} {'value':44} {'original (mean, spread)':>28} {'native':>28}")
    spread = lambda x: f"{statistics.fmean(x):14.1f} {statistics.pstdev(x):12.1f}"
    significant = 0
    for p, game, key, a, b in sorted(rows, key=lambda r: r[0])[:options.lines]:
        significant += p < limit
        print(f"{p:8.1e}{'*' if p < limit else ' '} {game:18} {key:44} {spread(a):>28} {spread(b):>28}")
    print("\nall games together")
    for key, ps in sorted(together.items(), key=lambda kv: combined([p for p, _ in kv[1]]))[:options.lines // 2]:
        print(f"{combined([p for p, _ in ps]):8.1e}  {key:44} native is larger in {sum(up for _, up in ps)} of {len(ps)}")
    return significant


def combined(ps):
    """Fisher: chi-square of -2 sum ln p with 2k degrees of freedom."""
    half, term, total = -sum(math.log(p) for p in ps), 1.0, 1.0
    for i in range(1, len(ps)):
        term *= half / i
        total += term
    return min(1.0, math.exp(-half) * total)


# ---- saved games of the one in the other ---------------------------------------------------------------------------------------------------
def exchange(options):
    bad = 0
    def one(item):
        name, path = item
        results = []
        for first, second in ((options.code, "original"), ("original", options.code)):
            kept = os.path.abspath(os.path.join(options.out, f"{name}-by-{first}.piz"))
            a = run(options, f"exchange-{name}-{first}-saves", dict(load=path, days=options.days, user="owner" if first == options.code else "none", every=6, save_to=kept), first)
            b = run(options, f"exchange-{name}-{second}-plays-on", dict(load=kept, days=options.days, user="none"), second)
            results.append((f"{name}: saved by {first}, played on by {second}", a, b))
        return results
    chosen = [s for s in saves(options).items() if not options.only or any(o in s[0] for o in options.only.split(","))]
    with ThreadPoolExecutor(options.jobs) as pool: all_results = [r for rs in pool.map(one, chosen) for r in rs]
    for title, a, b in all_results:
        fine = a["status"] == 0 and b["status"] == 0 and a["days"] and b["days"]
        bad += not fine
        print(f"{title}: " + (f"{len(a['days'])} and {len(b['days'])} days" if fine else f"FAILED: {a['end']['text'][:100]} / {b['end']['text'][:100]}"))
    return bad


# ---- speed -------------------------------------------------------------------------------------------------------------------------------
def speed(options):
    print(f"{'game':16} {'code':9} {'start s':>8} {'CPU s for a day':>16} {'real s for a day':>17} {'MB after first':>15} {'and last day':>13}")
    for name, path in saves(options).items():
        if options.only and not any(o in name for o in options.only.split(",")): continue
        for code in ("original", options.code):
            r = run(options, f"speed-{name}-{code}", dict(load=path, days=options.days, user="none"), code)
            days = r["days"]
            if r["status"] or len(days) < 2: print(f"{name:16} {code:9} FAILED: {r['end']['text'][:100]}"); continue
            start = next(e["time"] for e in r["events"] if e["event"] == "first picture")
            n = len(days) - 1
            print(f"{name:16} {code:9} {start:8.2f} {(days[-1]['cpu'] - days[0]['cpu']) / n:16.2f} {(days[-1]['time'] - days[0]['time']) / n:17.2f} {days[0]['memory']:15.1f} {days[-1]['memory']:13.1f}")
    return 0


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("what", choices=("play", "compare", "exchange", "speed", "report"))
    p.add_argument("--program", default="")
    p.add_argument("--game", default=os.environ.get("PC2_GAME_DIR", ""))
    p.add_argument("--saves", default=os.environ.get("PC2_SAVE_DIR", ""))
    p.add_argument("--out", required=True)
    p.add_argument("--code", default="alone", choices=("alone", "native", "original"))
    p.add_argument("--only", default="")
    p.add_argument("--days", type=int, default=3)
    p.add_argument("--runs", type=int, default=10)
    p.add_argument("--jobs", type=int, default=8)
    p.add_argument("--timeout", type=int, default=3600)
    p.add_argument("--lines", type=int, default=40)
    options = p.parse_args()
    os.makedirs(options.out, exist_ok=True)
    if options.what != "report" and (not os.path.isdir(options.game) or not os.path.isdir(options.saves)):
        print("SKIPPED: no game or no saved games")
        return 77
    options.program = os.path.abspath(options.program)
    return 1 if globals()[options.what](options) else 0


if __name__ == "__main__":
    sys.exit(main())
