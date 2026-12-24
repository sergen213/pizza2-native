"""Pages other than the main menu for windows wider than 4:3: pictures without interface that reach over the whole window
(pizza editor, statistics, ten cities), the information column of the start pages without the picture that shines through
it, and the pictures drawn over these pages, matched to them.

Where the game covers a scene with its sidebar, brick arch and status bar, the scene is painted new from the last columns
that show no trace of them."""
import json
from concurrent.futures import ThreadPoolExecutor

import cv2
import numpy as np
from scipy import ndimage

from . import assets, codex, generate, menu, sheet, upscale, wide
from .assets import ART
from .menu import blend

OUT = ART / "pages"
W, H, S = 800, 600, 4
LEFT, RIGHT, PIECE = -728, 1324, 684
SPAN, SEND = 1060, (1696, 960)            # one request: screen pixels across, its size
SPLIT = 596
CITIES = ("ber", "lon", "mad", "mos", "par", "rio", "rom", "syd", "tok", "yor")
SCENES = ("bg002", "bg003", *(f"op_back.{c}" for c in CITIES))

ROOM = 551                                 # rows of the game's own scenes above the status bar
# Attempts turned down by eye: the next attempt number to use for a request.
SKIP = {"op_back.lon.right": 2}
# Places at the left picture edge that are painted again: the bevel round the table and the desk, and a path that ran into a lawn.
# (x0, y0, x1, y1) on the 800x600 screen
AGAIN = {"bg002": [(-16, 0, 6, 465)], "bg003": [(-16, 0, 6, H)], "op_back.mad": [(-170, 390, -28, H), (-170, 505, 0, H)]}
NOTE = {"op_back.mad.left": " In the middle gap the light paved path of the park that comes from the upper left bends and joins the light paved path at the bottom right of the gap; lawn, yellow flowers and one or two leafy trees beside it. It does not touch the lawn on the right above that place.",
        "op_back.yor.left": " The small patches of light stone pavement below the red-brick house at the bottom belong to one wide, empty, light paved forecourt: it fills the whole bottom area under and in front of that house and continues to the left as a pavement up to the street. No building and no roof stands there or touches these patches."}
# Where the start page of a city shows the ground below the computer page beside its neon sign.
BESIDE = {"op_back.mad": [(0, 552, 5, H), (28, 562, 78, H)], "op_back.yor": [(0, 552, 5, H), (28, 562, 95, H)]}

PROMPT = """The attached picture is part of a full-screen background from a late-1990s management game. The flat grey areas are empty: {where}. Outpaint it: paint the grey areas so that the scene simply continues there, as if the camera had always seen more.
The existing part shows {what}.
In the empty area: {beyond}
Rules:
- The existing part is locked: same pixels, same position, same size, no zoom, no crop, no reframing. Do not change it.
- Fill the grey areas completely up to the picture's borders with real, continuous scenery in the same perspective, scale, light direction, palette, haze, sharpness and painting style. No grey, blurred, mirrored, repeated or stretched filler, no vignette, no frame.
- Every line, edge, surface and shadow that crosses the border of a grey area continues exactly at its position and angle. No visible seam, no change of brightness.
- No text, letters, logos, people, buttons, paper panels, sidebars or bars.{extra}"""
RIGHT_SIDE = "a large area on the right and a strip along the bottom"
LEFT_SIDE = "a narrow strip at the left border and an area at the bottom right"
CITY = {
    "what": "a rendered isometric aerial view of a sunlit city with houses, streets and trees",
    "beyond": "more of the same city: streets running on in the same two diagonal directions, houses of the same style and size, pavements, trees and water where it already touches the border. The same slight haze towards the top. Landmarks and monuments of the existing part stay single: finish them if they are cut, but never add a second one.",
}
TEXT = {
    "bg002": {
        "what": "raw pizza dough in a black iron pan on a dark brown wooden table seen from straight above, and a round black bowl at the upper right",
        "beyond": "the bowl's shadow ends softly and the dark brown wooden table continues with the same vertical planks and fine grain, a little flour here and there and at most three small loose ingredients (a mushroom, some peppercorns, a basil sprig) far from the existing part. No second pan, no second bowl.",
    },
    "bg003": {
        "what": "a crumpled sheet of paper lying on a very dark brown wooden desk, an ink bottle and a pen at the top",
        "beyond": "the sheets of paper end where they end now, with their narrow soft shadow, and the very dark brown wooden desk continues, calm and empty, with the same subtle horizontal grain and the same darkness to the border. No second sheet, no objects.",
    },
}


def load(name):
    """The finished picture at 4x, RGB float."""
    img = assets.by_name()[name]
    p = generate.result(img.hash)
    return upscale.read(p if p.exists() else upscale.cached(img.hash)).astype(np.float32)


def source(name):
    return f"sprites/{name}.spr" if name.startswith("op_back") else f"pictures/{name}.tga"


def city_page(name):
    return f"pictures/pe_missionsbriefing_{name.split('.')[1]}.tga"


