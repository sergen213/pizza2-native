"""Outpainted surroundings for the fixed 4:3 screens: left and right to 32:9, top and bottom to 9:16."""
import json

import cv2
import numpy as np

from . import assets, codex, sheet, upscale
from .assets import ART
from .generate import load_state, result, save_state

WIDE = ART / "wide"
STATE = ART / "wide.json"
W, H = 800, 600
SIDE, TALL = 667, 411                     # 32:9 and 9:16
RAW = WIDE / "raw"
PAD = 24
LAP = 2                                   # the extension continues this far under the picture

# side: (region of the request in screen coordinates, extension rectangle)
SIDES = {
    "left": ((-SIDE, 0, 1000, H), (-SIDE, 0, SIDE + LAP, H)),
    "right": ((W + SIDE - 1000, 0, 1000, H), (W - LAP, 0, SIDE + LAP, H)),
    "top": ((0, -TALL, W, TALL + 189), (0, -TALL, W, TALL + LAP)),
    "bottom": ((0, H - 189, W, TALL + 189), (0, H - LAP, W, TALL + LAP)),
}
SEND = {"left": (1620, 972), "right": (1620, 972), "top": (1448, 1086), "bottom": (1448, 1086)}

PROMPT = """The attached picture is a full-screen background from a late-1990s management game with a blank area: the {side} {share}% is flat grey and empty. Outpaint it: paint the empty grey area so that the scene simply continues there, as if the camera had always seen more.
The visible part shows {what}.
In the empty area: {beyond}
Rules:
- The existing part is locked: same pixels, same position, same size, no zoom, no crop, no reframing. Do not change it.
- Fill the grey area completely up to the picture's border with real, continuous scenery in the same perspective, scale, light direction, palette, softness and painting style. No grey, black, blurred, mirrored, repeated or stretched filler, no vignette, no frame.
- Every line, surface and shadow that crosses the border of the empty area continues exactly at its position. No visible seam, no change of brightness.
- Do not repeat the main subject. No text, letters, logos, people, buttons or interface panels in the new area. Panels and bars of the existing part end where they end now.{extra}"""
STRICT = "\n- IMPORTANT: an earlier attempt shifted or changed the existing part, or left a visible seam. Keep the existing part exactly where it is."

PIZZA = {
    "what": "a large baked pizza on a brown plate seen from above at an angle, partly behind pale translucent interface panels on the right",
    "left": "the dark brown wooden table and the soft shadowed rim of the plate continue, out of focus and calm, with at most a little flour, a few herbs or crumbs.",
    "right": "beyond the paper panels the plate's rim ends and the warm brown wooden table continues, calm and slightly out of focus, with at most a little flour, a few herbs or crumbs. The pale veil ends with the panels.",
    "top": "the back of the plate's rim and the dark brown wooden table behind it continue into soft shadow.",
    "bottom": "the plate's front rim and the warm brown wooden table in front of it continue, with a few crumbs or herbs.",
}
SCENES = {
    "pictures/pe_startscreen.tga": PIZZA,
    "pictures/pe_loading.tga": {
        "what": "a large baked pizza on a white plate with orange stripes, seen from above at an angle, and a neon sign in the lower left corner",
        "left": "the plate and the dark brown wooden table continue into soft shadow, calm and slightly out of focus.",
        "right": "the white plate with its orange stripes ends in a curve and the brown wooden table continues, calm and slightly out of focus.",
        "top": "the back of the plate and the dark wooden table behind it continue into soft shadow.",
        "bottom": "the front of the plate ends in a curve and the brown wooden table in front of it continues."},
    "pictures/bg002.tga": {
        "what": "raw pizza dough in a black iron pan on a dark wooden table seen from straight above, with a paper sidebar framed by bricks and tomatoes on the right and a status bar at the bottom",
        "left": "the dark wooden table continues with its planks and grain, dusted here and there with flour, and a few ingredients such as garlic, a basil sprig, an olive or a tomato lying loosely on it.",
        "right": "the paper sidebar ends, and beyond it the dark wooden table continues with its planks and grain, some flour, and a few ingredients such as mushrooms, peppercorns or a basil sprig lying loosely on it.",
        "top": "the dark wooden table continues upwards with its planks and grain and a little flour.",
        "bottom": "the status bar ends, and below it the dark wooden table continues with its planks and grain and a little flour."},
    "pictures/bg003.tga": {
        "what": "a crumpled sheet of paper lying on a very dark brown desk, a pen at the top, with a paper sidebar framed by bricks and tomatoes on the right and a status bar at the bottom",
        "left": "the very dark brown wooden desk continues, calm, with subtle wood grain and perhaps one more loose sheet corner or a paper clip in the shadow.",
        "right": "the paper sidebar ends, and beyond it the very dark brown wooden desk continues, calm, with subtle wood grain.",
        "top": "the very dark brown wooden desk continues upwards, calm, with subtle wood grain.",
        "bottom": "the status bar ends, and below it the very dark brown wooden desk continues, calm, with subtle wood grain."},
}
CITY = {
    "what": "a rendered isometric aerial view of a sunlit city with houses, streets and trees; on the right a pale paper panel covers the picture, in the lower left corner is a neon sign",
    "left": "more of the same city: streets running in the same two diagonal directions, houses of the same style and size, pavements and trees.",
    "right": "beyond the paper panel, the city itself continues without any veil: streets running in the same two diagonal directions, houses of the same style and size, pavements and trees.",
    "top": "more of the same city further away: rows of houses of the same style, slightly hazier, streets in the same directions, no sky.",
    "bottom": "more of the same city in the foreground: roofs, trees, pavements and streets in the same directions and scale.",
}
for c in ("ber", "lon", "mad", "mos", "par", "rio", "rom", "syd", "tok", "yor"):
    SCENES[f"pictures/pe_missionsbriefing_{c}.tga"] = CITY

