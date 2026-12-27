"""City ground pictures, 4096x2048, at three times the size.

`template`: two upscaler models mixed, then corrected to the source. `redrawn`: GPT Image 2 paints blocks of that template again; every block is laid
over the template by local displacements, gets the tones of the source back, and is joined to its neighbours along the cheapest path.
The shadows of buildings are not in these pictures: the game bakes them into its own copy, and the mirror multiplies them on top."""
import json

import cv2
import numpy as np

from . import assets, codex, upscale
from .assets import ART
from .scenes import quiet, seam_mask

OUT = ART / "ground"
S = 3
BLOCK, LAP = 1024, 24                   # of the upscaler, in source pixels
TW, TH = 1448 // S, 1086 // S           # a block for GPT Image 2, which answers with about 1.57 million pixels
LEAST_LAP = 24

PROMPT = """This is an archival restoration, not a redesign. The attached picture is a fixed template: a cut-out of the painted ground of a city, seen at an angle from above, from a late-1990s game. In the whole city there are asphalt streets with white markings, pavements of small stone slabs, lawns with paths and tiny flowers along their edges, {what}; this cut-out shows only some of it.
Rules:
- Same canvas and framing to the pixel. Every kerb, line, marking, wall, path, slab, flower, stone, stain and shadow stays at exactly the same position, size and angle. The picture continues beyond its borders; do not add borders or vignettes.
- Same palette, brightness, contrast and softness of the shadows everywhere. Do not make it warmer, more saturated or more contrasty. Dark smooth patches are shadows of buildings: keep them exactly as they are.
- Every surface stays the material it is. Brown and grey-brown strips beside water and at the foot of walls are dry earth and mud with small stones, never water, without ripples or reflections. The line where the water ends stays where it is. Water is calm.
- Asphalt is fine, flat and even, like a photograph of a smooth street from far above: soft cloudy stains and hardly visible powder-fine grain. No worm-like, curled, scaly, woven or bubbly texture, no cracks where the template has none.
- Otherwise only recover crisp natural detail that fits what is there: clean straight edges of the white paint, the joints of each slab in the same pattern as in the template, short fine grass, single stones in gravel and walls.
- Bushes, hedges and reeds keep their outline and their very small leaves: many tiny leaves as in the template, no big leaves, no new highlights.
- Street markings stay straight and evenly spaced, with the same number of stripes.
- No repeating pattern anywhere: no two slabs, stones or patches look alike.
- Do not add, remove, move or replace any object. No text, no new signs, no new plants."""
CANAL = "canals and rivers with stone walls, bushes, bridges"
WHAT = {
    "ber": CANAL, "lon": CANAL + ", a pond", "mad": "roundabouts, a pond", "mos": CANAL,
    "par": CANAL + ", an iron lattice tower", "rio": "a sand beach with small sunshades and people, a wooden hut, rocks, the sea, a rocky hill",
    "rom": CANAL + ", an excavated field of ruins", "syd": "the sea with quays, wooden piles, low cliffs, a sand beach, rocks, ponds",
    "tok": "the sea with quays on wooden piles, a red lattice tower", "yor": "the sea with quays on wooden piles, canals with bushes, ponds",
}
STRICT = "\n- IMPORTANT: an earlier attempt moved or changed things. Trace the template exactly, like an overlay that must match it pixel for pixel."


def cities():
    return {i.stem: i for i in assets.images().values() if i.name.startswith("backgrounds/")}


def path(img):
    return OUT / "redrawn" / f"{img.stem}.png"


def write(path, bgr):
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_name("." + path.name)
    cv2.imwrite(str(tmp), (np.clip(bgr, 0, 255) + 0.5).astype(np.uint8), [cv2.IMWRITE_PNG_COMPRESSION, 4])
    tmp.rename(path)


# ---- the template ---------------------------------------------------------------------------------------------------

