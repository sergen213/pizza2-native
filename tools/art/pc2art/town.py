"""The town's objects: houses with their lit windows, monuments of several pieces, trees and street furniture, redrawn with Kandinsky ImageSR 2.0.

A drawing is what the player sees as one object: all pieces in their places. It is redrawn as a whole and cut afterwards, so pieces join and lit windows
stand exactly over the dark ones. `write_sheets` puts drawings on sheets, .local/kandinsky.sh redraws these at 4x, `take_sheet` cuts them up and checks
them. Everything is kept in .local/art/town."""
import hashlib
import json
import re
from collections import defaultdict
from concurrent.futures import ProcessPoolExecutor
from functools import cached_property, lru_cache

import cv2
import numpy as np
from scipy import ndimage

from . import assets, merge, sheet, signs
from . import upscale as U
from .assets import ART

OUT = ART / "town"
FOLDER = "isodaten/sprites/"
S = U.SCALE                # of the redrawn masters
SHIP = 3                   # of the pack
COARSE = re.compile(r"zep01a|.*\.l\.spr$")      # at 2x: the balloon, 512x512 pixels four times and never still, and lit windows over a house at 3x

# Where the pieces of one object stand, in tiles from its first piece (from the ten town maps); a tile is 64x32 pixels. The key of a piece stands
# for the * in the name.
PIECES = {
    "h_bahnhof*0": {"a": (0, 0), "b": (0, -3), "c": (0, 3), "d": (-3, 3)},
    "h_bahnhof*1": {"a": (0, 0), "b": (3, 3), "c": (0, 3), "d": (3, 0), "e": (-3, 3)},
    "h_bahnhof*2": {"a": (0, 0), "b": (3, 3), "c": (3, 0), "d": (0, 3), "e": (3, -3)},
    "h_bahnhof*3": {"a": (0, 0), "b": (-3, 0), "c": (3, 0), "d": (3, -3)},
    "h_knast*0": {"a": (0, 0), "b": (-3, 0), "c": (0, -3)},
    "h_knast*1": {"a": (0, 0), "b": (0, 3), "c": (-3, 3)},
    "h_knast*2": {"a": (0, 0), "b": (3, 3), "c": (0, 3), "d": (3, 0)},
    "h_knast*3": {"a": (0, 0), "b": (3, 0), "c": (3, -3)},
    "h_stadion0*": {"": (0, 0), "b": (0, -3), "c": (-4, 0)},
    "h_stadion1*": {"": (0, 0), "b": (0, 4), "c": (-3, 4)},
    "h_stadion2*": {"": (0, 0), "b": (4, 0), "c": (4, -3)},
    "h_stadion3*": {"": (0, 0), "b": (-3, 0), "c": (0, -4)},
    "h_stadtver*0": {"a": (0, 0), "b": (0, 2), "c": (0, -2)},
    "h_stadtver*1": {"a": (0, 0), "b": (-2, 0), "c": (2, 0)},
    "h_stadtver*2": {"a": (0, 0), "b": (0, 2), "c": (0, -2)},
    "h_stadtver*3": {"a": (0, 0), "b": (2, 0), "c": (-2, 0)},
    "h_ubahn0*": {"": (0, 0), "a": (-1, 0)},
    "h_ubahn3*": {"": (0, 0), "a": (0, -1)},
    "s_berlin*": {"": (0, 0), "b": (-2, 0), "c": (3, 0), "d": (6, 0)},
    "s_madrid*": {"": (0, 0), "b": (-4, 0)},
    "s_moskau*": {"": (0, 0), "b": (-2, 3)},
    "s_paris*": {"a": (0, 0), "b": (-3, 0), "c": (0, -3)},
    "s_rom*": {"": (0, 0), "b": (1, -1)},
    "s_sydney*": {"": (0, 0), "b": (3, 0), "c": (3, -3)},
    "s_tokio*": {"": (0, 0), "b": (-3, 1), "c": (1, -3)},
}
# Seen and turned down: the enlarged version (`enlarge`) is used.
ENLARGED = re.compile(r"^$")


