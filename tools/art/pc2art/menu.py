"""Main menu for windows wider than 4:3, where the button column moves to the right edge: the whole table and pizza without
the column, the parts of the column left of SPLIT as cut-outs, and the column without the pizza that shines through it.

The loading picture shows the same pizza without column and veil, at the same place to a hundredth of a pixel. The menu is
that picture under a white veil, menu = k * loading + (1 - k) * 255 with k depending on x only."""
import cv2
import numpy as np
from scipy import ndimage

from . import assets, codex, generate, sheet, upscale, wide
from .assets import ART

MENU, SUB, LOADING = "pictures/pe_startscreen.tga", "sprites/pe_sub_startscreen.spr", "pictures/pe_loading.tga"
OUT = ART / "menu"
W, H, S = 800, 600, 4
LEFT, RIGHT, SPLIT, BOX = -720, 1520, 596, 536
JOIN = (490, 530)                          # the menu picture ends here, the veiled loading picture takes over
CLEAR = 900                                # no veil beyond
MIST = 320                                 # reach of the veil on the table, from the plate's rim
SEND = (1620, 972)                         # for 1000 x 600 screen pixels

PLATE = """The attached picture is part of a full-screen background from a late-1990s game: the right part of a large baked pizza on a white plate with orange rings, on a brown wooden table, seen from above at an angle. The flat grey area is empty. Outpaint it: paint the grey area so that the scene simply continues there.
In the grey area: the white plate ends a little further right in one single smooth elliptical rim, concentric with the orange ring and the pizza, with a soft dark shadow on the table. Everything beyond the rim is the empty warm dark brown wooden table with fine horizontal grain, calm and slightly out of focus, to the right border. In the upper right and lower right corners the table is visible too.
Rules:
- The existing part is locked: same pixels, same position, same size, no zoom, no crop. Do not change it.
- Every ring, edge and shadow that crosses the border of the grey area continues exactly at its position and angle. No visible seam, no change of brightness.
- No grey, blurred, mirrored or repeated filler, no vignette, no frame. No second plate, no food on the table, no text, letters, objects, people or panels.{extra}"""
TABLE = """The attached picture is part of a full-screen background from a late-1990s game: a dark brown wooden table in soft shadow, with the rim of a plate on the right. The narrow flat grey strip at the left border is empty. Outpaint it: paint the grey strip so that the wooden table simply continues there, with the same grain, darkness and softness.
Rules:
- The existing part is locked: same pixels, same position, same size, no zoom, no crop. Do not change it.
- No visible seam, no change of brightness, no grey, no mirrored or repeated filler, no vignette, no frame, no objects, no text.{extra}"""


PARCHMENT = """This is a cleanup, not a redesign. The attached picture shows a pale parchment interface column of a late-1990s game on a flat grey background: {what}. Behind the parchment a big round pizza shines through very faintly: curved cream, yellowish and pinkish shapes, a curved line of crust, darker pinkish patches.
Remove these faint pizza shapes completely, so that only clean, even, cream-coloured parchment remains there, with the same soft marbling, fine stains and brown specks as in the clean places of the same picture.
Rules:
- Same canvas and framing to the pixel. All frames, gold borders, horizontal separator lines, shadows and edges stay exactly where and how they are, straight and continuous.
- Same average brightness and colour as the clean parchment. No new patterns, objects, text, icons, lines, borders or vignettes. Keep the existing brown stains and specks.
- The flat background stays exactly uniform medium grey."""
COLUMN = [("top", 0, 256, "five empty button rows separated by thin horizontal lines, and below them an empty title field in a gold frame"),
          ("panel", 212, 600, "an empty title field and a large empty panel, both in thin gold frames, and one empty row at the bottom")]


def finished(name):
    i = assets.by_name()[name]
    return upscale.read(generate.result(i.hash)).astype(np.float32)


def blend(x, lo, hi):
    t = np.clip((x - lo) / (hi - lo), 0, 1)
    return t * t * (3 - 2 * t)


