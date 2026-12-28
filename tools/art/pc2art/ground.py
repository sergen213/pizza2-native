"""City ground pictures, 4096x2048, at three times the size.

Kandinsky ImageSR 2.0 (localsr) redraws overlapping blocks of the original at 4x. `cut` writes the blocks, a shell loop with
.local/kandinsky.sh redraws them, `build` reduces them to 3x, gives them the tones of the source back and joins them along the cheapest path.
Gravel, and a part of the lawns, come from `template`, and so does a block in PLAIN: two upscaler models mixed, then corrected to the source.
The shadows of buildings are not in these pictures: the game bakes them into its own copy, and the mirror multiplies them on top."""
import json

import cv2
import numpy as np

from . import assets, upscale
from .assets import ART
from .scenes import quiet, seam_mask

OUT = ART / "ground"
S = 3
BLOCK, LAP = 1024, 24                   # of the upscaler, in source pixels
# The model works in tiles of 256 source pixels, 192 apart, about 10 s each. Blocks of 3 and 4 tiles, laid 25 to 32 pixels over each other, need 200 for a city.


def spread(size, blocks):
    """(first pixel, size) of each block."""
    step = (sum(blocks) - size) / (len(blocks) - 1)
    return [(round(sum(blocks[:i]) - i * step), b) for i, b in enumerate(blocks)]


COLUMNS, ROWS = spread(4096, [832, 640, 640, 640, 640, 832]), spread(2048, [640, 832, 640])
GRAVEL = {                              # paths that `materials` misses: a point for every 100 pixels
    "mad": [(4043, 1127), (3885, 1209), (4024, 1204)],
    "mos": [(1290, 1484), (1360, 1449), (1430, 1414), (1520, 1363), (1600, 1323), (1660, 1293), (2112, 1518)],
    "par": [(2681, 1837), (1909, 2036), (1960, 2005), (1965, 1975), (2001, 2036), (2101, 2033)],
    "rio": [(3691, 329), (3765, 342), (3805, 383), (3857, 409), (3897, 432), (3931, 443)],
    "syd": [(1182, 1762), (1201, 1779), (1195, 1798), (1250, 1985), (1260, 2011), (1266, 2037)],
    "tok": [(1632, 8), (1692, 31), (1744, 11)],
    "yor": [(2240, 911), (2085, 768), (2108, 776), (1788, 910), (1818, 930), (1805, 950), (1788, 979), (2531, 540), (2551, 560), (2525, 580)],
}
PAVED = {"rom": [(1222, 12), (1245, 8), (1515, 143), (1548, 165), (1530, 190), (1465, 160), (1222, 40)]}   # not gravel, though it lies in a park
LANES = {                               # streets of gravel outside of parks: how brown the gravel is at most, width, centre lines
    "mos": (45, 26, [[(2500, 822), (2610, 874)], [(2667, 907), (3040, 1077)], [(2859, 811), (3219, 992)], [(2480, 790), (2657, 706), (2840, 786)], [(3285, 1024), (3787, 1272)], [(3080, 1112), (3613, 1365)]]),
    "rom": (32.5, 40, [[(862, 0), (1470, 308)], [(2769, 496), (2952, 596), (3296, 418), (3121, 326)]]),
}
SOFT = {"lon": 0.5}                     # share of the enlarged version in rough paving: the model gives round stones hard rims
PLAIN = {}                              # {city: {(column, row), ...}}: turned down after looking


def cities():
    return {i.stem: i for i in assets.images().values() if i.name.startswith("backgrounds/")}


def path(img):
    return OUT / "x3" / f"{img.stem}.png"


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


# ---- blocks redrawn ------------------------------------------------------------------------------------------------

def redrawn(img, i, j, kind="out"):
    return OUT / "kandinsky" / kind / f"{img.stem}-{i}-{j}.png"


def cut(only=None):
    """Writes the blocks; returns the name of each that still has to be redrawn."""
    todo = []
    for name, img in cities().items():
        if only and name not in only:
            continue
        src = img.rgba()[..., 2::-1]
        for j, (y, h) in enumerate(ROWS):
            for i, (x, w) in enumerate(COLUMNS):
                if not redrawn(img, i, j, "in").exists():
                    write(redrawn(img, i, j, "in"), src[y:y + h, x:x + w])
                if not redrawn(img, i, j).exists():
                    todo.append(redrawn(img, i, j).stem)
    return todo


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


