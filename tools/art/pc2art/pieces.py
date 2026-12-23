"""Interface parts that need more than one plain sheet cell: buttons and sliders that the game assembles from tiles, flat
pictograms, digit strips, and the sidebar with the status bar. Parts are put together as on screen, generated as one
picture, and cut again."""
import hashlib
import json
import re

import cv2
import numpy as np

from . import assets, codex, generate, merge, sheet, upscale
from .assets import ART

STATE = ART / "pieces.json"


class Assembly:
    """Several sprites (or crops of one) at fixed places, seen as a single picture. parts: (Image, x, y, crop or None)."""

    soft = True
    kind = "assembly"

    def __init__(self, name, parts, size=None):
        self.name = self.stem = name
        self.parts = parts
        self.w = size[0] if size else max(x + i.w for i, x, y in parts)
        self.h = size[1] if size else max(y + i.h for i, x, y in parts)
        self.hash = "asm-" + hashlib.sha1("".join(f"{i.hash}{x},{y};" for i, x, y in parts).encode()).hexdigest()[:12]

    def merge(self, get, s):
        c = np.zeros((self.h * s, self.w * s, 4), np.uint8)
        for i, x, y in self.parts:
            a = get(i)[:(self.h - y) * s, :(self.w - x) * s]
            c[y * s:y * s + a.shape[0], x * s:x * s + a.shape[1]] = a
        return c

    def rgba(self):
        return self.merge(lambda i: i.rgba(), 1)

    def det(self):
        return self.merge(lambda i: upscale.read(upscale.cached(i.hash)), 4)


class Crop:
    """A window of a larger sprite."""

    kind = "crop"

    def __init__(self, img, x, y, w, h):
        self.img, self.x, self.y, self.w, self.h = img, x, y, w, h
        self.soft, self.name = img.soft, f"{img.stem}@{x},{y}"
        self.stem = self.name
        self.hash = f"crop-{img.hash}-{x}-{y}-{w}-{h}"

    def window(self, a, s):
        return a[self.y * s:(self.y + self.h) * s, self.x * s:(self.x + self.w) * s].copy()

    def rgba(self):
        return self.window(self.img.rgba(), 1)

    def det(self):
        return self.window(upscale.read(upscale.cached(self.img.hash)), 4)


def spr(name):
    return assets.by_name()[f"sprites/{name}.spr"]


def strip(name, ends, middle, repeat=5, vertical=False):
    """start + repeat x middle + end, as the game draws them; offsets inside the canvas are kept."""
    a, b = (spr(e) for e in ends)
    m = spr(middle)
    along = lambda i: i.h if vertical else i.w
    parts, at = [], 0
    for i in [a] + [m] * repeat + [b]:
        parts.append((i, i.pos[0], at) if vertical else (i, at, i.pos[1]))
        at += along(i)
    low = min((x if vertical else y) for _, x, y in parts)
    parts = [(i, x - low, y) if vertical else (i, x, y - low) for i, x, y in parts]
    return Assembly(name, parts)


def strips():
    out = []
    for f, states in (("textpb01__", 3), ("textpb02__", 3), ("textpb03__", 3), ("textpb04__", 3), ("textpb05__", 3),
                      ("textpbtranspgelb_", 3), ("textpbtranspgruen_", 3), ("texto_o05__", 4), ("texto_o06__", 4)):
        for k in range(states):
            n = [f"{f}{k + states * p:02}" for p in range(3)]
            if all(f"sprites/{x}.spr" in assets.by_name() for x in n):
                out.append(strip(f"{f}{k}", (n[0], n[2]), n[1]))
    out.append(strip("sc", ("sc_00", "sc_02"), "sc_01"))
    out.append(strip("sl02", ("sl02_00", "sl02_02"), "sl02_01"))
    out.append(strip("slhor01", ("slhor01_00", "slhor01_02"), "slhor01_01"))
    out.append(strip("scspezial1", ("scspezial1_00", "scspezial1_02"), "scspezial1_01"))
    out.append(strip("scspezial2", ("scspezial2_00", "scspezial2_02"), "scspezial2_01"))
    out.append(strip("sl01", ("sl01_00", "sl01_02"), "sl01_01", vertical=True))
    out.append(strip("scvertical00", ("scvertical00_00", "scvertical00_02"), "scvertical00_01", vertical=True))
    for a, b in (("blau", "blue"), ("gelb", "yellow"), ("gruen", "green"), ("rot", "red")):
        for k in (6, 7, 8):
            out.append(strip(f"persoslider-{b}-{k}", (f"persoslider{a}_00", f"persoslider{a}_01"), f"persoslider{b}_{k:02}", repeat=1))
    return out