def shade(name):
    """What the status bar's shadow leaves of the last rows of a scene: one factor per row."""
    rows = np.ones(ROOM, np.float32)
    if name == "bg002":
        a = assets.by_name()["pictures/bg002.tga"].rgba()[:ROOM, :580, :3].astype(np.float32).mean(axis=(1, 2))
        rows[ROOM - 5:] = np.minimum(a[ROOM - 5:] / a[ROOM - 14:ROOM - 6].mean(), 1)
    elif name == "bg003":
        return shade("bg002")
    return rows


def visible(name):
    """The part of a scene that the game shows without a trace of the interface: colours at 4x and where they hold, both
    800 x 600 screen pixels large."""
    names = assets.by_name()
    arch = names["sprites/op_back.ber.spr"].rgba()[..., 3] > 127
    far = ndimage.distance_transform_edt(np.pad(arch, ((0, 0), (0, 4))))[:, :-4]      # distance from the arch and from column 596
    rgb = load(source(name))[..., :3]
    out = np.zeros((H * S, W * S, 3), np.float32)
    known = np.zeros((H, W), bool)
    if name.startswith("bg"):
        out[:rgb.shape[0]] = rgb
        if name == "bg002":                # a bright line along the upper and the left edge
            out[:7] = out[7]
            out[:, :5] = out[:, 5:6]
        out[:ROOM * S] /= np.repeat(shade(name), S)[:, None, None]
        known[:ROOM, :SPLIT] = far > np.where(np.arange(ROOM) < 213, 6, 9)[:, None]
        return out, np.repeat(np.repeat(known, S, 0), S, 1)
    # the start page of the same city shows what the arch hides, the computer page what the neon sign and the text field hide
    page = load(city_page(name))[..., :3]
    page[-S:] = page[-2 * S:-S]
    free = np.zeros((H, W), bool)
    free[:, 578:593] = True
    free[:36, 584:] = False
    free[:480, :578] = True
    for x0, y0, x1, y1 in BESIDE.get(name, ()):
        free[y0:y1, x0:x1] = True
    own = np.zeros((H, W), bool)
    own[:ROOM - 2, :SPLIT] = far[:ROOM - 2] > 3
    big = lambda m: cv2.resize(m.astype(np.uint8), None, fx=S, fy=S, interpolation=cv2.INTER_NEAREST) > 0
    w = np.clip(ndimage.distance_transform_edt(big(own)) / (6 * S), 0, 1).astype(np.float32)[..., None]
    w[~big(free)] = 1
    out[:rgb.shape[0], :rgb.shape[1]] = rgb
    out = out * w + page * (1 - w)
    return out, big(own | free)


def settle(sent, got, blank):
    """The model bends the known part by a pixel here and there. Follow it: the displacement measured in the known part
    runs out over 60 screen pixels of the new part, so that lines meet at the border."""
    a = np.where(blank[..., None], got, sent)
    grey = [np.clip(sheet.grey(x), 0, 255).astype(np.uint8) for x in (a, got)]
    flow = cv2.DISOpticalFlow_create(cv2.DISOPTICAL_FLOW_PRESET_MEDIUM).calc(*grey, None)
    inner = ~cv2.dilate(blank.astype(np.uint8), np.ones((9, 9), np.uint8)).astype(bool)
    detail = cv2.GaussianBlur(cv2.morphologyEx(grey[0], cv2.MORPH_GRADIENT, np.ones((3, 3), np.uint8)).astype(np.float32), (0, 0), 4)
    trust = (inner & (np.abs(flow).max(axis=2) < 6)) * np.minimum(detail / 20, 1).astype(np.float32)
    n = cv2.GaussianBlur(trust, (0, 0), 14)[..., None]
    flow = cv2.GaussianBlur(flow * trust[..., None], (0, 0), 14) / (n + 0.02)
    far, idx = ndimage.distance_transform_edt(~inner, return_indices=True)
    f = sent.shape[1] / SPAN
    flow = cv2.GaussianBlur(flow[idx[0], idx[1]], (0, 0), 5) * np.exp(-(far / (60 * f)) ** 1.5)[..., None].astype(np.float32)
    near = inner & (cv2.GaussianBlur(blank.astype(np.float32), (0, 0), 20) > 0.05) & (trust > 0.3)
    print(f"  bent at the border by {np.median(np.hypot(*flow[near].T)) / f:.2f}, worst {np.percentile(np.hypot(*flow[near].T), 99) / f:.2f} screen pixels", flush=True)
    yy, xx = np.mgrid[:sent.shape[0], :sent.shape[1]].astype(np.float32)
    return cv2.remap(got, xx + flow[..., 0], yy + flow[..., 1], cv2.INTER_CUBIC, borderMode=cv2.BORDER_REPLICATE)


