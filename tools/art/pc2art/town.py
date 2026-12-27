"""The town's objects: houses with their lit windows, monuments of several pieces, trees and street furniture.

A drawing is what the player sees as one object: all pieces in their places. It is enlarged and redrawn as a whole and cut afterwards, so
pieces join and lit windows stand exactly over the dark ones. Everything is kept in .local/art/town."""
import hashlib
import json
import re
from collections import defaultdict
from functools import cached_property, lru_cache

import cv2
import numpy as np

from . import assets, codex, merge, sheet
from . import upscale as U
from .assets import ART

OUT = ART / "town"
FOLDER = "isodaten/sprites/"
S = U.SCALE

# Where the pieces of one object stand, in tiles from its first piece (from the ten town maps); a tile is 64x32 pixels.
PIECES = {
    "h_stadion0": {"b": (0, -3), "c": (-4, 0)},
    "s_paris": {"b": (-3, 0), "c": (0, -3)},
}

NOTE = ("These are small pre-rendered 3D buildings and objects from the city view of a late-1990s management game, seen from above at an angle. "
        "They were rendered at a very low resolution. Show each one as the same 3D model rendered at high resolution: straight clean edges, evenly laid roof tiles, "
        "bricks and plaster, window frames with glass, sills, cornices, railings and doors with fine crisp detail, natural materials, the same light from the left. "
        "Every window, door, chimney, dormer and line stays exactly where it is, with the same count and the same colour. Lettering stays as it is.")
SAME = " The pictures on this sheet show the same building from different sides: give it the same materials, tiles, windows and colours in all of them."


class Drawing:
    """One object, made of (image, x, y). Has the members that sheet.Cell and merge expect of an image.

    A restaurant, a store and a headquarters are two layers that fill each other's holes: an animation of one frame with the walls and, in the
    colours of the company, a picture with roof and posts."""

    def __init__(self, name, parts, lit=()):
        x0, y0 = min(x for _, x, _ in parts), min(y for _, _, y in parts)
        self.name = self.stem = name
        self.parts = [(i, x - x0, y - y0) for i, x, y in parts]
        self.lit = [(i, x - x0, y - y0) for i, x, y in lit]
        self.w, self.h = max(x + i.w for i, x, _ in self.parts), max(y + i.h for i, _, y in self.parts)
        self.soft = parts[0][0].soft
        self.layered = len({i.kind for i, _, _ in parts}) > 1
        self.hash = hashlib.sha1("".join(f"{i.hash}{x},{y};" for i, x, y in self.parts + self.lit).encode()).hexdigest()[:16]

    def _draw(self, parts, onto=None):
        c = np.zeros((self.h, self.w, 4), np.uint8) if onto is None else onto.copy()
        for i, x, y in parts:
            a = i.rgba()
            # lit windows can reach a pixel beyond the house
            t, l = max(0, -y), max(0, -x)
            a = a[t:self.h - y, l:self.w - x]
            to = c[y + t:y + t + a.shape[0], x + l:x + l + a.shape[1]]
            to[a[..., 3] > 0] = a[a[..., 3] > 0]
        return c

    @cached_property
    def day(self):
        return self._draw(self.parts)

    @cached_property
    def night(self):
        return self._draw(self.lit, self.day)

    def rgba(self):
        return self.day.copy()

    def file(self, kind, night=False):
        return OUT / kind / f"{self.name}-{self.hash}{'-lit' if night else ''}.png"

    def det(self, night=False):
        return U.read(self.file("det", night))


@lru_cache(maxsize=1)
def frames():
    """{animation without folder and ending: [its frames]}, only those of the town."""
    out = defaultdict(dict)
    for i in assets.images().values():
        if m := re.match(r"isodaten/anims/([^#]*)\.ani#(\d+)$", i.name):
            out[m[1]][int(m[2])] = i
    return out