# Screens that share a scene's surroundings; only the tone at the seam is fitted.
SHARED = {
    "pictures/pe_startscreen.tga": ["pictures/pe_missionsbriefing.tga", "pictures/startscreen00.tga", "pictures/pe_charakterauswahl.tga",
                                    "pictures/pe_freies_spiel.tga", "pictures/pe_endergebnis_punkte.tga", "pictures/pe_endergebnis_grafik.tga"],
}
# Sprites drawn over a scene without covering its border: same files.
SAME = {
    "pictures/bg002.tga": ["sprites/bg002.spr", "pictures/bg002.spr"],
    "pictures/bg003.tga": [f"{d}/{n}.spr" for d in ("sprites", "pictures") for n in
                           ("statistikbackspriteneutral", "statistikbacksprite", "statistikbilanzback", "statistikfilialbilanz", "sk_personal")],
}


def center(img):
    p = result(img.hash)
    a = upscale.read(p if p.exists() else upscale.cached(img.hash))
    return a[..., :3].astype(np.float32)


def request(c4, side):
    (x, y, w, h), _ = SIDES[side]
    sw, sh = SEND[side]
    c = np.full((h * 4, w * 4, 3), 128, np.float32)
    x0, y0, x1, y1 = max(0, x), max(0, y), min(W, x + w), min(H, y + h)
    c[(y0 - y) * 4:(y1 - y) * 4, (x0 - x) * 4:(x1 - x) * 4] = c4[y0 * 4:y1 * 4, x0 * 4:x1 * 4]
    return cv2.resize(c, (sw, sh), interpolation=cv2.INTER_AREA)


def known(side):
    """Slice of the request (rows, columns) that shows the original."""
    (x, y, w, h), _ = SIDES[side]
    sw, sh = SEND[side]
    fx, fy = sw / w, sh / h
    x0, y0, x1, y1 = max(0, x) - x, max(0, y) - y, min(W, x + w) - x, min(H, y + h) - y
    return slice(round(y0 * fy), round(y1 * fy)), slice(round(x0 * fx), round(x1 * fx))