class Drawing:
    """One object, made of (image, x, y). Has the members that merge expects of an image.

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

    def file(self, kind):
        return OUT / kind / f"{self.name.replace('*', '')}-{self.hash}.png"


@lru_cache(maxsize=1)
def frames():
    """{animation without folder and ending: [its frames]}, only those of the town."""
    out = defaultdict(dict)
    for i in assets.images().values():
        if m := re.match(r"isodaten/anims/([^#]*)\.ani#(\d+)$", i.name):
            out[m[1]][int(m[2])] = i
    return out


def drawing(name):
    """`name` is that of the picture without folder and ending, for an animation with "#frame"; for an object of several pieces a key of
    PIECES."""
    if "#" in name:
        stem, n = name.split("#")
        i = frames()[stem][int(n)]
        return Drawing(name, [(i, *i.pos)])
    known = assets.by_name()

    def get(n):
        return known.get(f"{FOLDER}{n}.spr")
    if name in PIECES:
        rows = [(n := name.replace("*", k), get(n), 32 * (tx - ty), 16 * (tx + ty)) for k, (tx, ty) in PIECES[name].items()]
    else:
        rows = [(name, get(name), 0, 0)]
    if body := frames().get(f"{name}-{name}"):
        if len(body) == 1:
            rows.append(("", body[0], 0, 0))
    place = lambda i, dx, dy: (i, i.pos[0] + dx, i.pos[1] + dy)
    return Drawing(name, [place(i, dx, dy) for _, i, dx, dy in rows],
                   [place(l, dx, dy) for n, _, dx, dy in rows if (l := get(n + ".l"))])


# ---- outlines, shadows and lights: always from the original --------------------------------------------------------------------------------

def outline(alpha):
    """Coverage at S times the size. Edges become smooth lines; what is only a pixel or two wide keeps its shape."""
    k = np.ones((3, 3), np.uint8)
    seen = (np.pad(alpha, 4) > 0).astype(np.uint8)
    up = cv2.GaussianBlur(U.grow(seen.astype(np.float32), S, cv2.INTER_CUBIC), (0, 0), 0.8 * S)
    up = np.clip((up - 0.5) * 0.8 * S + 0.5, 0, 1)
    up[U.grow(cv2.dilate(seen, k), S, cv2.INTER_NEAREST) == 0] = 0
    up[U.grow(cv2.erode(seen, k), S, cv2.INTER_NEAREST) == 1] = 1
    up = up[4 * S:-4 * S, 4 * S:-4 * S] * 255
    thin = (cv2.morphologyEx(seen, cv2.MORPH_OPEN, k) != cv2.morphologyEx(seen, cv2.MORPH_CLOSE, k)).astype(np.float32)
    w = np.clip(cv2.GaussianBlur(U.grow(cv2.dilate(thin, k)[4:-4, 4:-4], S, cv2.INTER_LINEAR), (0, 0), S / 2), 0, 1)
    return (U.alpha4(alpha, False) * w + up * (1 - w) + 0.5).astype(np.uint8)


@lru_cache(maxsize=1)
def shadows():
    return {e["name"]: e for e in json.loads((assets.ASSETS / "index.json").read_text())["entries"] if e["name"].endswith(".s.spr")}


def ground(i, rgba):
    """The game's shadow on the ground leaves out the pixels of the house. Where the smoother outline shows a corner of such a pixel, it would be
    bright, a row of dots at the foot of the wall: these corners get the shadow of the ground beside them."""
    e = shadows().get(FOLDER + re.split(r"[-.]", i.name.rsplit("/", 1)[-1])[0] + ".s.spr")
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
    change = U.bleed(d.night, 0) - U.bleed(d.day, 0)
    change[(d.day[..., 3] == 0) | (d.night[..., 3] == 0)] = 0
    change = cv2.GaussianBlur(U.grow(change, S, cv2.INTER_NEAREST), (0, 0), 0.35 * S)
    lit = np.clip(day[..., :3] + change + 0.5, 0, 255).astype(np.uint8)
    # lit windows can be a pixel larger than the house, which would leave a mark of every original pixel along the outline
    return np.dstack([merge.border_fill(lit, cv2.erode(day[..., 3], np.ones((5, 5), np.uint8)) > 250), day[..., 3]])


def cut(d, day):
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
    night = relight(d, day) if d.lit else None
    for i, x, y in d.lit:
        p = max(0, -x, -y, x + i.w - d.w, y + i.h - d.h)
        whole = np.pad(night, ((p * S, p * S), (p * S, p * S), (0, 0)), mode="edge")
        a = whole[(y + p) * S:(y + p + i.h) * S, (x + p) * S:(x + p + i.w) * S].copy()
        # a little wider than the original window, because the picture around it is the same by day
        a[..., 3] = np.minimum(U.alpha4(i.rgba()[..., 3], i.soft, True), a[..., 3])
        out[i] = a
    return out


# ---- redrawing -----------------------------------------------------------------------------------------------------------------------------

TILE = 256                 # Kandinsky's tile in source pixels; a sheet of this size costs one


def backdrop(picture):
    """The flat colour around the drawings of a sheet: calm, and as different as possible from the colours along their outlines. On such a ground
    Kandinsky draws clean outlines of its own, which `matte` can read."""
    seen = picture[..., 3] > 0
    rim = seen & (cv2.erode(seen.astype(np.uint8), np.ones((3, 3), np.uint8)) == 0)
    colours = picture[rim][:, :3].astype(np.float32)
    colours = colours[::max(1, len(colours) // 4000)]
    muted = [np.array([v + r, v, v + b], np.float32) for v in range(70, 191, 10) for r in (-20, 0, 20) for b in (-20, 0, 20)]
    return max(muted, key=lambda c: np.percentile(np.linalg.norm(colours - c, axis=1), 8))


def within(cover, alpha):
    """`cover` (0 to 1) at S times the size, kept within a source pixel of the original outline."""
    k = np.ones((3, 3), np.uint8)
    seen = np.pad((alpha > 0).astype(np.uint8), 1)
    cover = np.clip(cover, 0, 1)
    cover[U.grow(cv2.dilate(seen, k)[1:-1, 1:-1], S, cv2.INTER_NEAREST) == 0] = 0
    cover[U.grow(cv2.erode(seen, k)[1:-1, 1:-1], S, cv2.INTER_NEAREST) == 1] = 1
    return (cover * 255 + 0.5).astype(np.uint8)


def matte(got, back, alpha):
    """Coverage of a redrawn picture on the colour `back`: Kandinsky's own outline where it stands out from the ground, else that of the original."""
    k = np.ones((3, 3), np.uint8)
    plain = outline(alpha).astype(np.float32) / 255
    seen = (alpha > 0).astype(np.uint8)
    core = (cv2.erode(U.grow(seen, S, cv2.INTER_NEAREST), k) > 0) & (plain > 0.9)
    if not core.any():
        return outline(alpha)
    ink = cv2.GaussianBlur(merge.border_fill(got, core), (0, 0), 1.5) - back
    size = np.linalg.norm(ink, axis=2)
    own = np.clip((((got - back) * ink).sum(axis=2) / np.maximum(size, 1) ** 2 - 0.5) * 1.6 + 0.5, 0, 1)
    sure = np.clip((cv2.GaussianBlur(size, (0, 0), S) - 25) / 25, 0, 1)
    return within(own * sure + plain * (1 - sure), alpha)


