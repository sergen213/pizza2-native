"""Full-screen pictures: a few masters are generated in four overlapping quarters, the many screens that share their
artwork (washed-out copies, panels, papers) take the detail from them."""
import json
from types import SimpleNamespace

import cv2
import numpy as np

from . import assets, codex, family, generate, merge, sheet, upscale
from .assets import ART
from .generate import result

STATE = ART / "scenes.json"            # separate, because both generators run at the same time
W, H = 800, 600
QUARTER = (448, 336)                      # source pixels; the request is 1448x1086
CORNERS = [(0, 0), (W - QUARTER[0], 0), (0, H - QUARTER[1]), (W - QUARTER[0], H - QUARTER[1])]
SEND = (1448, 1086)
SMOOTH = 3.0                              # palette blotches in the sources are up to a few pixels wide

PIZZA = "a tilted baked pizza on a plate, partly under a pale translucent veil; the veil and all panel lines stay as they are"
CITY = "a rendered isometric view of a city with houses, streets and trees, with a pale paper panel on the right"
MASTERS = {
    "pictures/pe_startscreen.tga": PIZZA,
    "pictures/pe_loading.tga": "a tilted baked pizza on a plate",
    "pictures/pe_charakterauswahl.tga": PIZZA,
    "pictures/bg002.tga": "raw pizza dough in a black iron pan on a dark wooden table, with a paper sidebar framed by bricks and tomatoes",
    "pictures/bg003.tga": "a crumpled sheet of paper on a dark desk, with a paper sidebar framed by bricks and tomatoes",
    **{f"pictures/pe_missionsbriefing_{c}.tga": CITY for c in ("ber", "lon", "mad", "mos", "par", "rio", "rom", "syd", "tok", "yor")},
}
SINGLE = {"pictures/bauhintergrund_gross.tga": "the building site of a restaurant in isometric view",
          "pictures/bauhintergrund_mittel.tga": "the building site of a restaurant in isometric view"}
# Order matters: earlier finished pictures are sources for later ones.
FOLLOW = ["pictures/pe_missionsbriefing.tga", "pictures/startscreen00.tga", "pictures/pe_freies_spiel.tga", "pictures/pe_endergebnis_punkte.tga",
          "pictures/pe_endergebnis_grafik.tga", "sprites/bg002.spr", "pictures/bg002.spr", "sprites/bg001.spr", "pictures/bg001.tga",
          "sprites/tb_8.spr", "sprites/statistikbackspriteneutral.spr", "sprites/statistikbacksprite.spr", "sprites/statistikbilanzback.spr",
          "sprites/statistikfilialbilanz.spr", "sprites/sk_personal.spr", "pictures/statistikbackspriteneutral.spr", "pictures/statistikbacksprite.spr",
          "pictures/statistikbilanzback.spr", "pictures/statistikfilialbilanz.spr", "pictures/sk_personal.spr", "sprites/pe_sub_freies_spiel.spr",
          "sprites/pe_sub_startscreen.spr", "pictures/pe_spiel_laden.tga", "pictures/pe_stadt_zielwahl.tga",
          *[f"sprites/op_back.{c}.spr" for c in ("ber", "lon", "mad", "mos", "par", "rio", "rom", "syd", "tok", "yor")]]

PROMPT = """This is an archival restoration, not a redesign. The attached picture is a fixed template: {part} of a full-screen background from a late-1990s game, showing {what}.
Rules:
- Same canvas and framing to the pixel. Every object, edge, line, panel and shadow stays at exactly the same position, size and angle. The picture continues beyond its borders; do not add borders or vignettes.
- Same palette, brightness, contrast, haze and lighting everywhere. Pale areas stay equally pale, dark areas equally dark.
- Only remove the blur, pixel steps, banding and colour noise and recover crisp natural high-resolution surface detail that fits what is there.
- Do not add, remove, move or replace any object. Lettering keeps exactly the same letters and shapes.{extra}"""
STRICT = "\n- IMPORTANT: an earlier attempt moved or changed things. Trace the template exactly, like an overlay that must match it pixel for pixel."


