"""Plans, generates and checks the small art: icons, ingredients, furniture, portraits, building thumbnails."""
import json
import re
from collections import defaultdict

import cv2
import numpy as np

from . import assets, codex, family, merge, sheet, upscale
from .assets import ART

GEN = ART / "gen"
STATE = ART / "gen.json"

# Pieces that tile or are pure lines, digits and masks: the deterministic version is exact and has no seams.
SKIP = re.compile(r"^(textpb|texto_|textpbtransp|sc_|sl\d|slhor|scspezial|scvertical|tab\d|tabhq|tabpb|numb|scala|trenn|hilfsst|fuellb|"
                  r"rain_|mask|colorwindow|clip|lost|dummy(sprite)?$|textzeile|leuchtfeld|persoplan|perbalk|zutatenraster|request_outl|"
                  r"rahmen\d|uebmana_1|citybut|persoslider\w+_0[0-5]|bauenpb|moebelpb|zutabpb|fotodummy|logofenster|zoomueber|foto$|"
                  r"lampe_versaut|lampe_new|loch|polizistloch|polizeiautoloch|polizeihausloch|messagedummy)")

GROUPS = [
    # name, pattern on the archive path, note for the prompt
    ("large", r"^sprites/(ofen|gun_|mauerbogen|uebman|wachenu|tabhq)|^pictures/stadtueberl", "These are parts of game panels: paper with symbols, a brick arch, an oven, parts of a pistol sight."),
    ("tabs", r"^sprites/(r_|hilfebutton|help_|hpb)", "These are notebook register tabs and button labels from a management game: black pictograms on coloured leather or paper, some held by metal rings."),
    ("buttons", r"^sprites/(pb|sk(?!_personal)|rb|zoom_|karte|undo|redo|piloesch|sch|panzer|new|wachb)", "These are bevelled game buttons with black or coloured pictograms and a soft dark shadow at the lower right."),
    ("lamps", r"^sprites/(bewertung|anz_|knopf|sp_ring|sl|star|medaill|geschlecht|tabellen)", "These are small round indicator lamps, pie dials, knobs, rings and symbols."),
    ("logos", r"^sprites/(playlog|logos)", "These are comic company logos on coloured sunburst backgrounds or alone."),
    ("icons", r"^sprites/(brief|blase|ff_|symb|zutaticons|stimmungs|glossar|dummy_rest|duech|ratte|wurm|kakerl|persoueber_|m_h_|poliz|"
              r"pistole|uzi|sniper|bazooka|maschinen|schl|scharf|punki|wache|mitgl|lieferant|uhr|s_paris|m_s_paris|zutatenr|fotor|moebelr|logor|ring)", "These are small game icons and symbols."),
    ("ingredients", r"^sprites/(zutaten/|zmi_)", "These are pizza ingredients: photographic-looking food, cut pieces and spices."),
    ("faces", r"^sprites/pizzaimages/", "These are interchangeable parts of cartoon portraits (heads without features, hair, eyes with nose, mouths). They must keep their exact position and size, because the game stacks them."),
    ("people", r"^sprites/m_(?!h_|s_|bau)", "These are cartoon characters and symbols of character groups."),
    ("menus", r"^sprites/moebel/|^sprites/menu_", "These are small pictures of restaurant furniture, floor samples and wall samples."),
    ("houses", r"^sprites/(buildings/|m_h_|mg_|m_w_|w_|m_s_)", "These are tiny pictures of city buildings in isometric view."),
    ("furniture", r"^isodaten/sprites/(stuhl|tisch|ofen|geraet|deko|kueche|tresen|trennwand)", "These are pieces of restaurant furniture and equipment in isometric view, each from several directions."),
]