def drawing(name):
    """`name` is that of the picture without folder and ending, for an animation with "#frame"; for an object of several pieces what they
    have in common."""
    if "#" in name:
        stem, n = name.split("#")
        i = frames()[stem][int(n)]
        return Drawing(name, [(i, *i.pos)])
    known = assets.by_name()

    def get(n):
        return known.get(f"{FOLDER}{n}.spr")
    if name in PIECES:
        first = get(name) or get(name + "a")
        rows = [(name if get(name) else name + "a", first, 0, 0)]
        rows += [(name + k, get(name + k), 32 * (tx - ty), 16 * (tx + ty)) for k, (tx, ty) in PIECES[name].items()]
    else:
        rows = [(name, get(name), 0, 0)]
    if body := frames().get(f"{name}-{name}"):
        rows.append(("", body[0], 0, 0))
    place = lambda i, dx, dy: (i, i.pos[0] + dx, i.pos[1] + dy)
    return Drawing(name, [place(i, dx, dy) for _, i, dx, dy in rows],
                   [place(l, dx, dy) for n, _, dx, dy in rows if (l := get(n + ".l"))])


def enlarge(drawings, model=U.PAINT, grain=0.2):
    """The deterministic pictures at 4x, by day and with lit windows."""
    todo = [d for d in drawings if not d.file("det").exists()]
    if not todo:
        return
    jobs = [(d, n, d.night if n else d.day) for d in todo for n in ((False, True) if d.lit else (False,))]
    big = U.esrgan([U.bleed(a) for _, _, a in jobs], model)
    masks = {k: m for k, d in enumerate(todo) if (m := U.mask_picture(d)) is not None}
    cover = dict(zip(masks, U.esrgan(list(masks.values()))))
    alpha = {d.name: U.alpha4(d.day[..., 3], d.soft, False, S, cover.get(k)) for k, d in enumerate(todo)}
    for (d, n, a), b in sorted(zip(jobs, big), key=lambda j: -j[0][1]):          # the day picture last: it marks the drawing as finished
        U.write(d.file("det", n), U.assemble(d, b, a, grain, alpha[d.name]))


@lru_cache(maxsize=1)
def shadows():
    return {e["name"]: e for e in json.loads((assets.ASSETS / "index.json").read_text())["entries"] if e["name"].endswith(".s.spr")}


def ground(i, rgba):
    """The game's shadow on the ground leaves out the pixels of the house. Where the smoother outline shows a corner of such a pixel, it would be
    bright, a row of dots at the foot of the wall: these corners get the shadow of the ground beside them."""
    e = shadows().get(i.name[:-4] + ".s.spr")
    if not e:
        return rgba
    picture = assets._load(e["png"])
    dark = np.zeros((i.h + 4, i.w + 4), np.float32)                   # 0: no shadow
    x, y = e["x"] - i.pos[0] + 2, e["y"] - i.pos[1] + 2
    l, t = max(0, -x), max(0, -y)
    part = picture[t:max(t, i.h + 4 - y), l:max(l, i.w + 4 - x)]
    if not part.size:
        return rgba
    dark[y + t:y + t + part.shape[0], x + l:x + l + part.shape[1]] = np.where(part[..., 3] > 0, 1 - part[..., 0] / 255, 0)
    own = np.pad(i.rgba()[..., 3] > 0, 2)
    near = np.where(own & (dark == 0), cv2.dilate(dark, np.ones((3, 3), np.uint8)), 0)[2:-2, 2:-2]
    k, a = U.grow(near, S, cv2.INTER_NEAREST), rgba[..., 3].astype(np.float32) / 255
    out = a + (1 - a) * k
    rgb = rgba[..., :3] * (a / np.maximum(out, 1e-3))[..., None]
    return np.where((k > 0)[..., None], np.dstack([rgb, out * 255]) + 0.5, rgba).astype(np.uint8)