def register(sent, out, side):
    got = cv2.imread(str(out))[..., ::-1].astype(np.float32)
    if got.shape != sent.shape:
        got = cv2.resize(got, (sent.shape[1], sent.shape[0]), interpolation=cv2.INTER_AREA)
    k = known(side)
    a, b = sheet.edges(sheet.grey(sent[k])), sheet.edges(sheet.grey(got[k]))
    m = np.eye(2, 3, dtype=np.float32)
    try:
        cc, m = cv2.findTransformECC(a, b, m, cv2.MOTION_AFFINE, (cv2.TERM_CRITERIA_EPS | cv2.TERM_CRITERIA_COUNT, 150, 1e-5), None, 5)
    except cv2.error:
        return None, {"cc": 0, "shift": 99}
    h, w = a.shape
    corners = np.array([[0, 0, 1], [w, 0, 1], [0, h, 1], [w, h, 1]], np.float32)
    shift = float(np.abs(corners @ m.T - corners[:, :2]).max())
    # the transform was measured from the known part's corner
    o = np.array([k[1].start, k[0].start], np.float32)
    m[:, 2] += o - m[:, :2] @ o
    got = cv2.warpAffine(got, m, (sent.shape[1], sent.shape[0]), flags=cv2.INTER_CUBIC | cv2.WARP_INVERSE_MAP, borderMode=cv2.BORDER_REFLECT)
    err = float(np.abs(cv2.GaussianBlur(got[k], (0, 0), 3) - cv2.GaussianBlur(sent[k], (0, 0), 3)).mean())
    return got, {"cc": round(float(cc), 3), "shift": round(shift * SIDES[side][0][2] / sent.shape[1], 2), "err": round(err, 1)}


def fine(m, blank):
    return m["cc"] >= 0.72 and m["shift"] <= 5 and m["err"] <= 22 and blank < 0.02


def blank_share(got, side):
    k = known(side)
    mask = np.ones(got.shape[:2], bool)
    mask[k] = False
    flat = np.abs(got - 128).max(axis=2) < 7
    flat = cv2.erode(flat.astype(np.uint8), np.ones((15, 15), np.uint8)) > 0
    return float(flat[mask].mean())


def origin(side):
    """Screen position of the enlarged picture's corner: the extension plus PAD pixels of the original."""
    (rx, ry, _, _), (x, y, _, _) = SIDES[side]
    return max(rx, x - (PAD if side == "right" else 0)), max(ry, y - (PAD if side == "bottom" else 0))


def enlarge(got, side):
    """The extension rectangle at 4x from the registered request picture, before fitting."""
    (rx, ry, rw, rh), (x, y, w, h) = SIDES[side]
    pad = PAD
    x0, y0 = max(rx, x - (pad if side == "right" else 0)), max(ry, y - (pad if side == "bottom" else 0))
    x1, y1 = min(rx + rw, x + w + (pad if side == "left" else 0)), min(ry + rh, y + h + (pad if side == "top" else 0))
    f = got.shape[1] / rw
    m = np.array([[f, 0, (x0 - rx) * f], [0, f, (y0 - ry) * f]], np.float32)
    m[0, 0] = m[1, 1] = f / 4
    size = (round((x1 - x0) * 4), round((y1 - y0) * 4))
    return cv2.warpAffine(got, m, size, flags=cv2.INTER_LANCZOS4 | cv2.WARP_INVERSE_MAP, borderMode=cv2.BORDER_REPLICATE)


def tolerance(name, side):
    """How large a brightness step at the seam still counts as haze to be continued, not as the end of a panel."""
    veiled = "missionsbriefing_" not in name and "bg00" not in name
    if name == "pictures/pe_loading.tga" or veiled and side == "left" or name == "pictures/pe_startscreen.tga" and side != "right":
        return 90
    return 26


def across(a, side):
    """View of an RGB block with the seam at row 0, running away from the picture, and the seam's direction as columns."""
    return {"left": a[:, ::-1].transpose(1, 0, 2), "right": a.transpose(1, 0, 2), "top": a[::-1], "bottom": a}[side]


def along(x, sigma):
    """Smooth a line of values (n, channels) along the seam."""
    return cv2.GaussianBlur(x[None].astype(np.float32), (0, 0), sigma, borderType=cv2.BORDER_REPLICATE).reshape(x.shape)