def quiet(rgb):
    """Dithering and 5-bit noise removed, edges kept, so that the model does not paint the noise."""
    return cv2.bilateralFilter(np.clip(rgb, 0, 255).astype(np.uint8), 5, 14, 1.2)


def quarter_input(rgb, x, y, w=QUARTER[0], h=QUARTER[1], size=SEND):
    return cv2.resize(quiet(rgb[y:y + h, x:x + w]), size, interpolation=cv2.INTER_CUBIC)[..., ::-1]


def seam_mask(a, b, axis, soft=5):
    """Weight of `b` across an overlap: 0 on the near side, 1 on the far side, switching along the cheapest path."""
    cost = cv2.GaussianBlur(np.abs(a - b).sum(axis=2), (0, 0), 2)
    if axis == 0:
        cost = cost.T
    h, w = cost.shape
    total, back = cost.copy(), np.zeros((h, w), np.int32)
    for y in range(1, h):
        p = np.pad(total[y - 1], 1, constant_values=np.inf)
        three = np.stack([p[:-2], p[1:-1], p[2:]])
        k = three.argmin(axis=0)
        back[y] = np.arange(w) + k - 1
        total[y] += three[k, np.arange(w)]
    margin = w // 6
    x = margin + int(total[-1, margin:-margin].argmin())
    m = np.zeros((h, w), np.float32)
    for y in range(h - 1, -1, -1):
        m[y, x:] = 1
        x = back[y, x]
    if axis == 0:
        m = m.T
    m = cv2.GaussianBlur(m, (0, 0), soft)
    ramp = np.linspace(0, 1, m.shape[axis], dtype=np.float32)
    ramp = ramp[None, :] if axis == 1 else ramp[:, None]
    return np.where(ramp < 0.03, 0, np.where(ramp > 0.97, 1, m))[..., None].astype(np.float32)


def join(tiles, s=4):
    """Four quarters at `s` times the size to one picture."""
    qw, qh = QUARTER[0] * s, QUARTER[1] * s
    ox, oy = 2 * qw - W * s, 2 * qh - H * s
    rows = []
    for k in (0, 2):
        l, r = tiles[k], tiles[k + 1]
        m = seam_mask(l[:, -ox:], r[:, :ox], 1)
        rows.append(np.hstack([l[:, :-ox], l[:, -ox:] * (1 - m) + r[:, :ox] * m, r[:, ox:]]))
    m = seam_mask(rows[0][-oy:], rows[1][:oy], 0)
    return np.vstack([rows[0][:-oy], rows[0][-oy:] * (1 - m) + rows[1][:oy] * m, rows[1][oy:]])


def accept(src_rgb, sent, out, size4):
    """Registered, judged and palette-corrected tile at 4x."""
    got = cv2.imread(str(out))[..., ::-1].astype(np.float32)
    ref = sent[..., ::-1].astype(np.float32)
    if got.shape != ref.shape:
        got = cv2.resize(got, (ref.shape[1], ref.shape[0]), interpolation=cv2.INTER_AREA)
    got, shift, cc = sheet.align(ref, got, max_shift=16, motion=cv2.MOTION_AFFINE)
    big = cv2.resize(got, size4, interpolation=cv2.INTER_LANCZOS4)
    img = SimpleNamespace(rgba=lambda: np.dstack([src_rgb, np.full(src_rgb.shape[:2], 255, np.uint8)]))
    m = merge.judge(img, upscale.shrink(big), min(shift, 99) / (ref.shape[1] / src_rgb.shape[1]), cc)
    m["shift"] = min(m["shift"], 9.0)
    return upscale.back_project(big, src_rgb.astype(np.float32), 0, sigma=SMOOTH), m


def fine(m):
    return m["shift"] <= 1.6 and m["err"] <= 20 and m["ssim"] >= 0.62 and m["tone"] <= 45