def request(name, side, full, known, throttle):
    """One side of a scene painted: the window's known part from `full`, the rest generated and healed into it."""
    x0 = LEFT if side == "left" else RIGHT - SPAN
    cut = slice((x0 - LEFT) * S, (x0 - LEFT + SPAN) * S)
    real, blank = full[:, cut].copy(), ~known[:, cut]
    real[blank] = 128
    small = cv2.resize(blank.astype(np.uint8), SEND, interpolation=cv2.INTER_NEAREST).astype(bool)
    sent = cv2.resize(real, SEND, interpolation=cv2.INTER_AREA)
    sent[small] = 128
    t = TEXT.get(name, CITY)
    where = RIGHT_SIDE if side == "right" else LEFT_SIDE
    if side == "left" and name in AGAIN:
        where = "a narrow strip at the left border, a gap in the middle and an area at the bottom right"
    if side == "left" and blank[100 * S, -LEFT * S - 2]:
        where = "the large area on the left and an area at the bottom right"
    prompt = PROMPT.replace("{where}", where).replace("{what}", t["what"]).replace("{beyond}", (t["beyond"] if side == "right" else beyond_left(name)) + NOTE.get(f"{name}.{side}", ""))
    got = menu.outpaint(f"page-{name}-{side}", prompt, sent, small, span=SPAN, first=SKIP.get(f"{name}.{side}", 0), throttle=throttle)
    if got is None:
        return False
    got = settle(sent, got, small)
    big = cv2.resize(got, (SPAN * S, H * S), interpolation=cv2.INTER_LANCZOS4)
    full[:, cut] = menu.heal(big, real, blank, (25 if name == "bg003" else 60) * S)
    known[:, cut] = True
    return True


def beyond_left(name):
    if name == "bg002":
        return "the dark brown wooden table continues with the same vertical planks and fine grain, empty."
    if name == "bg003":
        return "the very dark brown wooden desk continues, calm and empty, with the same subtle grain and the same darkness."
    return CITY["beyond"]


def scene(name, throttle):
    """RGB float at 4x, x from LEFT to RIGHT, y 0 to 600; None when a request failed."""
    full = np.zeros((H * S, (RIGHT - LEFT) * S, 3), np.float32)
    known = np.zeros(full.shape[:2], bool)
    at = lambda x: round((x - LEFT) * S)
    full[:, at(0):at(W)], known[:, at(0):at(W)] = visible(name)
    img = assets.by_name()[source(name) if name.startswith("bg") else city_page(name)]
    if wide.path(img, "left").exists():
        old = cv2.imread(str(wide.path(img, "left")))[..., ::-1].astype(np.float32)
        full[:, at(-wide.SIDE):at(0)] = old[:, :wide.SIDE * S]
        known[:, at(-wide.SIDE):at(0)] = True
    for x0, y0, x1, y1 in AGAIN.get(name, ()):
        known[y0 * S:y1 * S, at(x0):at(x1)] = False
    for side in ("right", "left"):
        if not request(name, side, full, known, throttle):
            return None
    if name.startswith("bg"):
        full[:ROOM * S] *= np.repeat(shade(name), S)[:, None, None]
    return np.clip(full, 0, 255)


def rows_of(name):
    return ROOM if name.startswith("bg") else H


def cuts():
    return [(x, PIECE) for x in range(LEFT, RIGHT, PIECE)]


BAYER = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]], np.float32) / 16 + 1 / 32