def fit(big, origin, c4, side, limit=26, ease=(16, 230)):
    """Cut the extension and let it start with the haze, brightness and contrast that the picture has at its border, easing
    into the extension's own look. Large steps are the ends of panels and stay."""
    x0, y0 = origin
    _, (x, y, w, h) = SIDES[side]
    part = big[(y - y0) * 4:(y - y0 + h) * 4, (x - x0) * 4:(x - x0 + w) * 4].copy()
    out = across(part, side)[LAP * 4:]                    # beyond the border
    pic = across(c4, {"left": "right", "right": "left", "top": "bottom", "bottom": "top"}[side])
    band = 22 * 4
    mean = lambda b, s: along(b.mean(axis=0), s)
    keep = lambda d: np.exp(-(np.abs(d).max(axis=1, keepdims=True) / limit) ** 4)

    smooth = 100 if side in ("left", "right") else 260     # above and below, single bright objects touch the border
    d = mean(pic[:band], smooth) - mean(out[:band], smooth)
    detail = lambda b: along(np.abs(b - cv2.GaussianBlur(b, (0, 0), 24)).mean(axis=(0, 2))[:, None], 120)
    gain = np.clip(detail(pic[:band]) / (detail(out[:band]) + 0.5), 0.35, 1.15)
    k = keep(d)
    t = np.clip((np.arange(len(out)) / 4 - ease[0]) / (ease[1] - ease[0]), 0, 1)
    fade = (1 - t * t * (3 - 2 * t)).astype(np.float32)
    n = int(ease[1] * 4)
    near = out[:n]
    base = cv2.GaussianBlur(near, (0, 0), 90, borderType=cv2.BORDER_REPLICATE)
    near = near + fade[:n, None, None] * k[None] * (d[None] + (gain[None] - 1) * (near - base))
    # what is left right at the border, at a finer scale and over a short way
    e = mean(pic[:12], 12) - mean(near[:12], 12)
    near += np.exp(-np.arange(n) / 4 / 9)[:, None, None].astype(np.float32) * (e * np.exp(-(np.abs(e).max(axis=1, keepdims=True) / min(limit, 40)) ** 4))[None]
    out[:n] = near
    return np.clip(part, 0, 255)


def path(img, side):
    return WIDE / f"{img.stem}.{side}.png"


def save(img, side, rgb):
    WIDE.mkdir(exist_ok=True)
    cv2.imwrite(str(path(img, side)), (rgb[..., ::-1] + 0.5).astype(np.uint8), [cv2.IMWRITE_PNG_COMPRESSION, 6])


def run(only=None, workers=6, tries=3):
    names, state = assets.by_name(), load_state(STATE)
    todo = [(names[n], side) for n in SCENES if not only or only in n for side in SIDES]
    upscale.deterministic([i for i, _ in todo])
    for attempt in range(tries):
        ask = []
        for img, side in todo:
            if state.get(f"{img.stem}.{side}", {}).get("ok") and (RAW / f"{img.stem}.{side}.png").exists():
                continue
            t = SCENES[img.name]
            sent = request(center(img), side)
            share = round(100 * (1 - (333 / 1000 if side in ("left", "right") else 189 / (TALL + 189))))
            text = PROMPT.format(side=side, share=share, what=t["what"], beyond=t[side], extra=STRICT * bool(attempt) + "\n" * max(0, attempt - 1))
            ask.append((img, side, sent, (f"wide-{img.stem}-{side}-{attempt}", sent[..., ::-1].astype(np.uint8), text)))
        for (img, side, sent, _), out in zip(ask, codex.run_all([a[-1] for a in ask], workers)):
            if out is None:
                continue
            got, m = register(sent, out, side)
            blank = 1.0 if got is None else blank_share(got, side)
            ok = got is not None and fine(m, blank)
            print(f"{img.stem}.{side}: {json.dumps(m)} blank {blank:.3f} {'ok' if ok else 'REJECTED'}", flush=True)
            if ok:
                big = enlarge(got, side)
                RAW.mkdir(parents=True, exist_ok=True)
                cv2.imwrite(str(RAW / f"{img.stem}.{side}.png"), np.clip(big[..., ::-1] + 0.5, 0, 255).astype(np.uint8))
            state[f"{img.stem}.{side}"] = {"ok": ok, "sheet": out.parent.name, "tries": attempt + 1, **m}
            save_state(state, STATE)


