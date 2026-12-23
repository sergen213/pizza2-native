"""Source art as exported by pc2-assets, addressed by content hash."""
import json
from dataclasses import dataclass
from functools import lru_cache
from pathlib import Path

import cv2
import numpy as np

ROOT = Path(__file__).resolve().parents[3]
ASSETS = ROOT / ".local/assets"
ART = ROOT / ".local/art"


@dataclass(frozen=True)
class Image:
    hash: str
    name: str            # archive path without the archive; animations add "#frame"
    kind: str            # spr, tga, pcx, ani
    fmt: str
    w: int
    h: int
    png: str
    rect: tuple | None   # place inside an animation sheet
    pos: tuple           # position in the 800x600 (or smaller) canvas

    @property
    def stem(self):
        return self.name.rsplit("/", 1)[-1].split(".spr")[0].split(".tga")[0]

    def rgba(self):
        """RGBA8, straight alpha. Colour under fully transparent pixels is meaningless."""
        sheet = _load(self.png)
        if self.rect:
            x, y = self.rect
            return sheet[y:y + self.h, x:x + self.w].copy()
        return sheet.copy()

    @property
    def soft(self):
        return "alpha" in self.fmt


@lru_cache(maxsize=64)
def _load(png):
    a = cv2.imread(str(ASSETS / png), cv2.IMREAD_UNCHANGED)
    if a.ndim == 2:
        a = cv2.cvtColor(a, cv2.COLOR_GRAY2BGRA)
    if a.shape[2] == 3:
        a = np.dstack([a, np.full(a.shape[:2], 255, np.uint8)])
    return cv2.cvtColor(a, cv2.COLOR_BGRA2RGBA)


def is_light(name):
    """Shadow and glow companions hold brightness, not pictures; animated glows are *.m.ani."""
    n = name.split("#")[0].lower()
    return n.endswith((".s.spr", ".m.spr", ".m.ani")) or n.endswith("man_shadow.spr")


@lru_cache(maxsize=1)
def images():
    """Every distinct picture: {hash: Image}, first name wins. Zero-sized and light sprites are left out."""
    out = {}
    for e in json.load(open(ASSETS / "index.json"))["entries"]:
        t = e["type"]
        if t not in ("spr", "tga", "pcx", "ani") or is_light(e["name"]):
            continue
        if t == "ani":
            for i, f in enumerate(e["frame_list"]):
                if f["w"] and f["h"]:
                    out.setdefault(f["hash"], Image(f["hash"], f"{e['name']}#{i}", t, e["format"], f["w"], f["h"],
                                                    e["png"], (f["sheet_x"], f["sheet_y"]), (f["x"], f["y"])))
        elif e["w"] and e["h"]:
            out.setdefault(e["hash"], Image(e["hash"], e["name"], t, e["format"], e["w"], e["h"], e["png"], None,
                                            (e.get("x", 0), e.get("y", 0))))
    return out


@lru_cache(maxsize=1)
def by_name():
    """{lower-case name: Image}; several names can share one Image hash."""
    first = images()
    return {e["name"]: first[e["hash"]] for e in json.load(open(ASSETS / "index.json"))["entries"]
            if e["type"] in ("spr", "tga", "pcx") and e.get("hash") in first}