def masters(workers=6, tries=3, only=None):
    names = assets.by_name()
    state = generate.load_state(STATE)
    jobs = []
    for name, what in MASTERS.items():
        img = names[name]
        if state.get(img.hash, {}).get("status") == "generated" or (only and only not in name):
            continue
        rgb = img.rgba()[..., :3]
        jobs.append((img, rgb, what))
    tiles = {}
    for attempt in range(tries):
        ask = []
        for img, rgb, what in jobs:
            for k, (x, y) in enumerate(CORNERS):
                if (img.hash, k) not in tiles:
                    part = ("the upper left", "the upper right", "the lower left", "the lower right")[k] + " quarter"
                    send = quarter_input(rgb, x, y)
                    text = PROMPT.format(part=part, what=what, extra=STRICT * bool(attempt) + "\n" * max(0, attempt - 1))
                    ask.append((img, k, x, y, rgb, send, (f"scene-{img.stem}-{k}-{attempt}", send, text)))
        for (img, k, x, y, rgb, send, job), out in zip(ask, codex.run_all([a[-1] for a in ask], workers)):
            if out is None:
                continue
            tile, m = accept(rgb[y:y + QUARTER[1], x:x + QUARTER[0]], send, out, (QUARTER[0] * 4, QUARTER[1] * 4))
            print(f"{img.stem} {k}: {json.dumps(m)} {'ok' if fine(m) else 'REJECTED'}", flush=True)
            if fine(m):
                tiles[img.hash, k] = (tile, m)
    upscale.deterministic([img for img, *_ in jobs])
    for img, rgb, what in jobs:
        det = upscale.read(upscale.cached(img.hash))[..., :3].astype(np.float32)
        four, bad = [], 0
        for k, (x, y) in enumerate(CORNERS):
            t = tiles.get((img.hash, k))
            bad += t is None
            four.append(t[0] if t else det[y * 4:(y + QUARTER[1]) * 4, x * 4:(x + QUARTER[0]) * 4])
        full = upscale.back_project(join(four), rgb.astype(np.float32), 0, sigma=SMOOTH)
        upscale.write(result(img.hash), np.dstack([(full + 0.5).astype(np.uint8), np.full(full.shape[:2], 255, np.uint8)]))
        ms = [tiles[img.hash, k][1] for k in range(4) if (img.hash, k) in tiles]
        state = generate.load_state(STATE)
        state[img.hash] = {"name": img.name, "group": "scenes", "status": "generated" if bad < 4 else "failed", "quarters": 4 - bad,
                           **{q: max(m[q] for m in ms) for q in ("shift", "err", "err99", "tone") if ms}, **{q: min(m[q] for m in ms) for q in ("ssim",) if ms}}
        generate.save_state(state, STATE)