def sheets_of(drawings, gap=10):
    """[([(drawing, x, y)], width, height)]: one tile for everything that fits, a sheet of its own for what is larger."""
    out, rows = [], []
    for d in sorted(drawings, key=lambda d: -d.h):
        if d.w + 2 * gap > TILE or d.h + 2 * gap > TILE:
            out.append(([(d, gap, gap)], d.w + 2 * gap, d.h + 2 * gap, None))
            continue
        for r in rows:                                    # [cells of the sheet, x, y, height]
            if r[1] + d.w + gap <= TILE and d.h <= r[3]:
                break
        else:
            page = next((p for p in out if p[3] and p[3][0] + d.h + gap <= TILE), None)
            if not page:
                page = ([], TILE, TILE, [gap])
                out.append(page)
            r = [page[0], gap, page[3][0], d.h]
            page[3][0] += d.h + gap
            rows.append(r)
        r[0].append((d, r[1], r[2]))
        r[1] += d.w + gap
    return [p[:3] for p in out]


def write_sheets(drawings, tag=""):
    """The inputs for Kandinsky with their contents; .local/kandinsky.sh makes `out` of `in`. Returns their names."""
    names = []
    (OUT / "kandinsky/in").mkdir(parents=True, exist_ok=True)
    for cells, w, h in sheets_of(drawings):
        c = np.zeros((h, w, 4), np.uint8)
        for d, x, y in cells:
            c[y:y + d.h, x:x + d.w] = d.day
        name = tag + hashlib.sha1("".join(f"{d.hash}{x},{y};" for d, x, y in cells).encode()).hexdigest()[:12]
        cv2.imwrite(str(OUT / f"kandinsky/in/{name}.png"), np.where(c[..., 3:] > 0, c[..., :3], back := backdrop(c)).astype(np.uint8)[..., ::-1])
        (OUT / f"kandinsky/in/{name}.json").write_text(json.dumps({"back": back.tolist(), "cells": [[d.name, x, y] for d, x, y in cells]}))
        names.append(name)
    return names


