"""States and colour variants of one drawing. Only one member is generated; the others take its detail through a local
linear colour map, so a button does not change shape when it is pressed."""
import re
from collections import defaultdict

import cv2
import numpy as np

from . import upscale as U


def _box(x, r):
    return cv2.blur(x, (2 * r + 1, 2 * r + 1), borderType=cv2.BORDER_REFLECT)


def local_map(guide, target, weight, r=2, eps=60.0):
    """Per-pixel affine colour map (h, w, 3 out, 4 in) with target ~ map(guide), least squares in windows."""
    w = np.maximum(weight, 1e-3)
    n = _box(w, r)
    mg = np.dstack([_box(guide[..., k] * w, r) / n for k in range(3)])
    mt = np.dstack([_box(target[..., k] * w, r) / n for k in range(3)])
    cov = np.empty(guide.shape[:2] + (3, 3), np.float32)
    mix = np.empty(guide.shape[:2] + (3, 3), np.float32)
    for i in range(3):
        for j in range(3):
            cov[..., i, j] = _box(guide[..., i] * guide[..., j] * w, r) / n - mg[..., i] * mg[..., j] + (eps if i == j else 0)
            mix[..., i, j] = _box(guide[..., i] * target[..., j] * w, r) / n - mg[..., i] * mt[..., j]
    a = np.linalg.solve(cov, mix)                                       # guide channel, target channel
    b = mt - np.einsum("hwi,hwij->hwj", mg, a)
    m = np.concatenate([a, b[..., None, :]], axis=2).reshape(guide.shape[:2] + (12,))
    m = np.dstack([_box(m[..., k] * w, 1) / _box(w, 1) for k in range(12)])
    return m


def apply_map(m, guide):
    m = m.reshape(m.shape[:2] + (4, 3))
    return np.einsum("hwi,hwij->hwj", guide, m[..., :3, :]) + m[..., 3, :]


def mapped(guide_img, target_img):
    """(map, fit error mean, 99th percentile) between two pictures of equal size, None if they cannot be the same drawing."""
    ga, ta = guide_img.rgba(), target_img.rgba()
    if ga.shape != ta.shape:
        return None
    va, vb = ga[..., 3].astype(np.float32) / 255, ta[..., 3].astype(np.float32) / 255
    if np.abs(va - vb).mean() > 0.03 or min(ga.shape[:2]) < 5:
        return None
    g, t = U.bleed(ga, 0), U.bleed(ta, 0)
    w = np.minimum(va, vb)
    m = local_map(g, t, w)
    d = np.abs(apply_map(m, g) - t).max(axis=2)
    v = w > 0.5
    if v.sum() < 12:
        return None
    return m, float(d[v].mean()), float(np.percentile(d[v], 99))


def transfer(m, guide_hr, target_img, det):
    """The target's RGBA with the guide's high-resolution detail."""
    g = guide_hr[..., :3].astype(np.float32)
    s = g.shape[1] // m.shape[1]
    big = cv2.resize(m.reshape(m.shape[0], m.shape[1], 12)[..., :4], (g.shape[1], g.shape[0]), interpolation=cv2.INTER_LINEAR)
    big = np.dstack([big] + [cv2.resize(m[..., k:k + 4], (g.shape[1], g.shape[0]), interpolation=cv2.INTER_LINEAR) for k in (4, 8)])
    hr = np.clip(apply_map(big, g), 0, 255)
    ta = target_img.rgba()
    vis = ta[..., 3].astype(np.float32) / 255
    hr = U.back_project(hr, U.bleed(ta, 0), 0.25, None if (vis == 1).all() else 0.02 + vis)
    assert s * m.shape[1] == g.shape[1]
    return np.dstack([(hr + 0.5).astype(np.uint8), det[..., 3]])


def groups(images, limit=(7.0, 36.0)):
    """[(master, [(variant, map), ...])]. Only pictures of equal size and related names are compared."""
    pools = defaultdict(list)
    for i in images:
        stem = re.sub(r"(_[a-h])?(_\d+|\d+)*$", "", i.stem)
        stem = re.sub(r"\d+", "#", stem)
        pools[(i.name.rsplit("/", 1)[0], stem, i.w, i.h)].append(i)
    out = []
    for pool in pools.values():
        masters = []
        for i in pool:
            best = None
            for k, (m, members) in enumerate(masters):
                fit = mapped(m, i)
                if fit and fit[1] <= limit[0] and fit[2] <= limit[1] and (best is None or fit[1] < best[1]):
                    best = (k, fit[1], fit[0])
            if best:
                masters[best[0]][1].append((i, best[2]))
            else:
                masters.append((i, []))
        out += masters
    return out