def veil():
    """k for every column from LEFT to RIGHT at 4x: measured up to JOIN, constant to the middle, then easing to clear."""
    names = assets.by_name()
    a, l = (names[n].rgba()[60:450, :, :3].astype(np.float64) for n in (MENU, LOADING))
    at, k = [], []
    for x in range(300, JOIN[1] - 10, 10):
        s, t = 255 - a[:, x:x + 16].ravel(), 255 - l[:, x:x + 16].ravel()
        at.append(x + 8)
        k.append((s * t).sum() / (t * t).sum())
    p = np.polyfit(at, k, 2)
    x = np.arange(LEFT, RIGHT, 1 / S)
    fitted = np.polyval(p, np.minimum(x, JOIN[1]))
    # run on with the measured slope and turn round softly
    slope = np.polyval(np.polyder(p), JOIN[1])
    low = JOIN[1] + 50
    dip = np.where(x > JOIN[1], fitted + slope * np.minimum(x - JOIN[1], 50) * (1 - np.minimum(x - JOIN[1], 50) / 100), fitted)
    k = dip + (1 - dip) * blend(x, low, CLEAR)
    return np.where(x < 300, np.nan, k).astype(np.float32)


def outpaint(name, prompt, sent, blank, span=1000, first=0, throttle=None):
    """Generated region, `span` screen pixels wide, registered to its known part, as RGB float at the size of the request.
    Attempts before `first` were turned down by eye."""
    known = ~cv2.dilate(blank.astype(np.uint8), np.ones((9, 9), np.uint8)).astype(bool)
    for attempt in range(first, first + 4):
        extra = wide.STRICT * bool(attempt) + "\n" * max(0, attempt - 1)
        out = codex.run(f"menu-{name}-{attempt}", np.clip(sent[..., ::-1] + 0.5, 0, 255).astype(np.uint8), prompt.format(extra=extra), throttle or codex.Throttle(1))
        if out is None:
            continue
        got = cv2.imread(str(out))[..., ::-1].astype(np.float32)
        if got.shape != sent.shape:
            got = cv2.resize(got, (sent.shape[1], sent.shape[0]), interpolation=cv2.INTER_AREA)
        a, b = sheet.edges(sheet.grey(sent)), sheet.edges(sheet.grey(got))
        m = np.eye(2, 3, dtype=np.float32)
        try:
            cc, m = cv2.findTransformECC(a, b, m, cv2.MOTION_AFFINE, (3, 150, 1e-5), known.astype(np.uint8) * 255, 5)
        except cv2.error:
            cc = 0.0
        h, w = a.shape
        c = np.array([[0, 0, 1], [w, 0, 1], [0, h, 1], [w, h, 1]], np.float32)
        shift = float(np.abs(c @ m.T - c[:, :2]).max()) * span / w
        got = cv2.warpAffine(got, m, (w, h), flags=cv2.INTER_CUBIC | cv2.WARP_INVERSE_MAP, borderMode=cv2.BORDER_REFLECT)
        err = float(np.abs(cv2.GaussianBlur(got, (0, 0), 3) - cv2.GaussianBlur(sent, (0, 0), 3))[known].mean())
        grey = float((np.abs(got - 128).max(axis=2) < 6)[blank].mean())
        ok = cc > 0.8 and shift < 4 and err < 15 and grey < 0.02
        print(f"menu {name}: cc {cc:.3f} shift {shift:.2f} error {err:.1f} grey {grey:.3f} {'ok' if ok else 'REJECTED'}", flush=True)
        if ok:
            return got
    return None


# Outer edge of the plate's orange ring in the loading picture. The plate ends a little outside of it.
RING = [(633, 0), (733, 62), (777, 125), (806, 200), (815, 267), (810, 333), (783, 417), (733, 483), (658, 567)]


def outside(x, y, margin):
    """True outside the ring widened by `margin` pixels."""
    (cx, cy), (d1, d2), angle = cv2.fitEllipse(np.array(RING, np.float32))
    t = np.deg2rad(angle)
    u, v = (x - cx) * np.cos(t) + (y - cy) * np.sin(t), -(x - cx) * np.sin(t) + (y - cy) * np.cos(t)
    return (u / (d1 / 2 + margin)) ** 2 + (v / (d2 / 2 + margin)) ** 2 > 1


