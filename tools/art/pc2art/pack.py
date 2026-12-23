"""Assembles .local/art/pack for src/mirror: the best version of every picture, glyphs, and wide surroundings."""
import json
import os
from collections import Counter

import cv2
import numpy as np

from . import assets, generate, ground, scenes, upscale, wide
from .assets import ART

PACK = ART / "pack"
# Hit-test masks and developer placeholders are read by the game, never shown.
HIDDEN = ("pictures/mask", "pictures/ki.pcx", "sprites/mask.spr", "sprites/clipsprite", "pictures/dummxback")


def link(src, rel):
    dst = PACK / rel
    dst.parent.mkdir(parents=True, exist_ok=True)
    if dst.exists():
        if os.path.samefile(src, dst):
            return
        dst.unlink()
    os.link(src, dst)


def flat(img):
    a = img.rgba()
    return bool((a == a[0, 0]).all())


def build():
    images, glyphs, surround, count, missing = {}, {}, {}, Counter(), []
    status = {**generate.load_state(), **generate.load_state(scenes.STATE)}
    for h, img in assets.images().items():
        if img.name.startswith(HIDDEN) or flat(img):
            count["left out"] += 1
            continue
        st = status.get(h, {}).get("status")
        if img.name.startswith("backgrounds/"):
            src, how, scale = ground.path(img), "deterministic", ground.S
        elif st in ("generated", "transferred") and generate.result(h).exists():
            src, how, scale = generate.result(h), st, upscale.SCALE
        else:
            src, how, scale = upscale.cached(h), "deterministic", upscale.SCALE
        if not src.exists():
            missing.append(img.name)
            continue
        rel = f"images/{h[:2]}/{h}.png"
        link(src, rel)
        images[h] = {"file": rel, "scale": scale, "w": img.w, "h": img.h, "name": img.name, "from": how}
        count[how] += 1
    g = ART / "glyphs.json"
    if g.exists():
        for h, e in json.loads(g.read_text())["index"].items():
            link(ART / "glyphs" / f"{h}.png", f"glyphs/{h}.png")
            glyphs[h] = {"file": f"glyphs/{h}.png", **e}
    for h, parts in wide.index().items():
        surround[h] = []
        for p, rect in parts:
            link(p, f"wide/{p.name}")
            surround[h].append({"file": f"wide/{p.name}", "rect": rect})
    if (wide.WIDE / "backdrop.png").exists():
        link(wide.WIDE / "backdrop.png", "backdrop.png")
    keep = {"backdrop.png"} | {e["file"] for e in images.values()} | {e["file"] for e in glyphs.values()} | {e["file"] for v in surround.values() for e in v}
    for f in PACK.rglob("*.png"):
        if str(f.relative_to(PACK)) not in keep:
            f.unlink()
    tmp = PACK / ".index.tmp"
    tmp.write_text(json.dumps({"schema": 1, "scale": upscale.SCALE, "images": images, "glyphs": glyphs, "wide": surround}, separators=(",", ":")))
    tmp.rename(PACK / "index.json")
    size = sum(f.stat().st_size for f in PACK.rglob("*.png"))
    print(dict(count), f"glyphs {len(glyphs)}, wide {len(surround)}, missing {len(missing)}, {size / 1e9:.2f} GB")
    if missing:
        print("missing:", ", ".join(sorted(missing)[:12]))


def verify():
    """Every file must open, have the promised size, and average back to the source."""
    index = json.loads((PACK / "index.json").read_text())
    known, bad, err, sil = assets.images(), [], [], []
    for h, e in index["images"].items():
        a = upscale.read(PACK / e["file"])
        img = known[h]
        if a is None or a.shape[:2] != (img.h * e["scale"], img.w * e["scale"]):
            bad.append(e["name"])
            continue
        lr = img.rgba()
        small = upscale.shrink(a, e["scale"])
        va, vb = lr[..., 3].astype(np.float32) / 255, small[..., 3].astype(np.float32) / 255
        both = np.minimum(va, vb)
        d = np.abs(cv2.GaussianBlur(small[..., :3].astype(np.float32) * va[..., None], (0, 0), 1) - cv2.GaussianBlur(lr[..., :3].astype(np.float32) * va[..., None], (0, 0), 1)).max(axis=2)
        err.append((float(d[both > 0.5].mean()) if (both > 0.5).any() else 0.0, e["name"], e["from"]))
        sil.append((float(np.abs(va - vb).mean()), e["name"]))
    for how in ("generated", "transferred", "deterministic"):
        v = [x for x, _, f in err if f == how]
        if v:
            print(f"{how}: {len(v)}, mean colour error {np.mean(v):.2f}, 99th percentile {np.percentile(v, 99):.2f}, worst {max(v):.1f} of 255")
    print(f"silhouette difference: mean {np.mean([s for s, _ in sil]):.4f}, worst", sorted(sil, reverse=True)[:5])
    print("worst colour:", [(round(x, 1), n) for x, n, _ in sorted(err, reverse=True)[:10]])
    print("bad files:", bad)