# What the pack ships: the interface. Everything else stays under .local/art/deferred (README.md).
INTERFACE = re.compile(r"^sprites/(r_|hilfebutton|help_|hpb|pb|sk(?!_personal)|rb|zoom|karte|undo|redo|piloesch|schl|schu|scharf|panzer|new|wach|bewertung|anz_|knopf|sp_ring|"
                       r"sl|sc_|scspezial|scvertical|star_|medaill|geschlecht|tabellen|playlog|logos|logorahmen|brief|blase|ff_|symb|zutaticons|zutatenrahmen|"
                       r"stimmungs|glossar_persblasen|glossarrahmen|duech|ratte|wurm|kakerlake|perso|perbalk|poliz|pistole|uzi|sniper|bazooka|maschinen|punki|mitgl|"
                       r"lieferant|uhr|fotor|foto\.|moebelrahmen|ring|m_(bonzen|fatman|grufties|kids|koch|laufbursche|manager|prolls|promies|service|studies|teens|"
                       r"touries|yuppies)\.|mauerbogen|uebman|tabhq|tabpb|textpb|texto_|textzeile|citybut|leuchtfeld|rahmen|numb|scala|trennzeile|messaged|"
                       r"dummy_rest_08|submenue|hscreenzoom|pe_rq_loading|logofenster|bg001|pe_sub_startscreen)|^pictures/(stadtueberl|submenue|pe_startscreen)")


def group_of(img):
    if img.kind != "spr" or img.w * img.h > 130000 or min(img.w, img.h) < 5 or SKIP.match(img.stem):
        return None
    if not visible(img):
        return None
    return next((g for g, pattern, _ in GROUPS if re.match(pattern, img.name)), None)


# Drawings that the upscaled template already misreads: sent as plain enlargements, one sheet each, with a remark.
SPECIAL = {
    r"^r_missionen": "The flag on each tab is a chequered racing flag: a regular chequerboard of small black and light squares with sharp corners, never dots.",
}


# Seen and turned down: floor samples whose template already had invented cracks. The deterministic version stays.
REJECTED = re.compile(r"^menu_boden")


def visible(img):
    """False for flat fields and key-coloured placeholders."""
    a = img.rgba()
    v = a[a[..., 3] > 40][:, :3].astype(np.float32)
    return len(v) > 20 and v.std(axis=0).max() > 6 and not (np.abs(v.mean(axis=0) - (255, 0, 255)).max() < 20)


def scale_for(img):
    m = max(img.w, img.h)
    return 9 if m <= 14 else 7 if m <= 24 else 6 if m <= 44 else 5 if m <= 70 else 4 if m <= 110 else 3.4 if m <= 260 else 1100 / m


def plan():
    """{group: [(master, variants)]} for every picture the generator handles."""
    pools = defaultdict(list)
    for i in assets.images().values():
        g = group_of(i)
        if g:
            pools[g].append(i)
    return {g: family.groups(pools[g]) for g, *_ in GROUPS if pools[g]}