def beyond_plate(x, y, margin):
    """Where the loading picture shows other things than the plate."""
    return outside(x, y, margin) & (x > 600) | (x > W - 1)


def haze(k):
    """k for every pixel right of x = 600: that of the column on the plate; on the table it starts with
    the value at the nearest point of the rim and clears with the distance, so that it follows the plate."""
    x0, up = 600, 300
    yy, xx = np.mgrid[-up:H + up, x0 - 300:RIGHT].astype(np.float32)
    far, idx = ndimage.distance_transform_edt(outside(xx, yy, 17), return_indices=True)
    rim = (1 - k[(xx[0].astype(int) - LEFT) * S])[idx[1]]
    amount = cv2.GaussianBlur((rim * (1 - blend(far, 0, MIST))).astype(np.float32), (0, 0), 4)
    size = ((RIGHT - x0) * S, H * S)
    amount, far = (cv2.resize(a[up:-up, 300:].astype(np.float32), size, interpolation=cv2.INTER_LINEAR) for a in (amount, far))
    w = blend(far, 0, 6)
    return (k[None, (x0 - LEFT) * S:] * (1 - w) + (1 - amount) * w).astype(np.float32)


def ease_left(full):
    """The cool light on the table above the plate ends within 100 pixels left of the menu picture; let it run out over 400."""
    at = lambda x: round((x - LEFT) * S)
    rows = 170 * S
    soft = lambda a: cv2.GaussianBlur(a[:, None], (0, 0), 12 * S)[:, 0]
    light = soft(full[:rows, at(-60):at(-20)].mean(axis=1)) - soft(full[:rows, at(-460):at(-300)].mean(axis=1))
    light = np.maximum(light, 0) * (1 - blend(np.arange(rows) / S, 40, 150))[:, None]
    x = np.arange(LEFT, 0, 1 / S)
    now = blend(x, -270, -40)
    edge = float(blend(-133, -270, -40))
    then = np.maximum(now, edge * (1 - np.clip((-133 - x) / 430, 0, 1)) ** 2 * (x < -133))
    more = cv2.GaussianBlur((then - now).astype(np.float32)[None], (0, 0), 12 * S)
    full[:rows, :at(0)] += more[..., None] * light[:, None].astype(np.float32)


def heal(gen, real, blank, reach):
    """The real picture where it is known; the tone difference at its border runs out over `reach` pixels of the new part."""
    far, idx = ndimage.distance_transform_edt(blank, return_indices=True)
    core = ~blank
    d = (real - gen) * core[..., None]
    n = cv2.GaussianBlur(core.astype(np.float32), (0, 0), 14)[..., None]
    d = cv2.GaussianBlur(d, (0, 0), 14) / np.maximum(n, 1e-3)
    edge = d[idx[0], idx[1]]
    edge = cv2.GaussianBlur(edge, (0, 0), 20)
    edge *= np.exp(-(np.abs(edge).max(axis=2, keepdims=True) / 45) ** 4)     # large steps are objects, not tone
    new = gen + edge * np.exp(-(far / reach) ** 1.5)[..., None].astype(np.float32)
    w = cv2.GaussianBlur((~cv2.dilate(blank.astype(np.uint8), np.ones((13, 13), np.uint8)).astype(bool)).astype(np.float32), (0, 0), 4)[..., None]
    w = np.where(blank[..., None], 0, w)
    return real * w + new * (1 - w)


