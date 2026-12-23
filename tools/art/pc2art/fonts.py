"""High-resolution glyphs. Outlines of free, metric-compatible typefaces are fitted into each original glyph's box and
stroke weight; where no outline matches, the original bitmap is upscaled."""
import json

import cv2
import numpy as np
from PIL import Image as Pil
from PIL import ImageDraw, ImageFont

from . import upscale
from .assets import ART, ASSETS

OUT = ART / "glyphs"
S = 4
FINE = 16                                 # outline raster per source pixel
FACES = [
    "/usr/share/fonts/liberation/LiberationSerif-Regular.ttf", "/usr/share/fonts/liberation/LiberationSerif-Bold.ttf",
    "/usr/share/fonts/liberation/LiberationSans-Regular.ttf", "/usr/share/fonts/liberation/LiberationSans-Bold.ttf",
    "/usr/share/fonts/TTF/DejaVuSans.ttf", "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf",
    "/usr/share/fonts/TTF/DejaVuSansCondensed.ttf", "/usr/share/fonts/TTF/DejaVuSansCondensed-Bold.ttf",
]
MASK = (1 << 64) - 1


def mix(x):
    x = x * 0x9e3779b97f4a7c15 & MASK
    x ^= x >> 32
    x = x * 0xd6e8feb86659fd93 & MASK
    return x ^ x >> 32


def glyph_hash(level):
    """formats::content_hash of a glyph: white pixels with coverage 1..15."""
    h, w = level.shape
    total = 0
    for i in np.flatnonzero(level.ravel()):
        total += mix(int(i) << 32 | int(level.flat[i]) << 16 | 0x7fff)
    return mix((total & MASK) ^ mix(1 << 63 | w << 32 | h)) or 1


def outline(face, char, w, h):
    """The character's ink stretched to w x h source pixels, FINE samples each, 0..1; None if the face lacks it."""
    size = 400
    f = _face(face, size)
    if f.getmask(char).getbbox() is None or bytes(f.getmask(char)) == bytes(f.getmask("\uffff")):
        return None
    box = f.getbbox(char)
    im = Pil.new("L", (box[2] - box[0] + 8, box[3] - box[1] + 8), 0)
    ImageDraw.Draw(im).text((4 - box[0], 4 - box[1]), char, fill=255, font=f)
    im = im.crop(im.getbbox())
    return np.asarray(im.resize((w * FINE, h * FINE), Pil.LANCZOS), np.float32) / 255


_faces = {}


def _face(path, size):
    if path not in _faces:
        _faces[path] = ImageFont.truetype(path, size)
    return _faces[path]


def weigh(ink, target):
    """Thicken or thin strokes until the glyph covers as much as the original, by at most 0.45 source pixels."""
    solid = (ink > 0.5).astype(np.uint8)
    p = np.pad(solid, FINE)
    d = cv2.distanceTransform(p, cv2.DIST_L2, 5) - cv2.distanceTransform(1 - p, cv2.DIST_L2, 5)
    d = d[FINE:-FINE, FINE:-FINE]
    lo, hi = -0.45 * FINE, 0.45 * FINE
    for _ in range(12):
        t = (lo + hi) / 2
        lo, hi = (lo, t) if np.clip(d + t + 0.5, 0, 1).mean() > target else (t, hi)
    # one output pixel wide edge
    return np.clip((d + (lo + hi) / 2) / (FINE / S) + 0.5, 0, 1)


def likeness(hr, lr):
    small = cv2.resize(hr, (lr.shape[1], lr.shape[0]), interpolation=cv2.INTER_AREA)
    a, b = small - small.mean(), lr - lr.mean()
    n = np.sqrt((a * a).sum() * (b * b).sum())
    return float((a * b).sum() / n) if n > 1e-6 else 1.0