def relight(d, day):
    """The lit version of a finished day picture: the same detail, shifted by what the lights change."""
    change = cv2.GaussianBlur(d.det(True)[..., :3].astype(np.float32) - d.det()[..., :3].astype(np.float32), (0, 0), 0.7)
    lit = np.clip(day[..., :3] + change + 0.5, 0, 255).astype(np.uint8)
    # lit windows can be a pixel larger than the house, which would leave a mark of every original pixel along the outline
    return np.dstack([merge.border_fill(lit, cv2.erode(day[..., 3], np.ones((5, 5), np.uint8)) > 250), day[..., 3]])


def cut(d, day, night):
    """{image: rgba} of every piece and every picture of lit windows."""
    out = {}
    for i, x, y in d.parts:
        a = day[y * S:(y + i.h) * S, x * S:(x + i.w) * S].copy()
        own = i.rgba()[..., 3]
        wide = U.grow(cv2.dilate(own, np.ones((3, 3), np.uint8)), S, cv2.INTER_NEAREST)
        if d.layered:
            # each layer keeps its own colours at the seam, because the game gives the roof others; the roof is drawn first and
            # reaches under the walls
            fine = U.alpha4(own, i.soft)
            inside = (fine > 200) & (cv2.erode(U.grow(own, S, cv2.INTER_NEAREST), np.ones((3, 3), np.uint8)) > 0)
            a[..., :3] = merge.border_fill(a[..., :3], inside)
            a[..., 3] = np.minimum(a[..., 3], wide if i.kind == "spr" else fine)
        a[..., 3][wide == 0] = 0
        out[i] = ground(i, a)
    for i, x, y in d.lit:
        p = max(0, -x, -y, x + i.w - d.w, y + i.h - d.h)
        whole = np.pad(night, ((p * S, p * S), (p * S, p * S), (0, 0)), mode="edge")
        a = whole[(y + p) * S:(y + p + i.h) * S, (x + p) * S:(x + p + i.w) * S].copy()
        # a little wider than the original window, because the picture around it is the same by day
        cover = U.alpha4(i.rgba()[..., 3], i.soft, True)
        a[..., 3] = np.minimum(cover, a[..., 3]) if i.w * i.h < d.w * d.h else a[..., 3]
        out[i] = a
    return out


def sheet_of(name, drawings, note="", side=(sheet.SIDE, sheet.SIDE), columns=2, gutter=40):
    """One sheet with all given drawings in columns, as large as they fit."""
    rows = [drawings[n:n + columns] for n in range(0, len(drawings), columns)]
    wide, high = max(sum(d.w for d in r) for r in rows), sum(max(d.h for d in r) for r in rows)
    s = min((side[0] - gutter * (columns + 1)) / wide, (side[1] - gutter * (len(rows) + 1)) / high, 8)
    cells, y = [], gutter
    for r in rows:
        x = gutter
        for d in r:
            cells.append(sheet.Cell(d, x, y, s))
            x += round(d.w * s) + gutter
        y += round(max(d.h for d in r) * s) + gutter
    return sheet.Sheet(name, cells, NOTE + note, side=side)


def shelf_sheet(name, drawings, note="", gutter=36, most=8.0):
    """One sheet of many small drawings, at the largest scale at which all fit."""
    items = sorted(drawings, key=lambda d: -d.h)
    s = most
    while len(pages := sheet.layout(items, s, gutter)) > 1:
        s *= 0.98
    return sheet.Sheet(name, pages[0], NOTE + note)


def redraw(sheets, workers=5, again=False):
    """Generates the sheets and keeps every picture, with its numbers, also of those that fail the gate."""
    codex.JOBS = OUT / "jobs"
    numbers = json.loads((OUT / "gpt.json").read_text()) if (OUT / "gpt.json").exists() else {}
    for s in sheets:
        s.strict = int(again)
    for s, out in zip(sheets, codex.run_all([(s.name, s.picture(), s.prompt()) for s in sheets], workers)):
        if out is None:
            print(f"{s.name}: nothing came")
            continue
        for d, rgba, m in judge(s, out):
            numbers[d.name] = {"sheet": out.parent.name, "scale": round(s.cells[0].s, 2), "passed": merge.passes(m), **m}
            U.write(d.file("gpt"), rgba)
            print(d.name, numbers[d.name], flush=True)
        (OUT / "gpt.json").write_text(json.dumps(numbers, indent=1))