def take_sheet(name):
    """Cuts a finished sheet into drawings at 4x, in the outline and with the tones of the originals; yields (drawing, its numbers)."""
    big = cv2.imread(str(OUT / f"kandinsky/out/{name}.png"))[..., ::-1].astype(np.float32)
    small = cv2.imread(str(OUT / f"kandinsky/in/{name}.png"))[..., ::-1].astype(np.float32)
    assert big.shape[0] == small.shape[0] * S and big.shape[1] == small.shape[1] * S, name
    p = 8
    about = json.loads((OUT / f"kandinsky/in/{name}.json").read_text())
    for n, x, y in about["cells"]:
        d = drawing(n)
        box = lambda k: np.s_[(y - p) * k:(y + d.h + p) * k, (x - p) * k:(x + d.w + p) * k]
        got, shift, cc = sheet.align(U.grow(small[box(1)], S), big[box(S)], max_shift=1.6 * S, motion=cv2.MOTION_TRANSLATION)
        got = got[p * S:-p * S, p * S:-p * S]
        plain = np.dstack([np.clip(U.grow(U.bleed(d.day, 0), S), 0, 255).astype(np.uint8), matte(got, np.array(about["back"], np.float32), d.day[..., 3])])
        rgba, raw = merge.compose(d, got, plain)
        m = merge.judge(d, raw, shift / S, cc)
        m["stray"] = U.examine(d, rgba)["stray"]
        U.write(d.file("redrawn"), rgba)
        yield d, m


# Nothing that was good to look at is outside; what is outside has to be looked at.
LIMITS = {"shift": 0.25, "err": 14, "err99": 40, "ssim": 0.75, "ssim5": 0.5}


def faults(m):
    return [k for k, limit in LIMITS.items() if (m[k] < limit if k.startswith("ssim") else m[k] > limit)]


def enlarge(drawings, grain=0.2):
    """The deterministic pictures at 4x, for what Kandinsky gets wrong."""
    todo = [d for d in drawings if not d.file("enlarged").exists()]
    for d, b in zip(todo, U.esrgan([U.bleed(d.day) for d in todo], U.PAINT) if todo else ()):
        U.write(d.file("enlarged"), U.assemble(d, b, d.day, grain, outline(d.day[..., 3])))