def singles():
    """Ordinary sprites that the first plan left out because they are long, or hold digits."""
    names = (*(f"textzeile01_{k:02}" for k in range(6)), *(f"perbalk{a:02}_{k:02}" for a in (1, 2, 3) for k in (0, 1)), *(f"citybut01_{k:02}" for k in range(3)),
             *(f"sl01_{k:02}" for k in (6, 7, 8)), "zoomueber_n", "zoomueber_p", "foto", "fotorahmen00", "logofenster", "rahmen02", "tabhq",
             "submenue", "hscreenzoom", "leuchtfeld_sk_01", "leuchtfeld_sk_02", "persoplan", "messagedummy", "trennzeile", "pe_rq_loading",
             *(f"tabpb{a:02}__{k:02}" for a in (1, 2) for k in range(3)),
             *(f"numb{a}new{b}" for a in "dh" for b in ("", "1", "red1")), "scala1")     # 2 and 3 are motion blur
    seen, out = set(), []
    for n in names:
        i = assets.by_name().get(f"sprites/{n}.spr")
        if i and i.hash not in seen:
            seen.add(i.hash)
            out.append(i)
    return out


STENCIL = re.compile(r"^sprites/(symb_sk|blasenicons_|zutaticons_|ff_icons_|bazooka|pistole|uzi|sniper|maschinengewehricon|scharfsch|schlaegericon|punkicon|"
                     r"wachenicons_|wache\.|lieferant|kakerlake|ratte|wurm|polizist\.|duechschnitt|dummy_rest_|medallien_|polizeihausloch|m_[a-z]+\.spr)")


# Seen and turned down: straight weapon outlines became blobs, and the screen of the television filled up.
REJECTED = {"uzi", "pistole", "symb_sk03"}


def stencils():
    """Pictograms of one flat colour: only their outline matters."""
    out = []
    for i in assets.images().values():
        if i.kind == "spr" and STENCIL.match(i.name) and i.w < 260:
            a = i.rgba()
            v = a[a[..., 3] > 0][:, :3].astype(np.float32)
            if len(v) > 12 and v.std(axis=0).max() < 1.5 and (a[..., 3] < 255).any():
                out.append(i)
    return out


def periodic(hr, axis):
    """Make a tile continue into itself: two neighbouring copies (given in `hr`, twice the length) are cross-faded."""
    a = hr if axis == 1 else hr.transpose(1, 0, 2)
    n = a.shape[1] // 2
    w = np.linspace(0, 1, n, endpoint=False, dtype=np.float32)[None, :, None]
    t = a[:, n:].astype(np.float32) * (1 - w) + a[:, :n].astype(np.float32) * w
    t = (t + 0.5).astype(np.uint8)
    return t if axis == 1 else t.transpose(1, 0, 2)


NOTE_STRIPS = "These are empty buttons, text fields and slider grooves of a game interface: bevelled leather, wood and metal frames. Their long edges are perfectly straight and even from one end to the other. They contain no text; do not write anything on them."
NOTE_SINGLES = "These are parts of a game interface: parchment panels with gold frames, empty text lines, bars with a round knob, magnifier buttons, and vertical strips of digits like in a mechanical counter. Digits keep exactly the same shapes and positions. Empty fields stay empty."
NOTE_STENCIL = "All shapes are flat solid black pictograms on a plain white background, like a rubber stamp. Only smooth their outlines: no shading, no grey, no inner details that are not there. The background stays pure white."


def cut(asm, rgba, state, job, m):
    """Give every part of a finished assembly its piece."""
    done = set()
    count = {}
    for i, *_ in asm.parts:
        count[i.hash] = count.get(i.hash, 0) + 1
    for n, (i, x, y) in enumerate(asm.parts):
        if i.hash in done or state.get(i.hash, {}).get("status") == "generated":
            continue
        axis = 0 if len({p[1] for p in asm.parts}) == 1 or asm.name in ("sl01", "scvertical00") else 1
        if count[i.hash] > 1 and n + 1 < len(asm.parts):          # the repeated middle: use inner copies
            first = [k for k, p in enumerate(asm.parts) if p[0].hash == i.hash][1]
            _, x, y = asm.parts[first]
            two = rgba[y * 4:(y + i.h * (2 if axis == 0 else 1)) * 4, x * 4:(x + i.w * (2 if axis == 1 else 1)) * 4]
            piece = periodic(two, axis)
        else:
            piece = rgba[y * 4:(y + i.h) * 4, x * 4:(x + i.w) * 4].copy()
        piece[..., 3] = upscale.read(upscale.cached(i.hash))[..., 3]
        upscale.write(generate.result(i.hash), piece)
        state[i.hash] = {"name": i.name, "group": "pieces", "status": "generated", "sheet": job, "assembly": asm.name, **m}
        done.add(i.hash)


def scale(i):
    m = max(i.w, i.h)
    return 7 if m <= 40 else 6 if m <= 110 else 6 if i.w <= 12 else min(5, 1160 / m)


