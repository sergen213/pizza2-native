"""Assembles the art packs in the format of src/mirror: .local/art/pack holds the interface, the main menu and the pages for wide
windows (pages.py) as far as GPT Image 2 results passed the gate; .local/art/deferred holds everything else made so far, with its own index."""
import json
import os
import shutil
from collections import Counter
from concurrent.futures import ThreadPoolExecutor

import cv2
import numpy as np

from . import assets, generate, ground
from . import menu as main_menu
from . import pages, pieces, scenes, town, upscale, wide
from .assets import ART

PACK, DEFERRED = ART / "pack", ART / "deferred"
# Hit-test masks and developer placeholders are read by the game, never shown.
HIDDEN = ("pictures/mask", "pictures/ki.pcx", "sprites/mask.spr", "sprites/clipsprite", "pictures/dummxback")
GROUNDS = "backgrounds/"          # they have a section of their own (ground.py)
MENU = "pictures/pe_startscreen.tga"


def link(src, root, rel):
    dst = root / rel
    dst.parent.mkdir(parents=True, exist_ok=True)
    if dst.exists():
        if os.path.samefile(src, dst):
            return
        dst.unlink()
    os.link(src, dst)


def flat(img):
    a = img.rgba()
    return bool((a == a[0, 0]).all())


def category(name):
    for start, c in (("isodaten/anims/", "people, vehicles and other animations"), ("sprites/zutaten/", "ingredients"), ("sprites/zmi_", "ingredients"),
                     ("sprites/pizzaimages/", "portraits"), ("sprites/moebel/", "furniture menu pictures"), ("sprites/menu_", "furniture menu pictures"),
                     ("sprites/buildings/", "building thumbnails"), ("sprites/m_h_", "building thumbnails"), ("sprites/mg_", "building thumbnails"), ("sprites/m_w_", "building thumbnails"),
                     ("sprites/w_", "building thumbnails"), ("sprites/m_s_", "building thumbnails"), ("sprites/maps/", "city maps"), ("sprites/op_back", "full-screen pictures"), ("pictures/", "full-screen pictures")):
        if name.startswith(start):
            return c
    if name.startswith("isodaten/sprites/"):
        n = name.rsplit("/", 1)[-1]
        return ("furniture" if n.startswith(("stuhl", "tisch", "ofen", "geraet", "deko", "trennwand", "tresen", "kueche")) else
                "restaurant rooms" if n.startswith(("fi_", "filiale_", "kmauer", "bodenmodul")) else "buildings and street objects")
    if name.startswith("sprites/m_"):
        return "people pictures"
    if ".ani" in name:
        return "interface animations"
    return "full-screen pictures" if name.startswith(("sprites/statistik", "sprites/bg", "sprites/pe_sub", "sprites/sk_personal", "sprites/rq_", "sprites/persoueber.", "sprites/mitglieder", "sprites/hsq")) else "other"


def names_by_hash():
    out = {}
    for e in json.load(open(assets.ASSETS / "index.json"))["entries"]:
        if e.get("hash"):
            out.setdefault(e["hash"], []).append(e["name"])
    return out


def write(root, images, glyphs, surround, menus=None, extra=(), scenes_=None, grounds=None, towns=None):
    keep = {e["file"] for e in images.values()} | {e["file"] for e in glyphs.values()} | {e["file"] for v in surround.values() for e in v} | set(extra)
    for f in root.rglob("*.png"):
        if str(f.relative_to(root)) not in keep:
            f.unlink()                    # only a link; the file stays in gen, det, glyphs or wide
    tmp = root / ".index.tmp"
    tmp.write_text(json.dumps({"schema": 1, "scale": upscale.SCALE, "images": images, "glyphs": glyphs, "wide": surround, **({"menus": menus} if menus else {}), **({"scenes": scenes_} if scenes_ else {}), **({"grounds": grounds} if grounds else {}), **({"towns": towns} if towns else {})}, separators=(",", ":")))
    tmp.rename(root / "index.json")
    print(f"{root.name}: {len(images)} pictures {dict(Counter(e['from'] for e in images.values()))}, {len(glyphs)} glyphs, {len(surround)} surroundings, "
          f"{sum((root / f).stat().st_size for f in keep) / 1e6:.0f} MB", flush=True)