def judge(s, out):
    template = cv2.imread(str(out.with_name("in.png")))[..., ::-1].astype(np.float32)
    got = cv2.imread(str(out))[..., ::-1].astype(np.float32)
    if got.shape != template.shape:
        got = cv2.resize(got, (template.shape[1], template.shape[0]), interpolation=cv2.INTER_AREA)
    got, _, _ = sheet.align(template, got, max_shift=24)
    for c in s.cells:
        rgb, shift, cc = merge.cut(s, template, got, c)
        rgba, raw = merge.compose(c.img, rgb, c.img.det())
        m = merge.judge(c.img, raw, shift, cc)
        m["stray"] = U.examine(c.img, rgba)["stray"]
        yield c.img, rgba, m


def sway(first, d, kind):
    """The redrawn first frame of an animation bent into another frame, so leaves move instead of flickering."""
    size = lambda a: cv2.resize(a, (first.w * 2, first.h * 2), interpolation=cv2.INTER_AREA)
    if (first.w, first.h) != (d.w, d.h):
        return None
    grey = lambda x: size(sheet.grey(U.bleed(x.det(), 0)))
    flow = cv2.calcOpticalFlowFarneback(grey(d), grey(first), None, 0.5, 3, 15, 5, 7, 1.5, 0)
    flow = cv2.resize(flow, (d.w * S, d.h * S), interpolation=cv2.INTER_LINEAR) * (S / 2)
    y, x = np.mgrid[0:d.h * S, 0:d.w * S].astype(np.float32)
    rgb = cv2.remap(U.bleed(U.read(first.file(kind)), 0), x + flow[..., 0], y + flow[..., 1], cv2.INTER_CUBIC, borderMode=cv2.BORDER_REPLICATE)
    rgb = U.back_project(rgb, U.bleed(d.day, 0), 0.25, 0.02 + d.day[..., 3].astype(np.float32) / 255)
    return np.dstack([(rgb + 0.5).astype(np.uint8), d.det()[..., 3]])


def pack(root, drawings, kind, scale=3):
    """Adds the drawings to the pack in `root`; kind is det or gpt."""
    index = json.loads((root / "index.json").read_text())
    for d in drawings:
        day = U.read(d.file(kind))
        if day is None:
            continue
        for i, a in cut(d, day, relight(d, day) if kind == "gpt" and d.lit else d.det(True) if d.lit else None).items():
            f = a.astype(np.float32)
            f[..., :3] *= f[..., 3:] / 255
            f = cv2.resize(f, (i.w * scale, i.h * scale), interpolation=cv2.INTER_AREA)
            f[..., :3] *= 255 / np.maximum(f[..., 3:], 1e-3)
            # colour under transparent pixels: the card mixes it in at the edges
            f[..., :3] = U.bleed(np.clip(f + 0.5, 0, 255).astype(np.uint8), 0)
            rel = f"images/{i.hash[:2]}/{i.hash}.png"
            (root / rel).unlink(missing_ok=True)
            U.write(root / rel, np.clip(f + 0.5, 0, 255).astype(np.uint8))
            index["images"][i.hash] = {"file": rel, "scale": scale, "w": i.w, "h": i.h, "name": i.name, "from": kind}
    (root / "index.json").write_text(json.dumps(index, separators=(",", ":")))


def families():
    """{family: [picture names]}: the views of one object, without shadows, glows and lit windows."""
    out = defaultdict(list)
    for n in assets.by_name():
        if n.startswith(FOLDER) and not re.search(r"\.[lms]\.spr$", n):
            stem = n[len(FOLDER):-4]
            out[re.sub(r"_?[0-3]$", "", stem)].append(stem)
    return out