def pages(items, tag, note):
    by = {}
    for i in items:
        by.setdefault(round(scale(i), 2), []).append(i)
    out = []
    for s, l in sorted(by.items(), reverse=True):
        l.sort(key=lambda i: (-(i.h // 6), i.name))
        out += [sheet.Sheet(f"{tag}-{s:g}-{n:02}", c, note) for n, c in enumerate(sheet.layout(l, s, gutter=46))]
    return out


def ask(sheets, workers):
    return zip(sheets, codex.run_all([(s.name, s.picture(), s.prompt()) for s in sheets], workers))


def run(workers=6):
    state = generate.load_state(STATE)
    ready = lambda i: all(state.get(p[0].hash, {}).get("status") == "generated" for p in i.parts) if isinstance(i, Assembly) else state.get(i.hash, {}).get("status") == "generated"
    for attempt in (0, 1):
        for tag, items, note in (("strips", strips(), NOTE_STRIPS), ("singles", singles(), NOTE_SINGLES)):
            todo = [i for i in items if not ready(i)]
            sheets = pages(todo, f"u{attempt}-{tag}", note)
            for s in sheets:
                s.strict = attempt
            for s, out in ask(sheets, workers):
                if out is None:
                    continue
                for img, rgba, m in generate.check(s, out):
                    ok = merge.passes(m)
                    print(f"{img.stem}: {'ok' if ok else 'REJECTED'} {json.dumps(m)}", flush=True)
                    if ok and isinstance(img, Assembly):
                        cut(img, rgba, state, out.parent.name, m)
                    elif ok:
                        upscale.write(generate.result(img.hash), rgba)
                        state[img.hash] = {"name": img.name, "group": "pieces", "status": "generated", "sheet": out.parent.name, **m}
                    else:
                        for i in ([p[0] for p in img.parts] if isinstance(img, Assembly) else [img]):
                            if state.get(i.hash, {}).get("status") != "generated":
                                state[i.hash] = {"name": i.name, "group": "pieces", "status": "failed", **m}
                generate.save_state(state, STATE)
        stamp(attempt, state, workers)
        generate.save_state(state, STATE)


def stamp(attempt, state, workers):
    todo = [i for i in stencils() if state.get(i.hash, {}).get("status") not in ("generated", "rejected")]
    by = {}
    for i in todo:
        by.setdefault(9 if max(i.w, i.h) <= 24 else 6 if max(i.w, i.h) < 100 else 5.5, []).append(i)
    jobs = []
    for s, l in sorted(by.items(), reverse=True):
        l.sort(key=lambda i: (-(i.h // 6), i.name))
        for n, cells in enumerate(sheet.layout(l, s, gutter=50)):
            page = np.full((sheet.SIDE, sheet.SIDE), 255, np.float32)
            for c in cells:
                w, h = c.size()
                a = upscale.read(upscale.cached(c.img.hash))[..., 3].astype(np.float32)
                page[c.y:c.y + h, c.x:c.x + w] = 255 - cv2.resize(a, (w, h), interpolation=cv2.INTER_CUBIC)
            page = np.clip(page, 0, 255)
            text = sheet.Sheet("", cells, NOTE_STENCIL, attempt).prompt()
            text = re.sub(r"- The flat background stays.*\n", "- The flat background stays pure white.\n", text).replace("flat grey background", "plain white background")
            jobs.append((cells, page, (f"u{attempt}-stencil-{s:g}-{n:02}", np.repeat(page[..., None], 3, 2).astype(np.uint8), text)))
    for (cells, page, _), out in zip(jobs, codex.run_all([j[-1] for j in jobs], workers)):
        if out is None:
            continue
        ref = np.repeat(page[..., None], 3, 2)
        got = cv2.imread(str(out))[..., ::-1].astype(np.float32)
        got = cv2.resize(got, (ref.shape[1], ref.shape[0]), interpolation=cv2.INTER_AREA) if got.shape != ref.shape else got
        got, _, _ = sheet.align(ref, got, max_shift=24)
        for c in cells:
            i, (w, h), p = c.img, c.size(), 10
            box = slice(c.y - p, c.y + h + p), slice(c.x - p, c.x + w + p)
            piece, shift, _ = sheet.align(ref[box], got[box], max_shift=1.6 * c.s, motion=cv2.MOTION_TRANSLATION)
            ink = np.clip((255 - sheet.grey(piece[p:-p, p:-p]) - 20) / 215, 0, 1)
            lr = i.rgba()
            solid = float(lr[..., 3].max()) / 255
            a = np.clip(cv2.resize(ink, (i.w * 4, i.h * 4), interpolation=cv2.INTER_AREA), 0, 1)
            small = cv2.resize(a, (i.w, i.h), interpolation=cv2.INTER_AREA)
            want = lr[..., 3].astype(np.float32) / 255 / solid
            diff, area = float(np.abs(small - want).mean()), float(small.mean() / want.mean())
            cc = float(np.corrcoef(cv2.GaussianBlur(small, (0, 0), 0.7).ravel(), cv2.GaussianBlur(want, (0, 0), 0.7).ravel())[0, 1])
            m = {"shift": round(shift / c.s, 3), "cover": round(diff, 3), "area": round(area, 3), "cc": round(cc, 3)}
            ok = shift / c.s <= 0.5 and cc >= 0.93 and 0.85 <= area <= 1.15 and diff <= 0.12
            if i.stem in REJECTED:
                state[i.hash] = {"name": i.name, "group": "stencils", "status": "rejected", "sheet": out.parent.name, **m}
                continue
            print(f"stencil {i.stem}: {'ok' if ok else 'REJECTED'} {json.dumps(m)}", flush=True)
            if ok:
                v = lr[lr[..., 3] > 0][:, :3].astype(np.float32).mean(axis=0)
                rgba = np.empty((i.h * 4, i.w * 4, 4), np.uint8)
                rgba[..., :3] = (v + 0.5).astype(np.uint8)
                rgba[..., 3] = (a * solid * 255 + 0.5).astype(np.uint8)
                upscale.write(generate.result(i.hash), rgba)
            state[i.hash] = {"name": i.name, "group": "stencils", "status": "generated" if ok else "failed", "sheet": out.parent.name, **m}


SIDEBAR = [(534, 0, 266, 330, 3.45), (534, 270, 266, 330, 3.45), (0, 540, 312, 60, 3.7), (296, 540, 312, 60, 3.7)]
NOTE_SIDEBAR = ("This is a part of the sidebar and status bar of a game: parchment, gold frames, red bricks, tomatoes, garlic, an egg, a row of empty counter fields. "
                "Black fields stay plain black. Empty fields stay empty.")


def sidebar(workers=6):
    """bg001 in overlapping windows of its own; tb_8 differs only in parts and takes the detail through colour maps."""
    img, state = spr("bg001"), generate.load_state(STATE)
    windows = [Crop(img, *w[:4]) for w in SIDEBAR]
    good = {}
    for attempt in (0, 1, 2):
        todo = [(c, w[4]) for c, w in zip(windows, SIDEBAR) if c.hash not in good]
        sheets = [sheet.Sheet(f"u{attempt}-sidebar-{c.x}-{c.y}", [sheet.Cell(c, (sheet.SIDE - round(c.w * s)) // 2, (sheet.SIDE - round(c.h * s)) // 2, s)], NOTE_SIDEBAR, attempt) for c, s in todo]
        for s, out in ask(sheets, workers):
            if out is None:
                continue
            (c, rgba, m), = generate.check(s, out)
            print(f"sidebar {c.name}: {'ok' if merge.passes(m) else 'REJECTED'} {json.dumps(m)}", flush=True)
            if merge.passes(m):
                good[c.hash] = (rgba, m)
    if len(good) < len(windows):
        state[img.hash] = {"name": img.name, "group": "sidebar", "status": "failed"}
        generate.save_state(state, STATE)
        return
    acc, weight = np.zeros((2400, 3200, 3), np.float32), np.zeros((2400, 3200, 1), np.float32)
    for c in windows:
        rgba, _ = good[c.hash]
        ramp = lambda n, lo, hi: np.minimum(np.clip((np.arange(n) + 1) / 40 if lo else np.ones(n), 0, 1), np.clip((n - np.arange(n)) / 40 if hi else np.ones(n), 0, 1))
        w = (ramp(c.h * 4, c.y > 0, c.y + c.h < 600)[:, None] * ramp(c.w * 4, c.x > 0, c.x + c.w < 800)[None])[..., None].astype(np.float32) + 1e-4
        box = slice(c.y * 4, (c.y + c.h) * 4), slice(c.x * 4, (c.x + c.w) * 4)
        acc[box] += rgba[..., :3] * w
        weight[box] += w
    det = upscale.read(upscale.cached(img.hash))
    rgb = np.where(weight > 0, acc / np.maximum(weight, 1e-6), det[..., :3])
    assert not (img.rgba()[..., 3][weight[::4, ::4, 0] == 0] > 0).any()
    upscale.write(generate.result(img.hash), np.dstack([(rgb + 0.5).astype(np.uint8), det[..., 3]]))
    ms = [m for _, m in good.values()]
    state[img.hash] = {"name": img.name, "group": "sidebar", "status": "generated", **{k: (min if k in ("ssim", "ssim5", "cc") else max)(m[k] for m in ms) for k in ms[0]}}
    generate.save_state(state, STATE)