def scene():
    """The whole table at 4x, x from LEFT to RIGHT."""
    full = np.zeros((H * S, (RIGHT - LEFT) * S, 3), np.float32)
    at = lambda x: round((x - LEFT) * S)
    clear = finished(LOADING)[..., :3].copy()
    clear[-S:] = clear[-S - 1]             # the last row of the original is a dark line

    # right: only the plate is known; the other things on the loading picture's table are cut away
    x0 = RIGHT - 1000
    real = np.full((H * S, 1000 * S, 3), 128, np.float32)
    real[:, :(W - x0) * S] = clear[:, x0 * S:]
    yy, xx = np.mgrid[0:H * S, 0:1000 * S].astype(np.float32) / S
    xx += x0
    blank = beyond_plate(xx, yy, np.where(yy < 75, 5, 17).astype(np.float32))          # a stain lies on the rim at the top
    real[blank] = 128
    sent = cv2.resize(real, SEND, interpolation=cv2.INTER_AREA)
    small = cv2.resize(blank.astype(np.uint8), SEND, interpolation=cv2.INTER_NEAREST).astype(bool)
    got = outpaint("right", PLATE, sent, small)
    if got is None:
        return None
    got = cv2.resize(got, (1000 * S, H * S), interpolation=cv2.INTER_LANCZOS4)
    # the generated rim is a little narrower at the top: keep to the ring there
    blank |= beyond_plate(xx, yy, (2 + 15 * blend(yy, 150, 240)).astype(np.float32))
    full[:, at(x0):] = heal(got, real, blank, 25 * S)
    full[:, at(300):at(x0 + 40)] = clear[:, 300 * S:(x0 + 40) * S]
    k = veil()[None, :, None]
    full[:, at(300):at(600)] = (k * full + (1 - k) * 255)[:, at(300):at(600)]
    mist = haze(k[0, :, 0])[..., None]
    full[:, at(600):] = mist * full[:, at(600):] + (1 - mist) * 255

    # left: the present surroundings, 53 pixels wider
    menu = finished(MENU)[..., :3]
    old = cv2.imread(str(wide.path(assets.by_name()[MENU], "left")))[..., ::-1].astype(np.float32)
    x1 = LEFT + 1000
    real = np.full((H * S, 1000 * S, 3), 128, np.float32)
    real[:, (-wide.SIDE - LEFT) * S:-LEFT * S] = old[:, :wide.SIDE * S]
    real[:, -LEFT * S:] = menu[:, :x1 * S]
    blank = np.zeros(real.shape[:2], bool)
    blank[:, :(-wide.SIDE - LEFT) * S] = True
    sent = cv2.resize(real, SEND, interpolation=cv2.INTER_AREA)
    got = outpaint("left", TABLE, sent, cv2.resize(blank.astype(np.uint8), SEND, interpolation=cv2.INTER_NEAREST).astype(bool))
    if got is None:
        return None
    full[:, :1000 * S] = heal(cv2.resize(got, (1000 * S, H * S), interpolation=cv2.INTER_LANCZOS4), real, blank, 60 * S)
    ease_left(full)

    x = np.arange(0, JOIN[1], 1 / S)
    w = blend(x, *JOIN)[None, :, None].astype(np.float32)
    veiled = np.zeros_like(menu[:, :JOIN[1] * S])
    veiled[:, 300 * S:] = clear[:, 300 * S:JOIN[1] * S] * k[:, at(300):at(JOIN[1])] + (1 - k[:, at(300):at(JOIN[1])]) * 255
    full[:, at(0):at(JOIN[1])] = menu[:, :JOIN[1] * S] * (1 - w) + veiled * w
    return np.clip(full, 0, 255)


# Outer edge of the title field's frame left of SPLIT, in 4x pixels of the overlay; it runs on to the right.
NOTCH = [(242.6, 870.8), (204.4, 915.4), (204.4, 975.2), (234.9, 1003.6)]
RIM = 27                                   # frame and its inner shadow, 4x pixels


def notch(y0, y1, width):
    """Coverage of the title field, rows y0 to y1, `width` pixels from the overlay's left side."""
    points = [(width + 99, 870.8), *NOTCH, (width + 99, 1003.6)]
    big = np.zeros(((y1 - y0) * 8, width * 8), np.uint8)
    cv2.fillPoly(big, [np.rint((np.array(points) - (0, y0)) * 8).astype(np.int32)], 255)
    return cv2.resize(big, (width, y1 - y0), interpolation=cv2.INTER_AREA).astype(np.float32) / 255


BANDS = [(8, 45), (49, 87), (91, 129), (134, 171), (176, 214), (223, 247), (253, 556), (563, 600)]