def sway(first, d):
    """The redrawn first frame of an animation bent into another frame, so leaves move instead of flickering. Frames can differ by a pixel in size."""
    (a, b), at = (first.parts[0][0], d.parts[0][0]), lambda i, k: (i.pos[0] - x0) * k
    x0, y0 = min(a.pos[0], b.pos[0]), min(a.pos[1], b.pos[1])
    w, h = max(i.pos[0] + i.w for i in (a, b)) - x0, max(i.pos[1] + i.h for i in (a, b)) - y0

    def placed(i, picture, k):
        x, y = at(i, k), (i.pos[1] - y0) * k
        c = np.zeros((h * k, w * k, 4), np.uint8)
        c[y:y + i.h * k, x:x + i.w * k] = picture
        return U.bleed(c, 0)
    small = [sheet.grey(cv2.resize(placed(i, p.day, 1), (w * 2, h * 2), interpolation=cv2.INTER_CUBIC)) for i, p in ((b, d), (a, first))]
    flow = cv2.calcOpticalFlowFarneback(*small, None, 0.5, 3, 15, 5, 7, 1.5, 0)
    flow = cv2.resize(flow, (w * S, h * S), interpolation=cv2.INTER_LINEAR) * (S / 2)
    y, x = np.mgrid[0:h * S, 0:w * S].astype(np.float32)
    move = lambda picture: cv2.remap(picture, x + flow[..., 0], y + flow[..., 1], cv2.INTER_CUBIC, borderMode=cv2.BORDER_REPLICATE)
    redrawn = U.read(first.file("redrawn"))
    own = np.s_[(b.pos[1] - y0) * S:(b.pos[1] - y0 + b.h) * S, (b.pos[0] - x0) * S:(b.pos[0] - x0 + b.w) * S]
    rgb = U.back_project(move(placed(a, redrawn, S))[own], U.bleed(d.day, 0), 0.25, 0.02 + d.day[..., 3].astype(np.float32) / 255)
    alpha = np.zeros((h * S, w * S), np.float32)
    alpha[(a.pos[1] - y0) * S:(a.pos[1] - y0 + a.h) * S, (a.pos[0] - x0) * S:(a.pos[0] - x0 + a.w) * S] = redrawn[..., 3]
    return np.dstack([(rgb + 0.5).astype(np.uint8), within(move(alpha)[own] / 255, d.day[..., 3])])


def follow(name):
    """The other frames of a tree whose first frame is redrawn, and its still picture; returns them."""
    first, out = drawing(name + "#0"), []
    rest = [drawing(f"{name}#{k}") for k in frames()[name] if k]
    if f"{FOLDER}{name.split('-')[0]}.spr" in assets.by_name():
        rest.append(drawing(name.split("-")[0]))
    for d in rest:
        U.write(d.file("redrawn"), sway(first, d))
        out.append(d)
    return out


INDEX = OUT / "pack.json"


def _store(d, day, kind):
    """Writes the pictures of a finished drawing in the size of the pack; returns their entries for its index."""
    out = {}
    for i, a in cut(d, day).items():
        scale = 2 if COARSE.match(i.name.rsplit("/", 1)[-1]) else SHIP
        f = a.astype(np.float32)
        f[..., :3] *= f[..., 3:] / 255
        f = cv2.resize(f, (i.w * scale, i.h * scale), interpolation=cv2.INTER_AREA)
        f[..., :3] *= 255 / np.maximum(f[..., 3:], 1e-3)
        # colour under transparent pixels: the card mixes it in at the edges
        f[..., :3] = U.bleed(np.clip(f + 0.5, 0, 255).astype(np.uint8), 0)
        file = OUT / f"pack/{i.hash}.png"
        U.write(file, np.clip(f + 0.5, 0, 255).astype(np.uint8))
        out[i.hash] = {"file": f"objects/{i.hash}.png", "scale": scale, "w": i.w, "h": i.h, "name": i.name, "from": kind, "object": True}
    return out