def displacement(ref, got):
    """Median and 95th percentile in source pixels."""
    o = offsets(ref, got, 24, 9)
    return [round(float(v), 2) for v in np.percentile(np.hypot(o[:, 2], o[:, 3]) / S, (50, 95))] if len(o) else [0, 0]


def settle(got, src):
    """A block at S times the size with the tones of the original; and how good it is."""
    big = cv2.resize(got, (src.shape[1] * S, src.shape[0] * S), interpolation=cv2.INTER_AREA).astype(np.float32)
    ref = cv2.resize(src, (big.shape[1], big.shape[0]), interpolation=cv2.INTER_CUBIC)
    m = {"shift": displacement(ref, big), "tone": round(float(np.abs(cv2.GaussianBlur(upscale.shrink(big, S) - src, (0, 0), 4)).mean()), 1)}
    big = upscale.back_project(big, src, 0, sigma=2, rounds=3)
    m["left"] = round(float(np.abs(cv2.GaussianBlur(upscale.shrink(big, S) - src, (0, 0), 1)).mean()), 1)
    return big, m


def materials(src, places=(), brown=False, paved=()):
    """Where gravel on the paths between lawns is, lawn, and rough paving, at S times the size. The model makes curls like letters of the first and a
    woven pattern of the second. Paving can have the colours of gravel (London, Rome), so gravel is only what lies inside a park."""
    f = src.astype(np.float32)
    grey, near, soft = f.mean(axis=2), cv2.medianBlur(src, 7).astype(np.float32), cv2.GaussianBlur(f, (0, 0), 2)
    disc = lambda d: cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (d, d))
    large = lambda m, least: np.isin((k := cv2.connectedComponentsWithStats(m))[1], [i for i in range(1, k[0]) if k[2][i][4] >= least]).astype(np.uint8)
    over_blue, over_red = near[..., 1] - near[..., 0], near[..., 1] - near[..., 2]
    green = ((over_blue > 32) & (over_red > -4) | (over_blue > 42) & (over_red > -26)).astype(np.uint8)
    green = large(cv2.morphologyEx(green, cv2.MORPH_OPEN, disc(5)), 150)
    mean = cv2.GaussianBlur(grey, (0, 0), 2.5)
    calm = np.sqrt(np.maximum(cv2.GaussianBlur(grey * grey, (0, 0), 2.5) - mean * mean, 0)) < 14
    park = cv2.morphologyEx(large(cv2.morphologyEx(green, cv2.MORPH_OPEN, disc(25)), 1500), cv2.MORPH_CLOSE, disc(35))
    rough = cv2.blur(np.abs(grey - cv2.blur(grey, (3, 3))), (7, 7)) > 6
    level = near.mean(axis=2)
    stones = (near[..., 2] - near[..., 0] < 36) & (np.abs(near[..., 1] - level) < 9) & rough & (level > 55) & (level < 170)
    loose = stones & (cv2.fillPoly(np.zeros_like(green), [np.array(paved, np.int32).reshape(-1, 2)], 1) == 0) if len(paved) else stones
    sand = np.zeros_like(green)
    if brown:                           # Madrid: browner gravel, and the sand round the pond
        tint, reddish = near[..., 2] - near[..., 0], (over_red < -4) & (over_red > -30)
        loose = loose | (tint < 58) & reddish & rough & (level > 90) & (level < 205)
        sand = cv2.morphologyEx(((tint > 38) & (tint < 65) & reddish & (level > 135)).astype(np.uint8), cv2.MORPH_CLOSE, disc(9))
        sand = large(cv2.morphologyEx(sand, cv2.MORPH_OPEN, disc(13)), 3000)
    gravel = cv2.morphologyEx((loose & (park > 0)).astype(np.uint8), cv2.MORPH_CLOSE, disc(7))
    gravel = large(cv2.morphologyEx(gravel, cv2.MORPH_OPEN, disc(9)), 200)
    narrow = cv2.morphologyEx(cv2.morphologyEx(loose.astype(np.uint8), cv2.MORPH_CLOSE, disc(7)), cv2.MORPH_OPEN, disc(7))
    narrow &= 1 - cv2.morphologyEx(narrow, cv2.MORPH_OPEN, disc(43))    # paths, no paving
    around = cv2.dilate(cv2.morphologyEx(park, cv2.MORPH_CLOSE, disc(75)), disc(17))
    for x, y in places:
        gravel[y - 4:y + 5, x - 4:x + 5] = 1
        cv2.circle(around, (x, y), 55, 1, -1)
    narrow &= around
    for _ in range(50):                 # corners, and the ends at the pavement
        gravel |= cv2.dilate(gravel, disc(3)) & narrow
    gravel |= cv2.morphologyEx(gravel, cv2.MORPH_CLOSE, disc(21)) & (1 - green)
    gravel = cv2.dilate(gravel | sand, disc(3))
    grown = lambda m: np.clip(cv2.resize(cv2.GaussianBlur(m.astype(np.float32), (0, 0), 1), None, fx=S, fy=S, interpolation=cv2.INTER_LINEAR), 0, 1)[..., None]
    paving = cv2.morphologyEx(cv2.morphologyEx((stones & (green == 0)).astype(np.uint8), cv2.MORPH_CLOSE, disc(9)), cv2.MORPH_OPEN, disc(17)) & (1 - gravel)
    paving &= 1 - cv2.dilate(large((src.min(axis=2) > 165).astype(np.uint8), 28), disc(5))  # white markings
    return grown(gravel), grown((green > 0) & calm), grown(paving)