def column():
    """The menu at x >= SPLIT without the pizza: the loading picture's share is measured per band and taken out."""
    names = assets.by_name()
    a, l = (names[n].rgba()[..., :3].astype(np.float32) for n in (MENU, LOADING))
    menu = finished(MENU)[..., :3].copy()
    fine = lambda x: cv2.GaussianBlur(x, (0, 0), 1.5) - cv2.GaussianBlur(x, (0, 0), 30)
    fa, fl = fine(a), fine(l)
    share = np.zeros((H, 3), np.float32)
    for y0, y1 in BANDS:
        s, t = fa[y0 + 3:y1 - 3, 606:788], fl[y0 + 3:y1 - 3, 606:788]
        share[y0:y1] = np.clip((s * t).sum((0, 1)) / (t * t).sum((0, 1)), 0.02, 0.2)
    print("pizza share in the column:", [np.round(share[(p + q) // 2], 3).tolist() for p, q in BANDS])
    big = np.repeat(share, S, axis=0)[:, None]
    soft = cv2.GaussianBlur(cv2.resize(l, (W * S, H * S), interpolation=cv2.INTER_CUBIC), (0, 0), 2.5)
    mean = soft[:, SPLIT * S:].mean((0, 1))
    faint = np.clip(menu - big * (soft - mean), 0, 255)

    clean = np.zeros((H * S, (W - SPLIT) * S, 3), np.float32)
    for name, y0, y1, what in COLUMN:
        z, h = 3.1, (y1 - y0) * S
        part = cv2.resize(faint[y0 * S:y1 * S, SPLIT * S:], (round((W - SPLIT) * z), round((y1 - y0) * z)), interpolation=cv2.INTER_AREA)
        x, y = (sheet.SIDE - part.shape[1]) // 2, (sheet.SIDE - part.shape[0]) // 2
        sent = np.full((sheet.SIDE, sheet.SIDE, 3), sheet.MATTE, np.float32)
        sent[y:y + part.shape[0], x:x + part.shape[1]] = part
        out = codex.run(f"menu-column-{name}-0", np.clip(sent[..., ::-1] + 0.5, 0, 255).astype(np.uint8), PARCHMENT.format(what=what), codex.Throttle(1))
        if out is None:
            return None
        got, shift, cc = sheet.align(sent, cv2.imread(str(out))[..., ::-1].astype(np.float32), 12)
        print(f"menu column {name}: shift {shift / z:.2f} cc {cc:.3f}", flush=True)
        if shift / z > 1 or cc < 0.6:
            return None
        got = cv2.resize(got[y:y + part.shape[0], x:x + part.shape[1]], (clean.shape[1], h), interpolation=cv2.INTER_LANCZOS4)
        w = blend(np.arange(h) / S, 5, 9)[:, None, None].astype(np.float32) if y0 else 1.0      # the second window starts above the title field
        clean[y0 * S:y1 * S] = clean[y0 * S:y1 * S] * (1 - w) + got * w

    # brightness and colour of the places that never had pizza behind them, one correction per kind of field
    for y0, y1 in ((0, 217), (217, 250), (250, 560), (560, 600)):
        k = slice(y0 * S, y1 * S), slice(130 * S, 200 * S)
        clean[k[0]] += np.median(menu[:, SPLIT * S:][k], axis=(0, 1)) - np.median(clean[k], axis=(0, 1))
    clean = np.clip(clean, 0, 255)
    for rows in (slice(0, 217 * S), slice(222 * S, 246 * S), slice(562 * S, H * S)):       # the request's grey border shines into the edge
        clean[rows, :6], clean[rows, -6:] = clean[rows, 6:7], clean[rows, -7:-6]
    # the frames are opaque: keep the present ones, which also continue in the overlay
    field = cv2.GaussianBlur(clean, (0, 0), 30)
    gold = (np.abs(clean - field).max(axis=2) > 42).astype(np.uint8)
    gold[:216 * S] = 0
    gold[562 * S:] = 0
    gold = cv2.morphologyEx(gold, cv2.MORPH_OPEN, np.ones((3, 3), np.uint8))
    n, label, stats, _ = cv2.connectedComponentsWithStats(gold)
    gold = np.isin(label, [i for i in range(1, n) if max(stats[i, 2], stats[i, 3]) > 90 * S]).astype(np.uint8)
    gold = cv2.dilate(gold, np.ones((5, 5), np.uint8))
    y0, y1 = 212 * S, 256 * S
    title = notch(y0, y1, (W - BOX) * S)
    near = (title > 0.5) & (ndimage.distance_transform_edt(np.pad(title > 0.5, ((0, 0), (0, 60)), mode="edge"))[:, :-60] <= RIM)
    gold[y0:y1] |= near[:, (SPLIT - BOX) * S:].astype(np.uint8)
    gold[1004:559 * S, :22] = 1
    w = cv2.GaussianBlur(gold.astype(np.float32), (0, 0), 1.5)[..., None]
    return clean * (1 - w) + menu[:, SPLIT * S:] * w


def overlay(table, clean):
    """RGBA of what the column has left of SPLIT: solid shapes with their own colours, shadows as black with coverage."""
    x0, x1 = BOX * S, SPLIT * S
    a = finished(MENU)[:, x0:x1, :3]
    b = table[:, x0 - LEFT * S:x1 - LEFT * S]
    r = (a * b).sum(axis=2) / (b * b).sum(axis=2)
    off = np.abs(a - r[..., None] * b).max(axis=2)
    lum = cv2.GaussianBlur(r, (0, 0), 1.5)
    dark = (lum < 0.88) & (off < 20)                                       # looks like shadow on the table
    ring = cv2.morphologyEx(((lum < 0.72) | (off > 34)).astype(np.uint8), cv2.MORPH_CLOSE, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (9, 9)))
    whole = ndimage.binary_fill_holes(np.pad(ring, ((0, 0), (0, 1)))[:, :-1])
    n, label, stats, _ = cv2.connectedComponentsWithStats(whole.astype(np.uint8))
    yy, xx = np.mgrid[0:H * S, 0:x1 - x0]
    icons = (yy < 217 * S) | (yy < 227 * S) & (xx < 46 * S)                # the title field starts at the lower right
    whole = np.isin(label, [i for i in range(1, n) if stats[i, 4] > 4000]) & icons
    outer = ndimage.binary_propagation(~whole, mask=~whole | dark)
    solid = ndimage.binary_opening(ndimage.binary_fill_holes(whole & ~outer), iterations=5)
    n, label, stats, middle = cv2.connectedComponentsWithStats(solid.astype(np.uint8))
    five = sorted((i for i in range(1, n) if stats[i, 4] > 9000), key=lambda i: middle[i][1])
    if len(five) != 5:
        raise RuntimeError(f"found {len(five)} ingredient icons instead of 5")
    solid = np.isin(label, five[:2]).astype(np.uint8)
    for i in five[2:]:                                                     # egg, cheese and sausage have no dents
        points = cv2.findContours((label == i).astype(np.uint8), cv2.RETR_EXTERNAL, cv2.CHAIN_APPROX_NONE)[0]
        cv2.fillConvexPoly(solid, cv2.convexHull(max(points, key=len)), 1)
    solid = solid > 0
    alpha = cv2.GaussianBlur(cv2.erode(solid.astype(np.uint8), np.ones((3, 3), np.uint8)).astype(np.float32), (0, 0), 1.0)
    far = ndimage.distance_transform_edt(~solid) / S
    shade = np.clip(1 - r, 0, 1)
    shade = np.where(far < 1.5, shade, cv2.GaussianBlur(shade, (0, 0), 5))
    shade = np.clip((shade - 0.03) / 0.97, 0, 1) * (1 - blend(far, 7, 11))
    shade[~icons] = 0

    # the notch of the title field: a frame with cut corners, its field filled from the clean column
    y0, y1 = 212 * S, 256 * S
    edge = notch(y0, y1, x1 - x0)
    hull = (edge > 0.98).astype(np.uint8)
    inner = ndimage.distance_transform_edt(np.pad(hull, ((0, 0), (0, 60)), mode="edge"))[:, :-60] > RIM
    w = cv2.GaussianBlur(inner.astype(np.float32), (0, 0), 2)[..., None]
    mirror = clean[y0:y1, :x1 - x0][:, ::-1]
    colour = a.copy()
    colour[y0:y1] = colour[y0:y1] * (1 - w) + mirror * w

    total = alpha + (1 - alpha) * shade
    rgb = colour * (alpha / np.maximum(total, 1e-4))[..., None]
    rgb[y0:y1] = np.where(hull[..., None] > 0, colour[y0:y1], rgb[y0:y1])
    i = ndimage.distance_transform_edt(hull == 0, return_distances=False, return_indices=True)
    rgb[y0:y1] = np.where((edge > 0)[..., None], colour[y0:y1][i[0], i[1]], rgb[y0:y1])
    total[y0:y1] = np.maximum(total[y0:y1], edge)
    return np.dstack([np.clip(rgb, 0, 255), total * 255])


def cuts():
    """Scene pieces: (x, width) in screen pixels, at most 4096 wide at 4x, overlapping by two pixels."""
    out, x = [], LEFT
    while x < RIGHT - 2:
        w = min(1000, RIGHT - x)
        out.append((x, w))
        x += w - 2
    return out


def save(path, rgb):
    path.parent.mkdir(parents=True, exist_ok=True)
    rgb = np.clip(rgb + 0.5, 0, 255).astype(np.uint8)
    cv2.imwrite(str(path), rgb[..., [2, 1, 0, 3]] if rgb.shape[2] == 4 else rgb[..., ::-1], [cv2.IMWRITE_PNG_COMPRESSION, 6])


def build():
    names = assets.by_name()
    table = scene()
    clean = None if table is None else column()
    if clean is None:
        return False
    for n, (x, w) in enumerate(cuts()):
        save(OUT / f"pe_startscreen.scene.{n}.png", table[:, (x - LEFT) * S:(x - LEFT + w) * S])
    save(OUT / "pe_startscreen.overlay.png", overlay(table, clean))
    for name in (MENU, SUB):
        a = finished(name)
        a[:, SPLIT * S:, :3] = clean
        a[:, :SPLIT * S, :3] = np.clip(table[:, -LEFT * S:(SPLIT - LEFT) * S] + 0.5, 0, 255).astype(np.uint8)       # icons and notch are in the overlay
        save(OUT / f"{names[name].hash}.png", a)
    return True


def entry():
    """[(source file, path in the pack)] and the value of the index key "menus"; None until everything exists."""
    names = assets.by_name()
    first, sub = names[MENU].hash, names[SUB].hash
    link = [(OUT / f"pe_startscreen.scene.{n}.png", f"wide/pe_startscreen.scene.{n}.png") for n in range(len(cuts()))]
    value = {"split": SPLIT, "live": True, "scene": [{"file": f, "rect": [x, 0, w, H]} for (_, f), (x, w) in zip(link, cuts())],
             "overlay": [{"file": "wide/pe_startscreen.overlay.png", "rect": [BOX, 0, SPLIT - BOX, H]}],
             "replace": {h: f"images/menu/{h}.png" for h in (first, sub)}}
    link += [(OUT / "pe_startscreen.overlay.png", "wide/pe_startscreen.overlay.png")] + [(OUT / f"{h}.png", f"images/menu/{h}.png") for h in (first, sub)]
    return (link, {first: value}) if all(f.exists() for f, _ in link) else None


def compose(root, value, width, sub=False):
    """What the program shows in a window `width` x 600 screen pixels, at 4x, from the files of a pack."""
    get = lambda f: cv2.imread(str(root / f), cv2.IMREAD_UNCHANGED).astype(np.float32)
    c = np.full((H * S, width * S, 3), (255, 0, 255), np.float32)

    def put(a, x):
        l, r = max(0, x), min(width * S, x + a.shape[1])
        if l >= r:
            return
        a = a[:, l - x:r - x]
        k = a[..., 3:] / 255 if a.shape[2] == 4 else 1.0
        c[:, l:r] = c[:, l:r] * (1 - k) + a[..., :3] * k
    for e in value["scene"]:
        put(get(e["file"]), (e["rect"][0] + (width - W) // 2) * S)
    column = list(value["replace"].values())
    for f in column[:2 if sub else 1]:
        put(get(f)[:, SPLIT * S:], (width - W + SPLIT) * S)
    for e in value["overlay"]:
        put(get(e["file"]), (e["rect"][0] + width - W) * S)
    return c


def check(root, value):
    """Numbers for the joins, and the sheet review/menu-right.png."""
    names = assets.by_name()
    menu = finished(MENU)[..., :3][..., ::-1]
    get = lambda f: cv2.imread(str(root / f), cv2.IMREAD_UNCHANGED).astype(np.float32)
    parts = [get(e["file"])[..., :3] for e in value["scene"]]
    for e, p in zip(value["scene"], parts):
        assert p.shape[:2] == (H * S, e["rect"][2] * S) and p.shape[1] <= 4096, e
    print("scene overlaps, greatest difference:", [float(np.abs(p[:, -2 * S:] - q[:, :2 * S]).max()) for p, q in zip(parts, parts[1:])])
    table = np.hstack([parts[0]] + [p[:, 2 * S:] for p in parts[1:]])
    d = np.abs(table[:, -LEFT * S:(-LEFT + JOIN[0]) * S] - menu[:, :JOIN[0] * S])
    print(f"scene against the menu, x 0..{JOIN[0]}: mean {d.mean():.3f}, greatest {d.max():.0f}")

    def step(x):
        """Mean and worst change of tone across a vertical line, compared with lines eight pixels beside it."""
        at = (x - LEFT) * S
        band = lambda p: cv2.GaussianBlur(table[:, p - 12:p + 12], (0, 0), 2).mean(axis=2)
        jump = lambda p: np.abs(cv2.GaussianBlur(band(p + 14)[:, 6:18].mean(axis=1), (1, 41), 0) - cv2.GaussianBlur(band(p - 14)[:, 6:18].mean(axis=1), (1, 41), 0))
        return jump(at), np.maximum(jump(at - 64), jump(at + 64))
    for x, what in ((-667, "table"), (0, "picture's left edge"), (JOIN[0], "join"), (JOIN[1], "join"), (800, "picture's right edge")):
        here, near = step(x)
        print(f"seam x {x:5} ({what}): tone step mean {here.mean():.2f}, worst {here.max():.1f}; beside it {near.mean():.2f}, {near.max():.1f}")
    over, col = get(value["overlay"][0]["file"]), get(value["replace"][names[MENU].hash])
    k = over[..., 3] / 255
    frame = k[:, -1] > 0.98
    print(f"overlay to column at x {SPLIT}: {int(frame.sum())} rows, mean step {np.abs(over[frame, -1, :3] - col[frame, SPLIT * S, :3]).mean():.1f}")
    back = over[..., :3] * k[..., None] + table[:, (BOX - LEFT) * S:(SPLIT - LEFT) * S] * (1 - k[..., None])
    m = np.abs(cv2.GaussianBlur(back, (0, 0), 2) - cv2.GaussianBlur(menu[:, BOX * S:SPLIT * S], (0, 0), 2))[:, :50 * S][:215 * S]
    print(f"overlay on the scene against the present menu: mean {m.mean():.2f}")
    a, l = (names[n].rgba()[..., :3].astype(np.float32) for n in (MENU, LOADING))
    fine = lambda x: cv2.GaussianBlur(x, (0, 0), 2) - cv2.GaussianBlur(x, (0, 0), 20)
    ghost = lambda x: float(np.corrcoef(fine(x)[260:550, 610:785].ravel(), fine(l)[260:550, 610:785].ravel())[0, 1])
    print(f"pizza left in the panel, correlation: before {ghost(a):.2f}, now {ghost(upscale.shrink(col[..., 2::-1])):.2f}")
    rows = []
    for w in (960, 1066, 1422, 2132):
        c = cv2.resize(compose(root, value, w), (w * 2, H * 2), interpolation=cv2.INTER_AREA)
        rows.append(np.pad(c, ((0, 12), (0, (2132 - w) * 2), (0, 0)), constant_values=60))
    cv2.imwrite(str(ART / "review/menu-right.png"), np.vstack(rows).astype(np.uint8))
