"""Turns a generated picture into a pack image: registration, un-matting, palette correction, and the quality gate."""
import cv2
import numpy as np
from scipy import ndimage

from . import sheet as S
from . import upscale as U

MARGIN = 10


def border_fill(rgb, valid):
    if valid.all() or not valid.any():
        return rgb
    i = ndimage.distance_transform_edt(~valid, return_distances=False, return_indices=True)
    return rgb[i[0], i[1]]


def cut(sheet, template, result, cell):
    """The generated colours of one cell at 4x, registered to the template: (rgb float, shift in source pixels, correlation)."""
    w, h = cell.size()
    p = MARGIN
    y0, x0 = max(0, cell.y - p), max(0, cell.x - p)
    y1, x1 = min(sheet.side[1], cell.y + h + p), min(sheet.side[0], cell.x + w + p)
    ref, got = template[y0:y1, x0:x1], result[y0:y1, x0:x1]
    # rotation and shear are properties of the whole sheet; one cell only needs a translation
    got, shift, cc = S.align(ref, got, max_shift=1.6 * cell.s, motion=cv2.MOTION_TRANSLATION)
    got = got[cell.y - y0:cell.y - y0 + h, cell.x - x0:cell.x - x0 + w]
    lr = cell.rgba()
    size = (lr.shape[1] * 4, lr.shape[0] * 4)
    return cv2.resize(got, size, interpolation=cv2.INTER_AREA if cell.s > 4 else cv2.INTER_LANCZOS4), shift / cell.s, cc


def compose(img, rgb, det, matte=S.MATTE):
    """RGBA from generated colours on the matte and the deterministic version, which supplies the silhouette."""
    lr = img.rgba()
    alpha = det[..., 3].astype(np.float32) / 255
    if (det[..., 3] == 255).all():
        colour = rgb
    else:
        # decided on smoothed coverage: along an edge it flickers by a few levels, which would leave specks of shadow colour
        even = cv2.GaussianBlur(alpha, (0, 0), 1.5)
        solid = (cv2.erode(det[..., 3], np.ones((3, 3), np.uint8)) >= 235) & (even > 0.95)
        if not solid.any():
            solid = cv2.erode(det[..., 3], np.ones((3, 3), np.uint8)) >= 235
        # near the contour the matte shines through: continue the inner colours outwards for up to a source pixel
        near = ndimage.distance_transform_edt(~solid) <= 5 if solid.any() else np.zeros_like(solid)
        inside = border_fill(rgb, solid)
        full = np.clip((cv2.GaussianBlur(alpha, (0, 0), 0.8) - 0.62) / 0.25, 0, 1)
        w = np.where(solid, 1.0, np.where(near, full, 0.0))[..., None]
        colour = inside * w + det[..., :3].astype(np.float32) * (1 - w)
    vis = lr[..., 3].astype(np.float32) / 255
    lrgb = U.bleed(lr, 0)
    raw = U.shrink(colour.astype(np.float32))
    hr = U.back_project(colour, lrgb, 0.25, None if (vis == 1).all() else 0.02 + vis)
    hr = U.within(hr, lrgb)
    return np.dstack([(hr + 0.5).astype(np.uint8), det[..., 3]]), raw


def judge(img, raw, shift, cc):
    """Numbers for the gate, all measured before palette correction. Tone changes that a smooth curve explains are not
    errors, structure is."""
    lr = img.rgba()
    vis = lr[..., 3].astype(np.float32) / 255
    a, b = U.bleed(lr, 0), raw.astype(np.float32)
    v = vis > 0.6
    if v.sum() < 12:
        v = vis > 0.05
    # remove a global affine tone difference per channel
    c = b.copy()
    for k in range(3):
        x, y = b[..., k][v], a[..., k][v]
        g = np.clip(((x - x.mean()) * (y - y.mean())).mean() / (x.var() + 25), 0.7, 1.4)
        c[..., k] = (b[..., k] - x.mean()) * g + y.mean()
    d = np.abs(cv2.GaussianBlur(a, (0, 0), 0.7) - cv2.GaussianBlur(c, (0, 0), 0.7)).max(axis=2)
    ga, gb = S.grey(a), S.grey(c)
    mu = lambda x: cv2.GaussianBlur(x, (0, 0), 1.5)
    ma, mb = mu(ga), mu(gb)
    va, vb, cab = mu(ga * ga) - ma * ma, mu(gb * gb) - mb * mb, mu(ga * gb) - ma * mb
    # 400: in plain black fields a few levels of difference are invisible and say nothing about the structure
    ssim = ((2 * ma * mb + 400) * (2 * cab + 60)) / ((ma * ma + mb * mb + 400) * (va + vb + 60))
    tone = float(np.abs(b[v].mean(axis=0) - a[v].mean(axis=0)).max())
    return {"shift": round(shift, 3), "cc": round(cc, 3), "err": round(float(d[v].mean()), 2), "err99": round(float(np.percentile(d[v], 99)), 1),
            "ssim": round(float(ssim[v].mean()), 3), "ssim5": round(float(np.percentile(ssim[v], 5)), 3), "tone": round(tone, 1)}


def passes(m):
    if m["shift"] > 0.5 or m["stray"] > 0.03:
        return False
    return (m["err"] <= 15 or m["err"] <= 19 and m["ssim"] >= 0.92) and m["err99"] <= 66 and m["ssim"] >= 0.8 and m["ssim5"] >= 0.7 and m["tone"] <= 48