def load():
    for e in json.load(open(ASSETS / "index.json"))["entries"]:
        if e["type"] != "fnt":
            continue
        a = cv2.imread(str(ASSETS / e["png"]), cv2.IMREAD_UNCHANGED)
        a = a[..., 3] if a.ndim == 3 and a.shape[2] == 4 else a[..., 0] if a.ndim == 3 else a
        a = np.rint(a / 17).astype(np.uint8)
        yield e["name"], [(i + 32, a[y:y + h, x:x + w]) for i, (w, h, _, _, _, x, y) in enumerate(e["glyphs"]) if w and h]


def run():
    OUT.mkdir(exist_ok=True)
    report, index = {}, {}
    for name, glyphs in load():
        text = {c: bytes([c]).decode("cp1252", "replace") for c, _ in glyphs}
        letters = [(c, g) for c, g in glyphs if text[c].isascii() and text[c].isalnum()]
        score = {}
        for face in FACES:
            s = []
            for c, g in letters:
                o = outline(face, text[c], g.shape[1], g.shape[0])
                lr = g.astype(np.float32) / 15
                s.append(likeness(weigh(o, lr.mean()), lr))
            score[face] = float(np.mean(s))
        face = max(score, key=score.get)
        use = score[face] >= 0.74
        fitted = 0
        low = upscale.esrgan([np.repeat(np.pad(g * 17, upscale.PAD)[..., None], 3, 2).astype(np.float32) for _, g in glyphs], upscale.LINE)
        for (c, g), big in zip(glyphs, low):
            lr = g.astype(np.float32) / 15
            o = outline(face, text[c], g.shape[1], g.shape[0]) if use and text[c] != "\ufffd" else None
            hr = None
            if o is not None:
                fit = weigh(o, lr.mean())
                if likeness(fit, lr) >= 0.4 or max(g.shape) <= 3:
                    hr = cv2.resize(fit, (g.shape[1] * S, g.shape[0] * S), interpolation=cv2.INTER_AREA)
                    fitted += 1
            if hr is None:
                p = upscale.PAD * S
                v = big[p:-p, p:-p].astype(np.float32).mean(axis=2) / 255
                hr = np.clip((v - 0.5) * 1.6 + 0.5, 0, 1) if set(np.unique(g)) <= {0, 15} else v
            key = f"{glyph_hash(g):016x}"
            rgba = np.full(hr.shape + (4,), 255, np.uint8)
            rgba[..., 3] = np.rint(hr * 255)
            cv2.imwrite(str(OUT / f"{key}.png"), rgba)
            index[key] = {"w": int(g.shape[1]), "h": int(g.shape[0]), "name": f"{name}:{c}"}
        report[name] = {"face": face.rsplit("/", 1)[-1] if use else None, "likeness": round(score[face], 3), "fitted": fitted, "glyphs": len(glyphs)}
        print(name, report[name], flush=True)
    (ART / "glyphs.json").write_text(json.dumps({"index": index, "report": report}))


def specimen(name, text):
    """A line of text from original and new glyphs, for review."""
    e = next(e for e in json.load(open(ASSETS / "index.json"))["entries"] if e["type"] == "fnt" and e["name"] == name)
    glyphs = {c: g for c, g in next(g for n, g in load() if n == name)}
    out = [np.zeros((e["line_height"] * S + 8, 900 * S // 2), np.uint8) for _ in range(2)]
    pen = 2
    for ch in text:
        c = ord(ch.encode("cp1252"))
        w, h, x, y, adv, _, _ = e["glyphs"][c - 32]
        if c in glyphs and pen + x + w < 440:
            key = f"{glyph_hash(glyphs[c]):016x}"
            a = cv2.imread(str(OUT / f"{key}.png"), cv2.IMREAD_UNCHANGED)[..., 3]
            b = cv2.resize(glyphs[c] * 17, (w * S, h * S), interpolation=cv2.INTER_NEAREST)
            for o, g in zip(out, (b, a)):
                t = o[y * S:y * S + g.shape[0], (pen + x) * S:(pen + x) * S + g.shape[1]]
                np.maximum(t, g[:t.shape[0]], out=t)
        pen += adv
    return np.vstack(out)
