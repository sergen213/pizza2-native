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


def enlarge(got, side):
    """The extension rectangle at 4x from the registered request picture, before fitting."""
    (rx, ry, rw, rh), (x, y, w, h) = SIDES[side]
    pad = 24                              # some of the original for measuring the tone at the seam
    x0, y0 = max(rx, x - (pad if side == "right" else 0)), max(ry, y - (pad if side == "bottom" else 0))
    x1, y1 = min(rx + rw, x + w + (pad if side == "left" else 0)), min(ry + rh, y + h + (pad if side == "top" else 0))
    f = got.shape[1] / rw
    m = np.array([[f, 0, (x0 - rx) * f], [0, f, (y0 - ry) * f]], np.float32)
    size = (round((x1 - x0) * 2), round((y1 - y0) * 2))
    half = cv2.warpAffine(got, m @ np.diag([0.5, 0.5, 1]).astype(np.float32), size, flags=cv2.INTER_CUBIC | cv2.WARP_INVERSE_MAP, borderMode=cv2.BORDER_REPLICATE)
    big = upscale.esrgan([np.clip(half, 0, 255)])[0]
    return cv2.resize(big, (size[0] * 2, size[1] * 2), interpolation=cv2.INTER_AREA).astype(np.float32), (x0, y0)


def fit(big, origin, c4, side, reach=70):
    """Cut the extension and let its tone run into the picture's border: the difference measured along the seam fades out.
    Large differences are real edges, such as the end of a panel, and stay."""
    x0, y0 = origin
    _, (x, y, w, h) = SIDES[side]
    band = 14
    kx, ky = {"left": (0, None), "right": (W - band, None), "top": (None, 0), "bottom": (None, H - band)}[side]
    if ky is None:
        a = c4[:, kx * 4:(kx + band) * 4]
        b = big[:, (kx - x0) * 4:(kx - x0 + band) * 4]
        d = (a - b[:a.shape[0]]).mean(axis=1, keepdims=True)
        dist = (-np.arange(x, x + w, 0.25) if side == "left" else np.arange(x, x + w, 0.25) - W).clip(0)
        fade = np.exp(-(dist / reach) ** 1.5)[None, :, None]
    else:
        a = c4[ky * 4:(ky + band) * 4]
        b = big[(ky - y0) * 4:(ky - y0 + band) * 4]
        d = (a - b).mean(axis=0, keepdims=True)
        dist = (-np.arange(y, y + h, 0.25) if side == "top" else np.arange(y, y + h, 0.25) - H).clip(0)
        fade = np.exp(-(dist / reach) ** 1.5)[:, None, None]
    k = cv2.getGaussianKernel(121, 14).ravel()
    line = d.reshape(-1, 3).astype(np.float32)
    line = np.stack([np.convolve(np.pad(line[:, i], 60, mode="edge"), k, "valid") for i in range(3)], axis=1).astype(np.float32)
    line *= np.exp(-(np.abs(line).max(axis=1, keepdims=True) / 26) ** 2)
    d = line[:, None] if ky is None else line[None]
    part = big[(y - y0) * 4:(y - y0 + h) * 4, (x - x0) * 4:(x - x0 + w) * 4]
    return np.clip(part + d * fade.astype(np.float32), 0, 255)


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
            if state.get(f"{img.stem}.{side}", {}).get("ok"):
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
                big, origin = enlarge(got, side)
                for other in [img.name] + SHARED.get(img.name, []):
                    o = names[other]
                    upscale.deterministic([o])
                    save(o, side, fit(big, origin, center(o), side))
            state[f"{img.stem}.{side}"] = {"ok": ok, "sheet": out.parent.name, "tries": attempt + 1, **m}
            save_state(state, STATE)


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