def dither(rgb, x0=0):
    """RGB float to values that RGB565 holds exactly, with an ordered 4x4 pattern that continues from piece to piece."""
    h, w = rgb.shape[:2]
    t = np.tile(BAYER, (h // 4 + 1, w // 4 + 2))[:h, x0 % 4:x0 % 4 + w]
    out = np.empty((h, w, 3), np.uint8)
    for c, top in enumerate((31, 63, 31)):
        q = np.minimum(np.floor(rgb[..., c] * top / 255 + t), top)
        out[..., c] = np.rint(q * 255 / top)
    return out


def files(name):
    return [(OUT / f"{name}.{n}.png", OUT / f"{name}.{n}.1x.png") for n in range(len(cuts()))]


def build_scene(name, throttle, again=False):
    if not again and all(f.exists() for pair in files(name) for f in pair):
        return True
    full = scene(name, throttle)
    if full is None:
        print(f"{name}: no usable result", flush=True)
        return False
    rows = rows_of(name)
    for (big, small), (x, w) in zip(files(name), cuts()):
        part = np.clip(full[:rows * S, (x - LEFT) * S:(x - LEFT + w) * S] + 0.5, 0, 255).astype(np.uint8)
        menu.save(big, part.astype(np.float32))
        menu.save(small, dither(cv2.resize(part.astype(np.float32), (w, rows), interpolation=cv2.INTER_AREA), x - LEFT).astype(np.float32))
    print(f"{name}: scene written", flush=True)
    return True


def build(only=None, workers=6, again=False):
    OUT.mkdir(parents=True, exist_ok=True)
    throttle = codex.Throttle(workers)
    todo = [n for n in SCENES if not only or only in n]
    with ThreadPoolExecutor(workers) as pool:
        good = all(list(pool.map(lambda n: build_scene(n, throttle, again), todo)))
    if files("bg003")[-1][1].exists():
        build_papers()
    return build_pages(throttle) and good


# ---- start pages: a live panel in the middle, a column at the right edge --------------------------------------------------
LOADING = menu.LOADING
BOX = menu.BOX
WRITING = (220, 510, 576, 592)            # white field at the bottom
# Kind of column, and what the page itself puts over the scene left of the column: x0, y0, x1, y1 on the screen.
START = {
    "pe_charakterauswahl": ("tall", [(3, 0, 578, 408), WRITING]),
    "pe_freies_spiel": ("tall", [(3, 0, 578, 502), WRITING]),
    "pe_missionsbriefing": ("tall", [WRITING]),
    "pe_endergebnis_punkte": ("short", [(3, 0, 578, 506), WRITING]),
    "pe_endergebnis_grafik": ("short", [(3, 0, 578, 506), WRITING]),
    **{f"pe_missionsbriefing_{c}": ("city", [(-20, 484, 578, H + 20)]) for c in CITIES},
}
OVER = {"pe_freies_spiel": ["sprites/pe_sub_freies_spiel.spr"]}       # drawn by the game over the page
# Rows of the fields between the frames, frames and their inner shadows as x0, y0, x1, y1, and how far the title fields
# lie above the main menu's, in 4x pixels.
FIELDS = {"tall": [(6, 27), (36, 497), (512, 546), (554, 587)], "short": [(6, 27), (39, 73), (82, 115), (127, 147), (156, 497), (512, 546), (554, 587)]}
FIELDS["city"] = FIELDS["tall"]
TITLE = [(596, 0, 800, 5.5), (596, 27, 800, 34), (795, 0, 800, 34)]
PANEL = [(596, 32, 601.5, 504), (794.5, 32, 800, 504), (596, 499, 800, 504)]
FRAMES = {"tall": TITLE + PANEL, "short": [*TITLE[:1], (596, 27, 800, 32), TITLE[2], *[(a, b + 120, c, d + 120) for a, b, c, d in TITLE], *[(a, max(b, 150), c, d) for a, b, c, d in PANEL]]}
FRAMES["city"] = FRAMES["tall"]
RAISED = {"tall": [871], "city": [871], "short": [871, 392]}
WINDOWS = [("top", 0, 320), ("bottom", 280, 600)]

CLEAN = """This is a cleanup, not a redesign. The attached picture shows a pale parchment interface column of a late-1990s game on a flat grey background: {what}. A background picture shines through the parchment very faintly: blurred lighter and darker or coloured shapes.
Remove these faint shapes completely, so that only clean, even, cream-coloured parchment remains there, with the same soft marbling, fine stains and brown specks as in the clean places of the same picture.
Rules:
- Same canvas and framing to the pixel. All frames, gold borders, horizontal separator lines, shadows and edges stay exactly where and how they are, straight and continuous.
- Same average brightness and colour as now. No new patterns, objects, text, icons, lines, borders or vignettes. Keep the existing brown stains and specks.
- The flat background stays exactly uniform medium grey."""
WHAT = {
    "city": ("an empty title field in a gold frame and the upper part of a large empty panel in a thin gold frame", "the lower part of a large empty panel in a thin gold frame, and below it two empty rows separated by a thin line"),
    "short": ("an empty title field in a gold frame, two empty rows, a second title field in a gold frame, and the upper part of a large empty panel in a thin gold frame", "the lower part of a large empty panel in a thin gold frame, and below it two empty rows separated by a thin line"),
}


def big(name):
    return load(f"pictures/{name}.tga")[..., :3]


def model(kind):
    """The column with as little as possible of what shines through it: the mean of the ten cities, or the pages with the
    pizza without the loading picture's share."""
    if kind == "city":
        return np.mean([big(f"pe_missionsbriefing_{c}")[:, SPLIT * S - 240:] for c in CITIES], axis=0)
    a = np.mean([big(n)[:, SPLIT * S - 240:] for n in ("pe_endergebnis_punkte", "pe_endergebnis_grafik")], axis=0)
    through = cv2.GaussianBlur(cv2.resize(assets.by_name()[LOADING].rgba()[..., :3].astype(np.float32), (W * S, H * S), interpolation=cv2.INTER_CUBIC), (0, 0), 2.5)[:, SPLIT * S - 240:]
    fine = lambda x: cv2.GaussianBlur(x, (0, 0), 6) - cv2.GaussianBlur(x, (0, 0), 120)
    fa, fl = fine(a), fine(through)
    for y0, y1 in FIELDS[kind]:
        k = slice((y0 + 2) * S, (y1 - 2) * S), slice(240 + 10 * S, -12 * S)
        share = np.clip((fa[k] * fl[k]).sum((0, 1)) / (fl[k] ** 2).sum((0, 1)), 0.02, 0.25)
        rows = slice(y0 * S, y1 * S)
        a[rows, 240:] -= share * (through[rows, 240:] - through[rows, 240:].mean((0, 1)))
    return np.clip(a, 0, 255)


def bands(kind, target, clean):
    """Tone of `target` for every row of the column, from the part right of the pizza."""
    x = slice(135 * S, 192 * S)
    d = np.median(target[:, x], axis=1) - np.median(clean[:, x], axis=1)
    out = cv2.GaussianBlur(d.astype(np.float32)[:, None], (0, 0), 1.5)[:, 0]
    for y0, y1 in FIELDS[kind]:
        out[y0 * S:y1 * S] = np.median(d[y0 * S:y1 * S], axis=0)
    return cv2.GaussianBlur(out[:, None], (1, 5), 0).reshape(-1, 1, 3)


def columns(throttle):
    """{kind: RGB at 4x, x from SPLIT - 60 to 800}: the parchment without what shines through, frames from the pages."""
    out = {}
    for kind in ("city", "short"):
        a = model(kind)
        clean = np.zeros((H * S, (W - SPLIT) * S, 3), np.float32)
        for (name, y0, y1), what in zip(WINDOWS, WHAT[kind]):
            z, h = 3.6, (y1 - y0) * S
            part = cv2.resize(a[y0 * S:y1 * S, 240:], (round((W - SPLIT) * z), round((y1 - y0) * z)), interpolation=cv2.INTER_AREA)
            x, y = (sheet.SIDE - part.shape[1]) // 2, (sheet.SIDE - part.shape[0]) // 2
            sent = np.full((sheet.SIDE, sheet.SIDE, 3), sheet.MATTE, np.float32)
            sent[y:y + part.shape[0], x:x + part.shape[1]] = part
            path = codex.run(f"page-column-{kind}-{name}", np.clip(sent[..., ::-1] + 0.5, 0, 255).astype(np.uint8), CLEAN.format(what=what), throttle)
            if path is None:
                return None
            got, shift, cc = sheet.align(sent, cv2.imread(str(path))[..., ::-1].astype(np.float32), 12)
            print(f"column {kind} {name}: shift {shift / z:.2f} cc {cc:.3f}", flush=True)
            if shift / z > 1 or cc < 0.6:
                return None
            got = cv2.resize(got[y:y + part.shape[0], x:x + part.shape[1]], (clean.shape[1], h), interpolation=cv2.INTER_LANCZOS4)
            w = blend(np.arange(h) / S, 8, 32)[:, None, None].astype(np.float32) if y0 else 1.0
            clean[y0 * S:y1 * S] = clean[y0 * S:y1 * S] * (1 - w) + got * w
        clean[:, :6], clean[:, -6:] = clean[:, 6:7], clean[:, -7:-6]        # the request's grey border shines into the edge
        clean[:6], clean[-6:] = clean[6:7], clean[-7:-6]
        out[kind] = finish(kind, a, clean)
        if kind == "city":
            page = big("pe_charakterauswahl")[:, SPLIT * S - 240:]
            out["tall"] = finish("tall", page, clean)
    return out


def finish(kind, page, clean):
    y = np.arange(H * S) / S
    for y0, y1 in ((504, 510), (547, 552), (589, H + 2)):          # between and below the last rows lies the background itself
        w = (blend(y, y0 - 0.5, y0 + 0.5) - blend(y, y1 - 0.5, y1 + 0.5))[:, None, None].astype(np.float32)
        clean = clean * (1 - w) + clean.mean(axis=1, keepdims=True) * w
    clean = np.clip(clean + bands(kind, page[:, 240:], clean), 0, 255)
    frame = np.zeros(clean.shape[:2], np.float32)
    for x0, y0, x1, y1 in FRAMES[kind]:
        frame[round(y0 * S):round(y1 * S), round((x0 - SPLIT) * S):round((x1 - SPLIT) * S)] = 1
    for up in RAISED[kind]:                # the cut corners reach a little into the column
        top = 848 - up - 4
        hull = np.pad(menu.notch(844, 1024, 240 + frame.shape[1]) > 0.5, ((1, 1), (0, 0)))
        rim = hull & (ndimage.distance_transform_edt(hull) <= menu.RIM)
        rows = slice(max(0, top), top + 180)
        part = frame[rows, :12 * S]
        part[rim[1:-1][rows.start - top:, 240:240 + 12 * S]] = 1
    w = cv2.GaussianBlur(frame, (0, 0), 1.5)[..., None]
    column = clean * (1 - w) + page[:, 240:] * w
    side = slice((154 if kind == "short" else 34) * S, 504 * S)
    column[side, :3] = column[side, 3:4]   # the frame begins three quarters of a pixel right of SPLIT
    return np.hstack([page[:, :240], column])


def notches(kind, strip):
    """RGBA of what the column has left of SPLIT: the cut corners of its title fields."""
    width = 240
    rgb, alpha = strip[:, :width].copy(), np.zeros((H * S, width), np.float32)
    for up in RAISED[kind]:
        y0 = 848 - up
        top = max(0, -y0)
        edge = cv2.erode(menu.notch(848, 1024, width), np.ones((3, 3), np.uint8))[top:]      # no light from the page outside
        y0 += top
        k = slice(y0, y0 + len(edge))
        hull = edge > 0.98
        inner = ndimage.distance_transform_edt(np.pad(hull, ((40, 0), (0, 60)), mode="edge"))[40:, :-60] > menu.RIM
        w = cv2.GaussianBlur(inner.astype(np.float32), (0, 0), 2)[..., None]
        field = strip[k, width:2 * width][:, ::-1]
        part = rgb[k] * (1 - w) + field * w
        i = ndimage.distance_transform_edt(~hull, return_distances=False, return_indices=True)
        rgb[k] = np.where((edge > 0)[..., None], part[i[0], i[1]], 0)
        alpha[k] = np.maximum(alpha[k], edge)
    rgb[alpha == 0] = 0
    return np.dstack([rgb, alpha * 255])


def table():
    """The main menu's scene, columns 0 to SPLIT."""
    parts = [upscale.read(menu.OUT / f"pe_startscreen.scene.{n}.png")[..., :3] for n in range(len(menu.cuts()))]
    out = np.empty((H * S, SPLIT * S, 3), np.float32)
    for (x, w), p in zip(menu.cuts(), parts):
        l, r = max(0, x), min(SPLIT, x + w)
        if l < r:
            out[:, l * S:r * S] = p[:, (l - x) * S:(r - x) * S]
    return out


def panorama(name):
    return np.hstack([upscale.read(b)[..., :3] for b, _ in files(name)]).astype(np.float32)


def page_mask(rects):
    """Weight of the page's own pixels over the scene, 1 inside, running out over four pixels outside."""
    m = np.zeros((H * S, SPLIT * S), np.uint8)
    for x0, y0, x1, y1 in rects:
        m[max(0, y0) * S:max(0, y1) * S, max(0, x0) * S:max(0, x1) * S] = 1
    far = ndimage.distance_transform_edt(m == 0) / S
    return (1 - blend(far, 0, 4))[..., None].astype(np.float32)


def build_pages(throttle, only=None):
    names = assets.by_name()
    cols = columns(throttle)
    if cols is None:
        return False
    for kind, strip in cols.items():
        menu.save(OUT / f"column.{kind}.overlay.png", notches(kind, strip))
    pizza = table()
    for name, (kind, rects) in START.items():
        if kind == "city" and not files(f"op_back.{name[-3:]}")[-1][1].exists():
            continue
        back = pizza if kind != "city" else panorama(f"op_back.{name[-3:]}")[:, -LEFT * S:(SPLIT - LEFT) * S]
        page = load(f"pictures/{name}.tga")
        w = page_mask(rects)
        page[:, :SPLIT * S, :3] = page[:, :SPLIT * S, :3] * w + back * (1 - w)
        page[:, SPLIT * S:, :3] = cols[kind][:, 240:]
        menu.save(OUT / f"{names[f'pictures/{name}.tga'].hash}.png", page)
        for sprite in OVER.get(name, ()):
            a = load(sprite)
            a[..., :3] = page[:a.shape[0], :a.shape[1], :3]
            menu.save(OUT / f"{names[sprite].hash}.png", a)
        print(f"{name}: written", flush=True)
    return True


# ---- papers of the statistics ----------------------------------------------------------------------------------------------
PAPERS = [f"{d}/{n}.spr" for d in ("sprites", "pictures") for n in
          ("statistikbackspriteneutral", "statistikbacksprite", "statistikbilanzback", "statistikfilialbilanz", "sk_personal")]
PAPER = 577                                # the sidebar's part of these sprites begins here


def build_papers():
    """The papers repeat the scene and add ruled lines: the scene itself wherever they are equal, so that they have no border."""
    names = assets.by_name()
    desk = names["pictures/bg003.tga"].rgba()[..., :3].astype(np.float32)
    ground = load("pictures/bg003.tga")[..., :3].copy()
    ground[:ROOM * S, :PAPER * S] = panorama("bg003")[:, -LEFT * S:(PAPER - LEFT) * S]
    for name in PAPERS:
        img = names[name]
        own = img.rgba()
        a = load(name)
        other = np.abs(own[..., :3].astype(np.float32) - desk).max(axis=2) * (own[..., 3] > 0)
        # single pixels differ by dithering, lines form areas
        ink = cv2.GaussianBlur(other, (0, 0), 0.8) > 4.5
        n, label, stats, _ = cv2.connectedComponentsWithStats(ink.astype(np.uint8))
        ink = np.isin(label, [i for i in range(1, n) if stats[i, 4] > 12])
        w = cv2.resize(cv2.dilate(ink.astype(np.float32), np.ones((3, 3), np.uint8)), (W * S, H * S), interpolation=cv2.INTER_LINEAR)
        w = cv2.GaussianBlur(w, (0, 0), 2)[..., None]
        a[..., :3] = a[..., :3] * w + ground * (1 - w)
        # leftovers of the original between paper and sidebar: a black line and a few ticks
        stray = np.zeros(a.shape[:2], bool)
        stray[:, PAPER * S:(SPLIT - 1) * S] = True
        stray[215 * S:253 * S, 583 * S:] = False
        a[stray] = 0
        menu.save(OUT / f"{img.hash}.png", a)
        print(f"{name}: lines on {ink.mean():.1%}", flush=True)


# ---- pack ------------------------------------------------------------------------------------------------------------------
def entries():
    """Everything the pack gets: links [(file, path in the pack)], "scenes", "menus", and the files of "images" {hash: file}."""
    names, link = assets.by_name(), []

    def add(f, rel):
        link.append((f, rel))
        return rel
    scenes_, menus, images = {}, {}, {}
    for name in SCENES:
        if all(f.exists() for pair in files(name) for f in pair):
            scenes_[name] = [{"file": add(b, f"wide/{b.name}"), "base": add(s, f"wide/{s.name}"), "rect": [x, 0, w, rows_of(name)]}
                             for (b, s), (x, w) in zip(files(name), cuts())]
    main = menu.entry()
    pizza = next(iter(main[1].values()))["scene"] if main else None
    for name, (kind, _) in START.items():
        first = names[f"pictures/{name}.tga"].hash
        over = OUT / f"column.{kind}.overlay.png"
        back = [{"file": e["file"], "rect": e["rect"]} for e in scenes_.get(f"op_back.{name[-3:]}", [])] if kind == "city" else pizza
        all_ = [first, *(names[s].hash for s in OVER.get(name, ()))]
        if back and over.exists() and all((OUT / f"{h}.png").exists() for h in all_):
            menus[first] = {"split": SPLIT, "live": True, "scene": back, "overlay": [{"file": add(over, f"wide/{over.name}"), "rect": [BOX, 0, SPLIT - BOX, H]}],
                            "replace": {h: add(OUT / f"{h}.png", f"images/menu/{h}.png") for h in all_}}
    for name in ("pictures/bg002.tga", "pictures/bg003.tga"):
        if name.split("/")[1][:5] in scenes_:
            images[names[name].hash] = generate.result(names[name].hash)
    if "bg003" in scenes_:
        images |= {names[n].hash: f for n in PAPERS if (f := OUT / f"{names[n].hash}.png").exists()}
    return link, scenes_, menus, images


# ---- checks ----------------------------------------------------------------------------------------------------------------
def step(pic, x):
    """Mean change of tone across column x (4x), and the mean beside it at eight places up to 24 screen pixels away."""
    def jump(p):
        l, r = pic[:, max(0, p - 10):max(1, p - 2)].mean(axis=1), pic[:, p + 2:p + 10].mean(axis=1)
        d = cv2.GaussianBlur((l - r).mean(axis=1)[None].astype(np.float32), (0, 0), 6)
        return float(np.abs(d).mean())
    return jump(x), float(np.mean([jump(x + d * S) for d in (-24, -18, -12, -7, 7, 12, 18, 24) if 12 < x + d * S < pic.shape[1] - 12]))


def drift(a, b, mask):
    """Displacement between two pictures of one size inside a mask, in pixels."""
    m = np.eye(2, 3, dtype=np.float32)
    grey = lambda x: sheet.edges(sheet.grey(x.astype(np.float32)))
    cc, m = cv2.findTransformECC(grey(a), grey(b), m, cv2.MOTION_TRANSLATION, (3, 100, 1e-5), mask.astype(np.uint8) * 255, 5)
    return float(np.hypot(m[0, 2], m[1, 2]))


def check(root, index):
    """Checks the scenes, live menus and papers of a pack; returns the bad files."""
    names, bad = assets.by_name(), []
    get = lambda f: upscale.read(root / f)
    for name, parts in index.get("scenes", {}).items():
        rows, x = rows_of(name), LEFT
        whole = []
        for e in parts:
            a, b = (p if p is None else p[..., :3] for p in map(get, (e["file"], e["base"])))
            px, py, w, h = e["rect"]
            if px != x or py != 0 or h != rows or w > 1000 or w % 2 or a is None or b is None or a.shape != (h * S, w * S, 3) or b.shape != (h, w, 3):
                bad.append(e["file"])
                break
            x += w
            exact = all((np.rint(np.rint(b[..., c] / 255.0 * t) * 255 / t) == b[..., c]).all() for c, t in enumerate((31, 63, 31)))
            mean = cv2.resize(a.astype(np.float32), (w, h), interpolation=cv2.INTER_AREA)
            tone = float(np.abs(cv2.GaussianBlur(b.astype(np.float32) - mean, (0, 0), 4)).mean())
            if not exact or tone > 1.0:
                bad.append(e["base"])
            whole.append((a, mean))
        else:
            if x != RIGHT:
                bad.append(name)
            full, small = (np.hstack([p[i] for p in whole]) for i in (0, 1))
            own = names[source(name)].rgba()[:rows, :SPLIT].astype(np.float32)
            seen = visible(name)[1][:min(rows, ROOM) * S:S, 2:SPLIT * S:S]
            seen[:, :8] = False
            here = small[:own.shape[0], -LEFT:SPLIT - LEFT]
            d = np.abs(here - own[..., :3])[:seen.shape[0]][seen[:own.shape[0]]].mean()
            soft = np.abs(cv2.GaussianBlur(here, (0, 0), 3) - cv2.GaussianBlur(own[..., :3], (0, 0), 3))[seen].mean()
            text = ", ".join("{} {:.1f}/{:.1f}".format(at, *step(full[:min(rows, ROOM) * S].astype(np.float32), (at - LEFT) * S)) for at in (-667, 0, 587, 593))
            print(f"{name}: against the original mean {d:.2f}, tone {soft:.2f}, shift {drift(own[..., :3], here, seen):.2f}; step at x / beside it: {text}")
    for first, value in index.get("menus", {}).items():
        if not value.get("live"):
            continue
        name = names_of(first)
        over, page = get(value["overlay"][0]["file"]), get(value["replace"][first])
        for e in value["scene"]:
            a = get(e["file"])
            if a is None or a.shape[:2] != (e["rect"][3] * S, e["rect"][2] * S):
                bad.append(e["file"])
        for h, f in value["replace"].items():
            i, a = assets.images()[h], get(f)
            if a is None or a.shape[:2] != (i.h * S, i.w * S):
                bad.append(f)
        if over.shape[:2] != (H * S, (SPLIT - BOX) * S):
            bad.append(value["overlay"][0]["file"])
        left = place(root, value, first, W + 2 * 200)
        frame = over[:, -1, 3] > 250
        edge = np.abs(over[frame, -1, :3].astype(float) - page[frame, SPLIT * S, :3]).mean()
        text = ", ".join("{} {:.1f}/{:.1f}".format(at, *step(left, (at + 200) * S)) for at in (0, SPLIT))
        print(f"{name}: step at x / beside it: {text}; overlay to column {edge:.1f} on {int(frame.sum())} rows")
    return bad


def names_of(h):
    return assets.images()[h].name.split("/")[-1]


def place(root, value, first, width, column=False):
    """What the program shows of a live menu in a window `width` x 600, RGB at 4x."""
    get = lambda f: upscale.read(root / f).astype(np.float32)
    c = np.full((H * S, width * S, 3), (255, 0, 255), np.float32)
    shift = (width - W) // 2

    def put(a, x, stop=None):
        l, r = max(0, x), min(width * S, x + a.shape[1])
        if l < r:
            a = a[:, l - x:r - x]
            k = a[..., 3:] / 255 if a.shape[2] == 4 else 1.0
            c[:, l:r] = c[:, l:r] * (1 - k) + a[..., :3] * k
    for e in value["scene"]:
        put(get(e["file"]), (e["rect"][0] + shift) * S)
    page = get(value["replace"][first])
    put(page[:, :SPLIT * S], shift * S)
    if column:
        put(page[:, SPLIT * S:], (width - W + SPLIT) * S)
        for e in value["overlay"]:
            put(get(e["file"]), (e["rect"][0] + width - W) * S)
    return c


def in_game(root, index, name, width, paper=None):
    """A page of the running game in a window `width` x 600, RGB at 4x: scene, sidebar with arch and status bar, a paper."""
    names = assets.by_name()
    c = np.full((H * S, width * S, 3), (255, 0, 255), np.float32)
    shift, right = (width - W) // 2, width - W + SPLIT

    def put(a, x, y=0, l=0, r=width, b=H):
        x0, x1, y1 = max(l * S, x), min(r * S, x + a.shape[1]), min(b * S, y + a.shape[0])
        if x0 < x1:
            a = a[max(0, -y):y1 - y, x0 - x:x1 - x]
            k = a[..., 3:] / 255 if a.shape[2] == 4 else 1.0
            k0 = slice(max(0, y), y1)
            c[k0, x0:x1] = c[k0, x0:x1] * (1 - k) + a[..., :3] * k
    for e in index["scenes"][name]:
        put(upscale.read(root / e["file"]).astype(np.float32), (e["rect"][0] + shift) * S, r=right, b=ROOM)
    bar = load(f"pictures/{name}.tga" if name.startswith("bg") else "sprites/bg001.spr")
    put(bar[:, SPLIT * S:], right * S)
    put(bar[ROOM * S:, :300 * S], 0, ROOM * S)
    x = 300
    while x < right:                       # the program repeats the plain part of the bar
        put(bar[ROOM * S:, 300 * S:585 * S], x * S, ROOM * S, r=right)
        x += 285
    put(bar[ROOM * S:, 585 * S:SPLIT * S], (right - 11) * S, ROOM * S)
    put(load("sprites/mauerbogen.spr"), (534 + width - W) * S, -2 * S)
    if paper:
        a = upscale.read(root / index["images"][names[paper].hash]["file"]).astype(np.float32)
        put(a[:, :PAPER * S], shift * S)
        put(a[:, PAPER * S:], (width - W + PAPER) * S)
    return c


def previews(root, index, scale=1):
    """review/pages-<name>.png: every page at four window widths."""
    names = assets.by_name()
    for name in list(index.get("scenes", {})) + list(index.get("menus", {})) + [p for p in PAPERS if p.startswith("sprites") and names[p].hash in index["images"]]:
        rows = []
        for w in (960, 1066, 1422, 2132):
            if name in index["menus"]:
                c = place(root, index["menus"][name], name, w, column=True)
            elif name in index["scenes"]:
                c = in_game(root, index, name, w)
            else:
                c = in_game(root, index, "bg003", w, name)
            c = cv2.resize(c, (w * scale, H * scale), interpolation=cv2.INTER_AREA)
            rows.append(np.pad(c, ((0, 10), (0, (2132 - w) * scale), (0, 0)), constant_values=60))
        label = names_of(name) if name in index["menus"] else name.split("/")[-1]
        menu.save(ART / f"review/pages-{label.removesuffix('.tga').removesuffix('.spr')}.png", np.vstack(rows))