TRAFFIC = re.compile(r"(limusine|kleinwag|mittelklasse|van|lkw|alberto|polizei)\d|zep")      # drives and flies in every town


def entries():
    """For the pack: links [(file, its path in the pack)], entries of the index's "images", and its "towns": what stands in each city."""
    images = json.loads(INDEX.read_text()) if INDEX.exists() else {}
    stem = lambda name: re.split(r"[-.#]", name.rsplit("/", 1)[-1])[0].lower()
    by_stem = defaultdict(list)
    for h, e in images.items():
        by_stem[stem(e["name"])].append(h)
    always = [h for s, hs in by_stem.items() if TRAFFIC.match(s) and not s.startswith("zep") for h in hs]     # the balloon is loaded when it comes
    towns = {}
    for name, img in assets.by_name().items():
        if name.startswith("backgrounds/"):
            m = (assets.ASSETS / f"raw/loose/isokarten/{img.stem}.iso").read_bytes()
            stands = {n.decode().lower() for n in re.findall(rb"\0([A-Z0-9_]{3,})\.SPR\0", m, re.I)}
            towns[img.hash] = sorted({h for s in stands for h in by_stem.get(s, ())} | set(always))
    return [(OUT / f"pack/{h}.png", e["file"]) for h, e in images.items()], images, {g: t for g, t in towns.items() if t}


INDOORS = re.compile(r"^(stuhl|tisch|ofen|geraet|deko|kueche|tresen|trennwand|fi_|filiale|kmauer|boden|modul|exit|kitchen|stock|outside|appear|forservice|kisten|kiste|"
                     r"concrete|man_|ping|pink|blinki)")
RUBBLE = re.compile(r"bau|h_baustelle|h_ruine|ruine|schutt|container|s_baustelle|h_kran")


def objects():
    """{group: names of drawings}: everything in the towns but people. Of trees only the first frame, `follow` makes the others."""
    pieces = {i.name.rsplit("/", 1)[-1][:-4] for n in PIECES for i, _, _ in drawing(n).parts if i.kind == "spr"}
    single = [n for f, l in sorted(families().items()) if not INDOORS.match(f) and not f.startswith("b_") for n in sorted(l) if n not in pieces]
    moving = [f"{n}#{k}" for n in sorted(frames()) if TRAFFIC.match(n) for k in sorted(frames()[n])]
    everything = list(PIECES) + single
    pick = lambda start: [n for n in everything if n.startswith(start) and not RUBBLE.match(n)]
    return {"rubble": [n for n in single if RUBBLE.match(n)], "traffic": [n for n in moving if not n.startswith("zep")],
            "flats": pick("w_"), "houses": pick("h_"), "street": [n for n in everything if not n.startswith(("h_", "w_")) and not RUBBLE.match(n)],
            "trees": sorted(n + "#0" for n in frames() if n.startswith("b_") and "-" in n), "balloon": [n for n in moving if n.startswith("zep")]}


SHEETS = OUT / "kandinsky/sheets.txt"          # a drawing that is on several sheets is taken from the last one


def write(names=None):
    """Sheets for what is not redrawn, or for `names` once more, each on a sheet of its own; adds them to SHEETS."""
    listed, seen, new = SHEETS.read_text().split() if SHEETS.exists() else [], set(), []
    for group, l in ({"again": names} if names else objects()).items():
        todo = [d for d in map(drawing, l) if names or not d.file("redrawn").exists() and d.hash not in seen and not seen.add(d.hash)]
        for part in [[d] for d in todo] if names else [todo]:
            new += [n for n in write_sheets(part, group[0] + "-") if n not in listed]
    SHEETS.write_text("".join(n + "\n" for n in listed + new))
    print(f"{len(new)} new sheets of {len(listed) + len(new)}")


def _take(sheet_name):
    return [(d.name, m) for d, m in take_sheet(sheet_name)]


def _follow(name):
    return [d.name for d in follow(name)]