def lanes(src, most, wide, lines):
    """The gravel of LANES at S times the size, without the white markings on it."""
    band = np.zeros(src.shape[:2], np.uint8)
    cv2.polylines(band, [np.array(line, np.int32) for line in lines], False, 1, wide)
    grey, near = src.mean(axis=2).astype(np.float32), cv2.blur(src, (9, 9)).astype(np.float32)
    disc = lambda d: cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (d, d))
    rough = cv2.blur(np.abs(grey - cv2.blur(grey, (3, 3))), (7, 7)) > 7
    m = band & (rough & (near[..., 2] - near[..., 0] < most)).astype(np.uint8)
    m = cv2.morphologyEx(cv2.morphologyEx(m, cv2.MORPH_CLOSE, disc(9)), cv2.MORPH_OPEN, disc(15))
    m = cv2.erode(m, disc(3)) & 1 - cv2.dilate((cv2.medianBlur(src, 3).min(axis=2) > 165).astype(np.uint8), disc(5))
    return np.clip(cv2.resize(cv2.GaussianBlur(m.astype(np.float32), (0, 0), 1), None, fx=S, fy=S, interpolation=cv2.INTER_LINEAR), 0, 1)[..., None]


def strip(up, long, wide, at=1):
    """A slanted strip in 38x26 source pixels, with soft edges."""
    k, along = np.zeros((26 * 8, 38 * 8), np.float32), np.array([1, -0.5 if up else 0.5]) / 1.118
    a, b = along * long / 2, np.array([-along[1], along[0]]) * wide / 2
    cv2.fillPoly(k, [np.int32((np.array([19, 13]) + [a + b, a - b, -a - b, -a + b]) * 8)], 1)
    return cv2.resize(k, (38 * at, 26 * at), interpolation=cv2.INTER_AREA)