def sheets_for(group, masters, tag, note):
    by_scale = defaultdict(list)
    for m in masters:
        by_scale[scale_for(m)].append(m)
    out = []
    for s, items in sorted(by_scale.items(), reverse=True):
        items.sort(key=lambda i: (-(i.h // 6), i.name))
        for n, cells in enumerate(sheet.layout(items, s, gutter=52)):
            out.append(sheet.Sheet(f"{tag}-{group}-{s:g}-{n:02}", cells, note))
    return out


def result(h):
    return GEN / h[:2] / f"{h}.png"


def load_state(path=STATE):
    return json.loads(path.read_text()) if path.exists() else {}


def save_state(s, path=STATE):
    tmp = path.with_suffix(".tmp")
    tmp.write_text(json.dumps(s, indent=0, sort_keys=True))
    tmp.rename(path)


def generated(sheets, workers):
    """(sheet, output) in order; the layout is stored with the job, so results can be judged again later."""
    for s, out in zip(sheets, codex.run_all([(s.name, s.picture(), s.prompt()) for s in sheets], workers)):
        if out is not None:
            (out.parent / "cells.json").write_text(json.dumps([[k.img.hash, k.x, k.y, k.s] for k in s.cells]))
        yield s, out


def store(state, img, group, rgba, m, attempt, job):
    """Record one judged picture; a good earlier result is not replaced by a bad later one."""
    if REJECTED.match(img.stem):
        status = "rejected"
    elif merge.passes(m) and (attempt > 0 or not any(re.match(p, img.stem) for p in SPECIAL)):
        status = "generated"
        upscale.write(result(img.hash), rgba)
    elif state.get(img.hash, {}).get("status") == "generated":
        return
    else:
        status = "failed"
    state[img.hash] = {"name": img.name, "group": group, "status": status, "tries": attempt + 1, "sheet": job, **m}


def judge_again():
    """Apply the current registration, correction and gate to every sheet generated so far; nothing is generated."""
    state, known = {}, assets.images()
    result_dirs = [d for d in sorted(codex.JOBS.iterdir()) if (d / "cells.json").exists() and (d / "out.png").exists()]
    for d in result_dirs:
        cells = [sheet.Cell(known[h], x, y, s) for h, x, y, s in json.loads((d / "cells.json").read_text())]
        size = cv2.imread(str(d / "in.png")).shape
        for img, rgba, m in check(sheet.Sheet(d.name, cells, side=(size[1], size[0])), d / "out.png"):
            store(state, img, group_of(img), rgba, m, int(d.name[1]), d.name)
    save_state(state)
    n = [s["status"] for s in state.values()]
    print(f"judged {len(result_dirs)} sheets again: " + ", ".join(f"{k} {n.count(k)}" for k in sorted(set(n))), flush=True)


def check(sh, out):
    """[(image, rgba, metrics)] for the cells of one finished sheet."""
    template = cv2.imread(str(out.with_name("in.png")))[..., ::-1].astype(np.float32)
    got = cv2.imread(str(out))[..., ::-1].astype(np.float32)
    if got.shape != template.shape:
        got = cv2.resize(got, (template.shape[1], template.shape[0]), interpolation=cv2.INTER_AREA)
    got, _, _ = sheet.align(template, got, max_shift=24)
    done = []
    for c in sh.cells:
        rgb, shift, cc = merge.cut(sh, template, got, c)
        rgba, raw = merge.compose(c.img, rgb, sheet.finest(c.img))
        m = merge.judge(c.img, raw, shift, cc)
        m["stray"] = upscale.examine(c.img, rgba)["stray"]
        done.append((c.img, rgba, m))
    return done


def restore_variants():
    """Colour variants of every generated master, without generating anything."""
    state = load_state()
    for fams in plan().values():
        variants([(m, vs) for m, vs in fams if m.hash in state and vs], state)
    save_state(state)


def run(only=None, workers=6, tries=2, scope=INTERFACE):
    state = load_state()
    work = {g: f for g, fams in plan().items() if (f := [(m, vs) for m, vs in fams if scope.match(m.name)])}
    notes = {g: n for g, _, n in GROUPS}
    for g, fams in work.items():
        if only and g not in only:
            continue
        masters = [m for m, _ in fams]
        upscale.deterministic(masters + [v for _, vs in fams for v, _ in vs])
        for attempt in range(tries):
            todo = [m for m in masters if state.get(m.hash, {}).get("status") not in ("generated", "rejected")
                    and state.get(m.hash, {}).get("tries", 0) <= attempt]
            if not todo:
                continue
            special = {m.hash: note for m in todo for p, note in SPECIAL.items() if attempt and re.match(p, m.stem)}
            sheets = sheets_for(g, [m for m in todo if m.hash not in special], f"a{attempt}", notes[g])
            for note in sorted(set(special.values())):
                some = sheets_for(g, [m for m in todo if special.get(m.hash) == note], f"a{attempt}-special", notes[g] + " " + note)
                for s in some:
                    s.extra["plain"] = True
                sheets += some
            for s in sheets:
                s.strict = attempt
            print(f"{g}: attempt {attempt}, {len(todo)} pictures on {len(sheets)} sheets", flush=True)
            for s, out in generated(sheets, workers):
                if out is None:
                    continue
                for img, rgba, m in check(s, out):
                    store(state, img, g, rgba, m, attempt, out.parent.name)
                save_state(state)
        variants(fams, state)
        save_state(state)
        n = [state.get(m.hash, {}).get("status", "missing") for m in masters]
        print(f"{g}: " + ", ".join(f"{k} {n.count(k)}" for k in sorted(set(n))) + f", variants {sum(len(v) for _, v in fams)}", flush=True)
    return state


def variants(fams, state):
    for m, vs in fams:
        good = state.get(m.hash, {}).get("status") == "generated"
        for v, lmap in vs:
            if good:
                det = upscale.read(upscale.cached(v.hash))
                upscale.write(result(v.hash), family.transfer(lmap, upscale.read(result(m.hash)), v, det))
                state[v.hash] = {"name": v.name, "group": state[m.hash]["group"], "status": "transferred", "from": m.hash}
            else:
                state[v.hash] = {"name": v.name, "status": state.get(m.hash, {}).get("status", "failed"), "from": m.hash}
                result(v.hash).unlink(missing_ok=True)