def _pack(name):
    d = drawing(name)
    kind = "enlarged" if ENLARGED.match(name) else "redrawn"
    return _store(d, U.read(d.file(kind)), kind)


def take(workers=4, again=False):
    """Cuts the finished sheets that are new, lets the other frames of trees follow, and writes everything in the size of the pack."""
    record = OUT / "numbers.json"
    done = json.loads(record.read_text()) if record.exists() and not again else {"sheets": [], "drawings": {}}
    ready = [n for n in SHEETS.read_text().split() if (OUT / f"kandinsky/out/{n}.png").exists()]
    new = [n for n in ready if n not in done["sheets"]]
    with ProcessPoolExecutor(workers) as pool:
        for n, l in zip(new, pool.map(_take, new)):
            done["sheets"].append(n)
            for name, m in l:
                done["drawings"][name] = {**m, "sheet": n}
                if faults(m):
                    print(f"look at {name}: {faults(m)} {m}")
        names = sorted({c[0] for n in new for c in json.loads((OUT / f"kandinsky/in/{n}.json").read_text())["cells"]})
        for l in pool.map(_follow, [n[:-2] for n in names if n.startswith("b_")]):
            names += l
        for d in (drawing(n) for n in names if signs.of(n)):
            U.write(d.file("redrawn"), signs.write(d, drawing)[0])
        index = json.loads(INDEX.read_text()) if INDEX.exists() else {}
        for e in pool.map(_pack, names, chunksize=4):
            index.update(e)
    for path, data in ((INDEX, index), (record, done)):
        tmp = path.with_suffix(".tmp")
        tmp.write_text(json.dumps(data, indent=0, sort_keys=True))
        tmp.rename(path)
    print(f"{len(new)} sheets, {len(names)} drawings; {len(ready)} of {len(SHEETS.read_text().split())} sheets are finished, {len(index)} pictures in the pack")


def contact(folder, scale=2, side=(2400, 3200)):
    """Every object, the original above ours, for looking at them."""
    folder.mkdir(parents=True, exist_ok=True)
    seen = set()
    for group, names in objects().items():
        x = y = row = n = 0
        c = np.full((side[1], side[0], 3), (105, 120, 110), np.uint8)

        def close():
            nonlocal x, y, row, n
            cv2.imwrite(str(folder / f"{group}-{n:02}.png"), c[:y + row])
            c[:] = (105, 120, 110)
            x = y = row = 0
            n += 1
        for name in names:
            d = drawing(name)
            ours = U.read(d.file("enlarged" if ENLARGED.match(name) else "redrawn"))
            if ours is None or d.hash in seen:
                continue
            seen.add(d.hash)
            size = (d.w * scale, d.h * scale)
            w, h = max(size[0], 7 * len(name)) + 8, 2 * size[1] + 22
            if x + w > side[0]:
                x, y, row = 0, y + row, 0
            if y + h > side[1]:
                close()
            for k, (a, how) in enumerate(((d.day, cv2.INTER_NEAREST), (ours, cv2.INTER_AREA))):
                a = cv2.resize(a.astype(np.float32), size, interpolation=how)
                at = c[y + 14 + k * (size[1] + 4):, x:][:size[1], :size[0]]
                at[:] = a[..., 2::-1] * (a[..., 3:] / 255) + at * (1 - a[..., 3:] / 255)
            cv2.putText(c, name.split("-")[0] + (name[name.index("#"):] if "#" in name else ""), (x, y + 10), cv2.FONT_HERSHEY_SIMPLEX, 0.36, (255, 255, 255), 1, cv2.LINE_AA)
            x, row = x + w, max(row, h)
        if x or y:
            close()


def families():
    """{family: [picture names]}: the views of one object, without shadows, glows and lit windows."""
    out = defaultdict(list)
    for n in assets.by_name():
        if n.startswith(FOLDER) and not re.search(r"\.[lms]\.spr$", n):
            stem = n[len(FOLDER):-4]
            out[re.sub(r"_?[0-3]$", "", stem)].append(stem)
    return out