def join(only=None, shared=True):
    """Fit every finished surrounding to the borders of the pictures that use it."""
    names = assets.by_name()
    for n in SCENES:
        for side in SIDES:
            raw = RAW / f"{names[n].stem}.{side}.png"
            if raw.exists() and (not only or only in n):
                big = cv2.imread(str(raw))[..., ::-1].astype(np.float32)
                for other in [n] + (SHARED.get(n, []) if shared else []):
                    save(names[other], side, fit(big, origin(side), center(names[other]), side, tolerance(other, side)))


def index():
    """{hash: [(path, rect)]}"""
    names, out = assets.by_name(), {}
    for n in list(SCENES) + [o for v in SHARED.values() for o in v]:
        img = names[n]
        parts = [(path(img, s), list(SIDES[s][1])) for s in SIDES if path(img, s).exists()]
        if parts:
            for t in [n] + SAME.get(n, []):
                if t in names:
                    out[names[t].hash] = parts
    return out


def seams(img, reach=200, thick=120):
    """Strips across the four borders, 100 screen pixels of the seam's length each, for checking by eye."""
    p, rows = preview(img), []
    cut = {"left": (SIDE, None), "right": (SIDE + W, None), "top": (None, TALL), "bottom": (None, TALL + H)}
    for s, (cx, cy) in cut.items():
        for f in (0.2, 0.75):
            if cy is None:
                y = int((TALL + H * f) * 2)
                r = p[y:y + thick, (cx - reach) * 2:(cx + reach) * 2]
            else:
                x = int((SIDE + W * f) * 2)
                r = p[(cy - reach) * 2:(cy + reach) * 2, x:x + thick].transpose(1, 0, 2)
            rows.append(np.pad(r, ((0, 4), (0, 0), (0, 0)), constant_values=255))
    return np.vstack(rows)


BACKDROP = """Create one picture: a calm, dark, slightly out-of-focus photograph-like background for a restaurant game from the late 1990s, 16:9.
An empty dim wooden restaurant table fills the lower part, seen at a shallow angle; behind it a very dark, softly blurred dining room with two or three faint warm lamps far away.
Dark brown and amber tones, low contrast, soft even light, no bright spots, quiet everywhere, so that interface panels can stand on it.
No text, letters, logos, people, food, plates, cutlery or any other focal object. No frame, no vignette."""


def backdrop():
    """Neutral picture behind screens without surroundings of their own, 3840x2160."""
    out = codex.run("backdrop", None, BACKDROP, codex.Throttle(1))
    if out is None:
        return None
    a = cv2.imread(str(out))[..., ::-1].astype(np.float32)
    h = min(a.shape[0], a.shape[1] * 9 // 16)
    w = min(a.shape[1], h * 16 // 9)
    y, x = (a.shape[0] - h) // 2, (a.shape[1] - w) // 2
    big = upscale.esrgan([a[y:y + h, x:x + w]])[0]
    WIDE.mkdir(exist_ok=True)
    cv2.imwrite(str(WIDE / "backdrop.png"), cv2.resize(big, (3840, 2160), interpolation=cv2.INTER_AREA)[..., ::-1])
    return WIDE / "backdrop.png"


def preview(img):
    """The picture with its surroundings, for review; the cross-shaped area."""
    c = np.full(((H + 2 * TALL) * 2, (W + 2 * SIDE) * 2, 3), 60, np.uint8)
    for s in SIDES:
        if path(img, s).exists():
            x, y, w, h = SIDES[s][1]
            p = cv2.imread(str(path(img, s)))
            p = cv2.resize(p, (w * 2, h * 2), interpolation=cv2.INTER_AREA)
            c[(y + TALL) * 2:(y + TALL + h) * 2, (x + SIDE) * 2:(x + SIDE + w) * 2] = p
    m = cv2.resize(center(img)[..., ::-1], (W * 2, H * 2), interpolation=cv2.INTER_AREA)
    c[TALL * 2:(TALL + H) * 2, SIDE * 2:(SIDE + W) * 2] = np.clip(m, 0, 255)
    return c