def build():
    status = {**generate.load_state(), **generate.load_state(scenes.STATE), **generate.load_state(pieces.STATE)}
    names = names_by_hash()
    ship, later, original, done, missing = {}, {}, [], Counter(), Counter()
    for h, img in assets.images().items():
        if img.name.startswith((*HIDDEN, GROUNDS)):
            continue
        scope = any(generate.INTERFACE.match(n) for n in names.get(h, [img.name])) and img.kind != "ani"
        st = status.get(h, {}).get("status")
        made = st in ("generated", "transferred") and generate.result(h).exists()
        if flat(img):
            continue
        if made:
            src, how, scale = generate.result(h), st, upscale.SCALE
        else:
            src, how, scale = upscale.cached(h), "upscaled", upscale.SCALE
        root, target = (PACK, ship) if scope and made else (DEFERRED, later)
        if scope and not made:
            original.append(img.name)
        elif not scope:
            (done if src.exists() else missing)[category(img.name), how if src.exists() else ""] += 1
        if src.exists():
            rel = f"images/{h[:2]}/{h}.png"
            link(src, root, rel)
            target[h] = {"file": rel, "scale": scale, "w": img.w, "h": img.h, "name": img.name, "from": how}
    glyphs, menu, around = {}, {}, {}
    g = ART / "glyphs.json"
    if g.exists():
        for h, e in json.loads(g.read_text())["index"].items():
            link(ART / "glyphs" / f"{h}.png", DEFERRED, f"glyphs/{h}.png")
            glyphs[h] = {"file": f"glyphs/{h}.png", **e}
    first = assets.by_name()[MENU].hash
    for h, parts in wide.index().items():
        root, target = (PACK, menu) if h == first else (DEFERRED, around)
        target[h] = []
        for p, rect in parts:
            link(p, root, f"wide/{p.name}")
            target[h].append({"file": f"wide/{p.name}", "rect": rect})
    right = main_menu.entry()
    for src, rel in right[0] if right else ():
        link(src, PACK, rel)
    more, wide_scenes, menus, pictures = pages.entries()
    for src, rel in more:
        link(src, PACK, rel)
    for h, src in pictures.items():
        img, rel = assets.images()[h], f"images/{h[:2]}/{h}.png"
        link(src, PACK, rel)
        later.pop(h, None)
        ship[h] = {"file": rel, "scale": upscale.SCALE, "w": img.w, "h": img.h, "name": img.name, "from": status[h]["status"]}
    ground_files, grounds = ground.entries()
    objects, entries, towns = town.entries()
    for src, rel in [*ground_files, *objects]:
        link(src, PACK, rel)
    for h, e in entries.items():
        later.pop(h, None)
        ship[h] = e
    write(PACK, ship, {}, menu, {**(right[1] if right else {}), **menus}, [rel for _, rel in [*(right[0] if right else ()), *more, *ground_files, *objects]], wide_scenes, grounds, towns)
    write(DEFERRED, later, glyphs, around)
    print(f"interface pictures left at original pixels: {len(original)}: {', '.join(sorted(n.split('/')[-1][:-4] for n in original))}")
    for c in sorted({k for k, _ in [*done, *missing]}):
        print(f"deferred {c}: generated {done[c, 'generated']}, transferred {done[c, 'transferred']}, upscaled {done[c, 'upscaled']}, missing {missing[c, '']}")


def verify(root=PACK):
    """Every file must open, have the promised size, and average back to the source."""
    index, known, bad, rows = json.loads((root / "index.json").read_text()), assets.images(), [], []
    for h, e in index["images"].items():
        a, img = upscale.read(root / e["file"]), known[h]
        if a is None or a.shape[:2] != (img.h * e["scale"], img.w * e["scale"]):
            bad.append(e["name"])
        elif not e.get("object"):         # town.py has checked these
            rows.append((e["name"], upscale.examine(img, a)))
    for e in (e for v in index["wide"].values() for e in v):
        a = cv2.imread(str(root / e["file"]))
        if a is None or a.shape[:2] != (e["rect"][3] * 4, e["rect"][2] * 4):
            bad.append(e["file"])
    for k in ("colour", "ssim", "shift", "stray", "cover"):
        v = np.array([m[k] for _, m in rows])
        worst = sorted(rows, key=lambda r: r[1][k], reverse=k != "ssim")[:3]
        print(f"{k}: mean {v.mean():.3f}, median {np.median(v):.3f}, worst " + ", ".join(f"{n.split('/')[-1]} {m[k]}" for n, m in worst))
    first = assets.by_name()[MENU].hash
    if first in index.get("menus", {}):
        main_menu.check(root, index["menus"][first])
    bad += pages.check(root, index)
    print(f"checked {len(rows)} pictures, bad files: {bad}")


def ship(out, large=2_000_000):
    """Copies the pack. Pictures above `large` pixels were enlarged from less than 2x, so 3x loses nothing visible at 4K."""
    if out.exists():
        shutil.rmtree(out)
    index = json.loads((PACK / "index.json").read_text())
    keep = {e["base"] for v in index.get("scenes", {}).values() for e in v} | {e["file"] for e in index.get("grounds", {}).values()}

    def one(src):
        rel, dst = str(src.relative_to(PACK)), out / src.relative_to(PACK)
        dst.parent.mkdir(parents=True, exist_ok=True)
        a = cv2.imread(str(src), cv2.IMREAD_UNCHANGED)
        h, w = a.shape[:2]
        if w * h < large or rel in keep:
            shutil.copyfile(src, dst)
            return None
        assert w % 4 == 0 and h % 4 == 0, rel
        a = a.astype(np.float32)
        if a.shape[2] == 4:
            a[..., :3] *= a[..., 3:] / 255
        a = cv2.resize(a, (w * 3 // 4, h * 3 // 4), interpolation=cv2.INTER_AREA)
        if a.shape[2] == 4:
            a[..., :3] *= 255 / np.maximum(a[..., 3:], 1e-3)
        cv2.imwrite(str(dst), np.clip(a + 0.5, 0, 255).astype(np.uint8), [cv2.IMWRITE_PNG_COMPRESSION, 9])
        return rel
    with ThreadPoolExecutor() as pool:
        smaller = {r for r in pool.map(one, sorted(PACK.rglob("*.png"))) if r}
    for e in index["images"].values():
        if e["file"] in smaller:
            e["scale"] = e["scale"] * 3 / 4
    (out / "index.json").write_text(json.dumps(index, separators=(",", ":")))
    print(f"{out}: {sum(f.stat().st_size for f in out.rglob('*') if f.is_file()) / 1e6:.0f} MB, {len(smaller)} pictures at 3x")