def modelled(src, model):
    """The whole picture through one model, at S times the size."""
    h, w = src.shape[:2]
    p = np.pad(src, ((LAP, LAP), (LAP, LAP), (0, 0)), mode="edge")
    at = [(y, x) for y in range(0, h, BLOCK) for x in range(0, w, BLOCK)]
    out = np.empty((h * S, w * S, 3), np.uint8)
    for (y, x), big in zip(at, upscale.esrgan([p[y:y + BLOCK + 2 * LAP, x:x + BLOCK + 2 * LAP] for y, x in at], model=model, side=BLOCK)):
        big = cv2.resize(big, (big.shape[1] // 4 * S, big.shape[0] // 4 * S), interpolation=cv2.INTER_AREA)[LAP * S:-LAP * S, LAP * S:-LAP * S]
        out[y * S:y * S + big.shape[0], x * S:x * S + big.shape[1]] = big
    return out


def grain(src, seed=1):
    """Noise finer than a source pixel, as strong as the source's own noise there. Lines and spots do not count as noise."""
    g = src.mean(axis=2).astype(np.float32)
    fine = np.abs(g - cv2.GaussianBlur(g, (0, 0), 1))
    level = cv2.GaussianBlur(cv2.medianBlur(fine, 5), (0, 0), 3) * 1.48
    n = np.random.default_rng(seed).standard_normal((g.shape[0] * S, g.shape[1] * S), np.float32)
    n = cv2.GaussianBlur(n, (0, 0), 0.7)
    n -= cv2.GaussianBlur(n, (0, 0), 2.5)
    return n / n.std() * cv2.resize(level, (n.shape[1], n.shape[0]), interpolation=cv2.INTER_LINEAR)


def template(img, line=0.35, keep=0.5, noise=0.45, sharp=0.3):
    path = OUT / "template" / f"{img.stem}.png"
    if not path.exists():
        src = img.rgba()[..., 2::-1].astype(np.float32)
        big = modelled(src, upscale.PAINT).astype(np.float32) * (1 - line)
        big += modelled(src, upscale.LINE).astype(np.float32) * line    # PAINT invents scratches, LINE keeps the pattern of the paving
        big += sharp * (big - cv2.GaussianBlur(big, (0, 0), 1.2))
        big = upscale.back_project(big, quiet(src).astype(np.float32), keep)
        write(path, big + noise * grain(src)[..., None])
    return cv2.imread(str(path))


# ---- blocks painted again -------------------------------------------------------------------------------------------

def steps(size, block):
    n = 1 + -(-(size - block) // (block - LEAST_LAP))
    return [round(i * (size - block) / (n - 1)) for i in range(n)]


def flat(x):
    """Brightness without tone and contrast, for comparing the shapes of two pictures."""
    g = cv2.GaussianBlur(cv2.cvtColor(np.clip(x, 0, 255).astype(np.uint8), cv2.COLOR_BGR2GRAY).astype(np.float32), (0, 0), 1.2)
    m = cv2.GaussianBlur(g, (0, 0), 20)
    return np.clip(128 + 40 * (g - m) / (np.sqrt(cv2.GaussianBlur((g - m) ** 2, (0, 0), 20)) + 4), 0, 255).astype(np.uint8)


def offsets(ref, got, half=48, reach=12, step=32):
    """Displacement of `got` against `ref` at a grid of points: rows of x, y, dx, dy, likeness. Points without shapes are left out."""
    a, b = flat(ref), flat(got)
    h, w = a.shape
    out = []
    for y in range(half + reach, h - half - reach, step):
        for x in range(half + reach, w - half - reach, step):
            part = a[y - half:y + half, x - half:x + half]
            if part.std() < 12:
                continue
            r = cv2.matchTemplate(b[y - half - reach:y + half + reach, x - half - reach:x + half + reach], part, cv2.TM_CCOEFF_NORMED)
            _, best, _, (px, py) = cv2.minMaxLoc(r)
            if best < 0.45 or px in (0, 2 * reach) or py in (0, 2 * reach):
                continue
            peak = lambda l, n: 0 if l + n == 2 * best else (l - n) / (l + n - 2 * best) / 2
            out.append((x, y, px - reach + peak(r[py, px - 1], r[py, px + 1]), py - reach + peak(r[py - 1, px], r[py + 1, px]), best))
    return np.array(out, np.float32).reshape(-1, 5)


def field(ref, got, smooth, k=8):
    o = offsets(ref, got)
    h, w = ref.shape[:2]
    middle = np.median(o[:, 2:4], axis=0) if len(o) else np.zeros(2, np.float32)
    weight, sums = np.zeros((h // k + 1, w // k + 1), np.float32), np.zeros((h // k + 1, w // k + 1, 2), np.float32)
    for x, y, dx, dy, like in o:
        if abs(dx - middle[0]) < 6 and abs(dy - middle[1]) < 6:     # paving repeats, so a match can be off by one slab
            c = (like - 0.4) ** 2
            weight[int(y) // k, int(x) // k] += c
            sums[int(y) // k, int(x) // k] += c * np.array([dx, dy])
    blur = lambda z: cv2.GaussianBlur(z, (0, 0), smooth / k, borderType=cv2.BORDER_REFLECT)
    return cv2.resize((blur(sums) + 1e-5 * middle) / (blur(weight) + 1e-5)[..., None], (w, h), interpolation=cv2.INTER_CUBIC)


def warp(im, f):
    y, x = np.mgrid[:im.shape[0], :im.shape[1]].astype(np.float32)
    return cv2.remap(im, x + f[..., 0], y + f[..., 1], cv2.INTER_CUBIC, borderMode=cv2.BORDER_REPLICATE)


def displacement(ref, got):
    """Median and 95th percentile in source pixels."""
    o = offsets(ref, got, 24, 9)
    return [round(float(v), 2) for v in np.percentile(np.hypot(o[:, 2], o[:, 3]) / S, (50, 95))] if len(o) else [0, 0]


def settle(ref, got, src):
    """A painted block at the place and with the tones of the original; and how good it is."""
    if got.shape != ref.shape:
        got = cv2.resize(got, (ref.shape[1], ref.shape[0]), interpolation=cv2.INTER_LANCZOS4)
    got = got.astype(np.float32)
    m = {"before": displacement(ref, got)}
    f = field(ref, got, 60)
    f = f + field(ref, warp(got, f), 32)
    got = warp(got, f)
    m["after"] = displacement(ref, got)
    m["tone"] = round(float(np.abs(cv2.GaussianBlur(upscale.shrink(got, S) - src, (0, 0), 4)).mean()), 1)
    got = upscale.back_project(got, src, 0, sigma=2, rounds=3)
    m["left"] = round(float(np.abs(cv2.GaussianBlur(upscale.shrink(got, S) - src, (0, 0), 1)).mean()), 1)
    return got, m


def fine(m):
    return m["after"][0] <= 0.25 and m["after"][1] <= 0.75 and m["left"] <= 5


def joined(blocks, xs, ys):
    """{(column, row): block} to one picture: the blocks of a row first, then the rows."""
    def add(acc, new, at, axis):
        if axis == 0:
            acc, new = acc.swapaxes(0, 1), new.swapaxes(0, 1)
        lap = acc.shape[1] - at
        m = seam_mask(acc[:, at:], new[:, :lap], 1, soft=2.5)
        acc = np.concatenate([acc[:, :at], acc[:, at:] * (1 - m) + new[:, :lap] * m, new[:, lap:]], axis=1)
        return acc.swapaxes(0, 1) if axis == 0 else acc
    whole = None
    for j, y in enumerate(ys):
        row = blocks[0, j]
        for i, x in enumerate(xs[1:], 1):
            row = add(row, blocks[i, j], x * S, 1)
        whole = row if whole is None else add(whole, row, y * S, 0)
    return whole


def redrawn(img, workers=5, tries=2):
    out = path(img)
    if out.exists():
        return out
    big, src = template(img), quiet(img.rgba()[..., 2::-1]).astype(np.float32)
    xs, ys = steps(img.w, TW), steps(img.h, TH)
    cut = lambda a, i, j, s: a[ys[j] * s:(ys[j] + TH) * s, xs[i] * s:(xs[i] + TW) * s]
    todo, blocks, report = [(i, j) for j in range(len(ys)) for i in range(len(xs))], {}, {}
    for attempt in range(tries):
        jobs = [(f"ground-{img.stem}-{i}-{j}-{attempt}", cut(big, i, j, S), PROMPT.format(what=WHAT[img.stem]) + STRICT * bool(attempt) + "\n" * max(0, attempt - 1)) for i, j in todo]
        for (i, j), answer in zip(list(todo), codex.run_all(jobs, workers)):
            if answer is None:
                continue
            block, m = settle(cut(big, i, j, S), cv2.imread(str(answer)), cut(src, i, j, 1))
            if (i, j) not in report or m["after"] < report[i, j]["after"]:
                blocks[i, j], report[i, j] = block, {**m, "attempt": attempt}
            if fine(m):
                todo.remove((i, j))
            print(f"{img.stem} {i}-{j}: {json.dumps(m)} {'ok' if fine(m) else 'REJECTED'}", flush=True)
    for i, j in todo:                   # the template is always right, only less detailed
        blocks[i, j] = cut(big, i, j, S).astype(np.float32)
        report[i, j] = {**report.get((i, j), {}), "template": True}
    write(out, joined(blocks, xs, ys))
    out.with_suffix(".json").write_text(json.dumps({f"{i}-{j}": m for (i, j), m in sorted(report.items())}, indent=1))
    return out


def run(only=None, workers=5):
    for name, img in cities().items():
        if not only or name in only:
            print(redrawn(img, workers), flush=True)


def entries():
    """For the pack: links [(file, its path in the pack)] and the index's "grounds"."""
    done = [img for img in cities().values() if path(img).exists()]
    rel = lambda img: f"grounds/{img.stem}.png"
    return [(path(img), rel(img)) for img in done], {img.hash: {"file": rel(img), "scale": S, "w": img.w, "h": img.h, "name": img.name} for img in done}