def singles(workers=4):
    """Pictures of the building site, generated in one piece."""
    names, state = assets.by_name(), generate.load_state(STATE)
    todo = [(names[n], w) for n, w in SINGLE.items() if state.get(names[n].hash, {}).get("status") != "generated"]
    ask = []
    for img, what in todo:
        send = cv2.resize(quiet(img.rgba()[..., :3]), (img.w * 21 // 10, img.h * 21 // 10), interpolation=cv2.INTER_CUBIC)[..., ::-1]
        ask.append((f"single-{img.stem}", send, PROMPT.format(part="the whole", what=what, extra="").replace("The picture continues beyond its borders; do", "Do")))
    for (img, _), job, out in zip(todo, ask, codex.run_all(ask, workers)):
        if out is None:
            continue
        tile, m = accept(img.rgba()[..., :3], job[1], out, (img.w * 4, img.h * 4))
        print(f"{img.stem}: {json.dumps(m)} {'ok' if fine(m) else 'REJECTED'}", flush=True)
        if fine(m):
            upscale.write(result(img.hash), np.dstack([(tile + 0.5).astype(np.uint8), np.full(tile.shape[:2], 255, np.uint8)]))
        state = generate.load_state(STATE)
        state[img.hash] = {"name": img.name, "group": "scenes", "status": "generated" if fine(m) else "failed", **m}
        generate.save_state(state, STATE)


def canvas(img, rgba, s):
    """Placed on the 800x600 screen at scale s; alpha 0 where there is nothing (or the green key of a .tga)."""
    c = np.zeros((H * s, W * s, 4), np.uint8)
    x, y = img.pos if img.kind == "spr" else (0, 0)
    h, w = min(rgba.shape[0], (H - y) * s), min(rgba.shape[1], (W - x) * s)
    c[y * s:y * s + h, x * s:x * s + w] = rgba[:h, :w]
    return c


def keyed(rgba):
    k = (rgba[..., 1] > 235) & (rgba[..., 0] < 24) & (rgba[..., 2] < 24)
    out = rgba.copy()
    out[k] = 0
    return out


def follow(only=None):
    """Screens that repeat a master's artwork: detail through local colour maps where they fit, deterministic elsewhere."""
    names, state = assets.by_name(), generate.load_state(STATE)
    done = [names[n] for n in MASTERS if state.get(names[n].hash, {}).get("status") == "generated"]
    side = names["sprites/bg001.spr"]
    if generate.load_state(ART / "pieces.json").get(side.hash, {}).get("status") == "generated":
        done.append(side)                 # generated in its own windows, see pieces.sidebar
    source = [(i, canvas(i, keyed(i.rgba()), 1)) for i in done]
    for name in FOLLOW:
        img = names.get(name)
        if img is None or img in done or (only and only not in name):
            continue
        lr = canvas(img, keyed(img.rgba()), 1)
        upscale.deterministic([img])
        det = upscale.read(upscale.cached(img.hash))
        base = canvas(img, det, 4).astype(np.float32)[..., :3]
        t = lr[..., :3].astype(np.float32)
        used, share = [], 0.0
        best = np.full((H, W), 9.0, np.float32)
        layers = []
        for i, c in source:
            both = np.minimum(lr[..., 3], c[..., 3]).astype(np.float32) / 255
            if both.sum() < 2000:
                continue
            g = c[..., :3].astype(np.float32)
            m = family.local_map(g, t, both, r=3)
            e = np.abs(family.apply_map(m, g) - t).max(axis=2)
            # flat target areas fit any guide; the guide must also carry detail of the same kind
            near = cv2.GaussianBlur(both, (0, 0), 2.5)
            e = np.where(both > 0, cv2.GaussianBlur(e * both, (0, 0), 2.5) / (near + 1e-3), 40)
            gain = np.abs(m.reshape(H, W, 4, 3)[..., :3, :]).sum(axis=2).max(axis=2)
            e = e + 3 * np.clip(gain - 2.5, 0, 4)
            layers.append((e, i, m))
        layers.sort(key=lambda l: float(np.minimum(l[0], 9).mean()))
        acc = base
        for e, i, m in layers[:3]:
            better = (e < 6.5) & (e < best - 0.5)
            if better.mean() < 0.01:
                continue
            best = np.where(better, e, best)
            g4 = canvas(i, upscale.read(result(i.hash)), 4)[..., :3].astype(np.float32)
            big = np.dstack([cv2.resize(m[..., k:k + 4], (W * 4, H * 4), interpolation=cv2.INTER_LINEAR) for k in (0, 4, 8)])
            hr = np.clip(family.apply_map(big, g4), 0, 255)
            w = cv2.GaussianBlur(cv2.erode(better.astype(np.float32), np.ones((3, 3), np.uint8)), (0, 0), 1.2)
            w = np.clip(cv2.resize(w, (W * 4, H * 4), interpolation=cv2.INTER_LINEAR), 0, 1)[..., None]
            acc = acc * (1 - w) + hr * w
            used.append(i.stem)
            share += float((better & (lr[..., 3] > 0)).sum() / max(1, (lr[..., 3] > 0).sum()))
        x, y = img.pos if img.kind == "spr" else (0, 0)
        own = img.rgba()
        h, w = own.shape[:2]
        part = acc[y * 4:(y + h) * 4, x * 4:(x + w) * 4]
        vis = own[..., 3].astype(np.float32) / 255
        part = upscale.back_project(part, upscale.bleed(own, 0), 0, None if (vis == 1).all() else 0.02 + vis, sigma=1.5)
        upscale.write(result(img.hash), np.dstack([(part + 0.5).astype(np.uint8), det[..., 3]]))
        state = generate.load_state(STATE)
        state[img.hash] = {"name": img.name, "group": "scenes", "status": "transferred", "from": ",".join(used), "share": round(share, 2)}
        generate.save_state(state, STATE)
        print(f"{img.name}: {share:.0%} from {used}", flush=True)
        source.append((img, canvas(img, keyed(own), 1)))