def stop_lines(src):
    """The white bars where cars wait: (left, top, rises to the right). Each has road on both sides and at both ends."""
    y, found = src.min(axis=2).astype(np.float32), []
    row, col = np.mgrid[:26, :38]
    for up in (False, True):
        bar, near = strip(up, 27, 3.8), strip(up, 31, 7.6)
        like = np.nan_to_num(cv2.matchTemplate(y, bar, cv2.TM_CCOEFF_NORMED, mask=(near > 0).astype(np.float32)), posinf=0, neginf=0)
        a = np.array([1, -0.5 if up else 0.5]) / 1.118
        u, w = (col - 18.5) * a[0] + (row - 12.5) * a[1], (row - 12.5) * a[0] - (col - 18.5) * a[1]
        ends = [(abs(w) < 1.2) & (abs(s * u - 17.75) < 1.25) for s in (1, -1)]
        sides = [(abs(u) < 11) & (abs(s * w - 3.5) < 0.7) for s in (1, -1)]
        while (best := cv2.minMaxLoc(like))[1] >= 0.62:
            x, top = best[3]
            like[max(0, top - 10):top + 11, max(0, x - 14):x + 15] = 0
            part = y[top:top + 26, x:x + 38]
            around = [part[m].mean() for m in ends + sides]
            inside = src[top:top + 26, x:x + 38][strip(up, 24, 2.2) > 0.9].astype(np.float32)
            tint = np.median(inside[:, 2] - inside[:, 0])
            even = inside.min(axis=1).std() < (16 if tint > 17 else 34)    # the rim of a quay is browner and mottled
            if part[bar > 0.9].mean() - max(around) > 22 and abs(around[2] - around[3]) < 45 and 1.5 < tint < 23 and even:
                found.append((x, top, up))
    return found


def filled(big, src):
    """The model writes tiny letters into many stop lines: closes them, with the colour of the original."""
    for x, top, up in stop_lines(src):
        part = big[top * S:(top + 26) * S, x * S:(x + 38) * S]
        flat = cv2.morphologyEx(np.clip(part, 0, 255).astype(np.uint8), cv2.MORPH_CLOSE, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (9, 9))).astype(np.float32)
        if (flat - part).mean(axis=2)[strip(up, 25, 2.4, S) > 0.9].mean() < 3:
            continue                    # nothing in it
        inside = strip(up, 25, 2.4) > 0.9
        flat += src[top:top + 26, x:x + 38][inside].mean(axis=0) - cv2.resize(flat, (38, 26), interpolation=cv2.INTER_AREA)[inside].mean(axis=0)
        part += (cv2.GaussianBlur(flat, (0, 0), 1) - part) * strip(up, 27, 3.4, S)[..., None]
    return big


def mended(big, img):
    plain, (gravel, lawn, paving) = template(img).astype(np.float32), materials(img.rgba()[..., 2::-1].copy(), GRAVEL.get(img.stem, ()), img.stem == "mad", PAVED.get(img.stem, ()))
    if img.stem in LANES:
        gravel = np.maximum(gravel, lanes(img.rgba()[..., 2::-1].copy(), *LANES[img.stem]))
    big = big + (plain - big) * gravel
    big += (plain - big) * lawn * 0.6
    big += (plain - big) * paving * SOFT.get(img.stem, 0)
    return filled(big, img.rgba()[..., 2::-1])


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


def build(only=None):
    for name, img in cities().items():
        if only and name not in only:
            continue
        src, blocks, report = quiet(img.rgba()[..., 2::-1]).astype(np.float32), {}, {}
        for j, (y, h) in enumerate(ROWS):
            for i, (x, w) in enumerate(COLUMNS):
                if (i, j) in PLAIN.get(name, ()):
                    blocks[i, j] = template(img)[y * S:(y + h) * S, x * S:(x + w) * S].astype(np.float32)
                    continue
                blocks[i, j], m = settle(cv2.imread(str(redrawn(img, i, j))), src[y:y + h, x:x + w])
                report[f"{i}-{j}"] = m
                print(name, i, j, json.dumps(m), flush=True)
        write(path(img), mended(joined(blocks, [x for x, _ in COLUMNS], [y for y, _ in ROWS]), img))
        path(img).with_suffix(".json").write_text(json.dumps(report, indent=1))


def run():
    todo = cut()
    print("\n".join(todo))              # for the shell loop
    build([name for name in cities() if not any(t.startswith(name) for t in todo) and not path(cities()[name]).exists()] or ["nothing"])


def entries():
    """For the pack: links [(file, its path in the pack)] and the index's "grounds"."""
    done = [img for img in cities().values() if path(img).exists()]
    rel = lambda img: f"grounds/{img.stem}.png"
    return [(path(img), rel(img)) for img in done], {img.hash: {"file": rel(img), "scale": S, "w": img.w, "h": img.h, "name": img.name} for img in done}
