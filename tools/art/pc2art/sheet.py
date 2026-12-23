"""Contact sheets for GPT Image 2: layout on a grey matte, prompts, and cutting the result with sub-pixel registration."""
from dataclasses import dataclass, field

import cv2
import numpy as np

from . import upscale as U

SIDE = 1254          # what the model returns for a square request; sending the same size keeps the scale at 1
MATTE = 128

COMMON = """This is an archival restoration, not a redesign. The attached picture is a fixed template{what}.
Rules:
- Same canvas, same framing. Every object stays at exactly the same position, size, proportions, angle and silhouette.
- Same drawing, same number of parts, same palette, same outlines, same lighting and shading direction.
- Only remove the blur, pixel steps and colour noise and recover crisp, smooth, high-resolution detail in the original style (late-1990s hand-finished game art).
- Do not add, remove, move, merge or replace anything. No new objects, letters, digits, logos, borders, shadows, glows or textures. Letters and digits that exist keep exactly the same shapes.
- {matte}
{notes}"""


@dataclass
class Cell:
    img: object                 # assets.Image, or any object with .hash .name .soft .stem and .rgba()
    x: int = 0
    y: int = 0
    s: float = 4.0

    def size(self):
        h, w = self.rgba().shape[:2]
        return round(w * self.s), round(h * self.s)

    def rgba(self):
        if not hasattr(self, "_a"):
            self._a = self.img.rgba()
        return self._a


@dataclass
class Sheet:
    name: str
    cells: list
    notes: str = ""
    strict: int = 0
    side: tuple = (SIDE, SIDE)
    extra: dict = field(default_factory=dict)

    def picture(self):
        """BGR input. The deterministic upscale is the better template: it has clean edges at the right places."""
        c = np.full((self.side[1], self.side[0], 3), MATTE, np.float32)
        for k in self.cells:
            w, h = k.size()
            big = finest(k.img) if not self.extra.get("plain") else None
            if big is None:
                big = cv2.resize(premultiply(k.rgba()), (w, h), interpolation=cv2.INTER_CUBIC)
            else:
                big = cv2.resize(premultiply(big), (w, h), interpolation=cv2.INTER_AREA if k.s <= 4 else cv2.INTER_CUBIC)
            a = np.clip(big[..., 3:], 0, 1)
            c[k.y:k.y + h, k.x:k.x + w] = big[..., :3] * 255 + MATTE * (1 - a)
        return np.clip(c[..., ::-1] + 0.5, 0, 255).astype(np.uint8)

    def prompt(self):
        n = len(self.cells)
        what = (f": a contact sheet of {n} separate small game pictures on a flat grey background" if n > 1 else
                ": one single game picture")
        matte = f"The flat background stays exactly uniform medium grey RGB {MATTE},{MATTE},{MATTE}, including between the objects."
        notes = self.notes
        if self.strict:
            notes += "\n- IMPORTANT: an earlier attempt moved or redrew objects. Trace the template exactly, line by line, like an overlay that must match it pixel for pixel."
        return COMMON.format(what=what, matte=matte, notes=("- " + notes) if notes else "")


def finest(img):
    """The upscaled source; assemblies and crops build it from their parts."""
    return img.det() if hasattr(img, "det") else U.read(U.cached(img.hash))


def premultiply(rgba):
    a = rgba.astype(np.float32) / 255
    a[..., :3] *= a[..., 3:]
    return a


def layout(images, scale, gutter=44, side=(SIDE, SIDE)):
    """Shelf layout of images sorted as given; returns lists of cells, one per sheet."""
    pages, page, x, y, row = [], [], gutter, gutter, 0
    for i in images:
        w, h = round(i.w * scale), round(i.h * scale)
        if x + w + gutter > side[0]:
            x, y, row = gutter, y + row + gutter, 0
        if y + h + gutter > side[1] and page:
            pages.append(page)
            page, x, y, row = [], gutter, gutter, 0
        page.append(Cell(i, x, y, scale))
        x, row = x + w + gutter, max(row, h)
    if page:
        pages.append(page)
    return pages


def grey(x):
    return cv2.cvtColor(np.clip(x, 0, 255).astype(np.uint8), cv2.COLOR_RGB2GRAY).astype(np.float32)


def edges(g, sigma=1.5):
    g = cv2.GaussianBlur(g, (0, 0), sigma)
    return cv2.magnitude(cv2.Sobel(g, cv2.CV_32F, 1, 0), cv2.Sobel(g, cv2.CV_32F, 0, 1))


def align(ref, got, max_shift, sigma=2.0, motion=cv2.MOTION_AFFINE):
    """Warp `got` onto `ref` (both RGB float, same size). Returns (warped, shift in pixels at the corners, correlation)."""
    a, b = edges(grey(ref), sigma), edges(grey(got), sigma)
    h, w = a.shape
    m = np.eye(2, 3, dtype=np.float32)
    try:
        (dx, dy), _ = cv2.phaseCorrelate(a, b, cv2.createHanningWindow((w, h), cv2.CV_32F))
        if abs(dx) < max_shift and abs(dy) < max_shift:
            m[:, 2] = dx, dy
        cc, m = cv2.findTransformECC(a, b, m, motion, (cv2.TERM_CRITERIA_EPS | cv2.TERM_CRITERIA_COUNT, 100, 1e-5), None, 5)
    except cv2.error:
        cc, m = 0.0, np.eye(2, 3, dtype=np.float32)
    corners = np.array([[0, 0, 1], [w, 0, 1], [0, h, 1], [w, h, 1]], np.float32)
    shift = float(np.abs(corners @ m.T - corners[:, :2]).max())
    if shift > max_shift:
        m, shift = np.eye(2, 3, dtype=np.float32), float("inf")
    out = cv2.warpAffine(got.astype(np.float32), m, (w, h), flags=cv2.INTER_CUBIC | cv2.WARP_INVERSE_MAP, borderMode=cv2.BORDER_REPLICATE)
    return out, shift, float(cc)
