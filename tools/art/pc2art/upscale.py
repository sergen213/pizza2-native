"""Deterministic 4x upscaling: Real-ESRGAN (ncnn) for colour, contour-preserving reconstruction for the silhouette, then
back-projection, so that averaging the result down gives the original picture again."""
import re
import subprocess
import tempfile
from pathlib import Path

import cv2
import numpy as np
from scipy import ndimage

from .assets import ART

SCALE = 4
PAD = 12
TOOL = ART / "tools/realesrgan-ncnn-vulkan"
CACHE = ART / "det"

# Parts of one object that the engine draws edge to edge. Their contours are widened by a fraction of a pixel, so two
# anti-aliased edges on the same line leave no gap.
ABUTTING = re.compile(r"^(fi_|filiale_|kmauer|zaun|modul|bodenmodul|h_bahnhof|h_knast|h_stadion|h_stadtver|trennwand|ruinemauer|"
                      r"s_(berlin|bigben|madrid|moskau|newyork|paris|rio|rom|sydney|tokio)|x[abc]_|steg_|tresen|kueche)", re.I)


def bleed(rgba, pad=PAD):
    """RGB float image with transparent pixels filled from the nearest visible one, extended by `pad` on every side."""
    a = np.pad(rgba, ((pad, pad), (pad, pad), (0, 0)), mode="edge")
    hole = a[..., 3] == 0
    if hole.all():
        return a[..., :3].astype(np.float32)
    if hole.any():
        i = ndimage.distance_transform_edt(hole, return_distances=False, return_indices=True)
        a = a[i[0], i[1]]
    return a[..., :3].astype(np.float32)


def shrink(x, s=SCALE):
    return cv2.resize(x, (x.shape[1] // s, x.shape[0] // s), interpolation=cv2.INTER_AREA)


def grow(x, s=SCALE, how=cv2.INTER_CUBIC):
    return cv2.resize(x, (x.shape[1] * s, x.shape[0] * s), interpolation=how)


def back_project(hr, lr, grain=0.35, weight=None, rounds=2):
    """Correct `hr` so its average equals `lr`. Differences at the source's pixel scale (noise, dithering, 5-bit banding)
    are added only by the share `grain`; wider ones completely. `weight` limits the correction to visible pixels."""
    hr = hr.astype(np.float32)
    s = hr.shape[1] // lr.shape[1]
    for _ in range(rounds):
        d = lr - shrink(hr, s)
        if weight is None:
            soft = cv2.GaussianBlur(d, (0, 0), 1.0)
        else:
            w = weight[..., None] if weight.ndim == 2 else weight
            soft = cv2.GaussianBlur(d * w, (0, 0), 1.0) / (cv2.GaussianBlur(np.broadcast_to(w, d.shape).astype(np.float32), (0, 0), 1.0) + 1e-3)
        hr = hr + grow(soft + (d - soft) * grain, s)
    return np.clip(hr, 0, 255)


def alpha4(alpha, soft, abutting=False, s=SCALE, big=None):
    """Coverage at `s` times the size, from the mask upscaled by the line-art model (`big`, with PAD border). Values stay
    within the original pixel's neighbourhood; one-bit masks get an edge about one output pixel wide."""
    if (alpha == 255).all():
        return np.full((alpha.shape[0] * s, alpha.shape[1] * s), 255, np.uint8)
    p = np.pad(alpha, 4, mode="edge").astype(np.float32) / 255
    if big is None:
        up = grow(p, s)
    else:
        c = (PAD - 4) * s
        up = big[c:-c, c:-c].astype(np.float32).mean(axis=2) / 255
    for share in (1, 1, 1) if soft else (0.4,):       # full correction would bring the pixel steps back
        up = np.clip(up + share * grow(p - shrink(up, s), s), 0, 1)
    if not soft:
        up = (up - 0.5) * 1.6 + (0.9 if abutting else 0.5)
    near = np.ones((3, 3), np.uint8)
    up[grow(cv2.dilate(p, near), s, cv2.INTER_NEAREST) == 0] = 0
    up[grow(cv2.erode(p, near), s, cv2.INTER_NEAREST) == 1] = 1
    up = np.clip(up, 0, 1)[4 * s:-4 * s, 4 * s:-4 * s]
    return (up * 255 + 0.5).astype(np.uint8)


def esrgan(pictures, model="realesrgan-x4plus", side=1500):
    """4x of many small BGR/RGB pictures, packed into sheets because starting the tool costs more than the work."""
    todo = sorted(range(len(pictures)), key=lambda i: -pictures[i].shape[0])
    sheets, places = [], {}
    x = y = row = 0
    size = [0, 0]

    def close():
        if size[0]:
            sheets.append((size[1], size[0]))
    for i in todo:
        h, w = pictures[i].shape[:2]
        if x + w > max(side, w) and x:
            x, y, row = 0, y + row, 0
        if y + h > max(side, h) and (x or y):
            close()
            x = y = row = 0
            size[:] = [0, 0]
        places[i] = (len(sheets), x, y)
        x, row = x + w, max(row, h)
        size[:] = [max(size[0], x), max(size[1], y + row)]
    close()
    canvas = [np.zeros((h, w, 3), np.uint8) for h, w in sheets]
    for i, (n, x, y) in places.items():
        h, w = pictures[i].shape[:2]
        canvas[n][y:y + h, x:x + w] = np.clip(pictures[i] + 0.5, 0, 255).astype(np.uint8)
    with tempfile.TemporaryDirectory(dir=ART) as t:
        src, dst = Path(t) / "in", Path(t) / "out"
        src.mkdir(), dst.mkdir()
        for n, c in enumerate(canvas):
            cv2.imwrite(str(src / f"{n:05}.png"), c, [cv2.IMWRITE_PNG_COMPRESSION, 1])
        p = subprocess.run(["nice", str(TOOL), "-i", str(src), "-o", str(dst), "-n", model, "-s", "4", "-m", str(ART / "tools/models"), "-f", "png"],
                           capture_output=True, text=True)
        big = [cv2.imread(str(dst / f"{n:05}.png")) for n in range(len(canvas))]
        if any(b is None for b in big):
            raise RuntimeError("upscaler failed: " + p.stderr[-500:])
    return [big[places[i][0]][places[i][2] * 4:(places[i][2] + pictures[i].shape[0]) * 4,
                              places[i][1] * 4:(places[i][1] + pictures[i].shape[1]) * 4] for i in range(len(pictures))]


def assemble(img, colour, rgba=None, grain=0.35, alpha=None):
    """Final RGBA from an upscaled, bled colour picture that still has its PAD border; `alpha` is the finished mask or
    the upscaled one with its border."""
    rgba = img.rgba() if rgba is None else rgba
    lr = bleed(rgba)
    s = colour.shape[1] // lr.shape[1]
    w = np.pad(rgba[..., 3], PAD, mode="edge").astype(np.float32) / 255
    hr = back_project(colour, lr, grain, None if (rgba[..., 3] == 255).all() else 0.02 + w)
    hr = hr[PAD * s:-PAD * s, PAD * s:-PAD * s]
    if alpha is None or alpha.ndim == 3:
        alpha = alpha4(rgba[..., 3], img.soft, bool(ABUTTING.match(img.stem)), s, alpha)
    return np.dstack([(hr + 0.5).astype(np.uint8), alpha])


def mask_picture(img):
    """The coverage as a picture for the upscaler, None for rectangles."""
    a = img.rgba()[..., 3]
    if (a == 255).all():
        return None
    return np.repeat(np.pad(a, PAD, mode="edge")[..., None], 3, axis=2).astype(np.float32)


def cached(h):
    return CACHE / h[:2] / f"{h}.png"


def write(path, rgba):
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_name("." + path.name)
    cv2.imwrite(str(tmp), cv2.cvtColor(rgba, cv2.COLOR_RGBA2BGRA), [cv2.IMWRITE_PNG_COMPRESSION, 6])
    tmp.rename(path)


def read(path):
    a = cv2.imread(str(path), cv2.IMREAD_UNCHANGED)
    return None if a is None else cv2.cvtColor(a, cv2.COLOR_BGRA2RGBA if a.shape[2] == 4 else cv2.COLOR_BGR2RGBA)


def deterministic(images, batch_pixels=6_000_000, log=print):
    """Fill the cache for all given pictures; already finished ones are skipped."""
    todo = [i for i in images if not cached(i.hash).exists()]
    n = 0
    while n < len(todo):
        batch, pixels = [], 0
        while n < len(todo) and (not batch or pixels < batch_pixels):
            batch.append(todo[n])
            pixels += (todo[n].w + 2 * PAD) * (todo[n].h + 2 * PAD)
            n += 1
        masks = {i: m for i, img in enumerate(batch) if (m := mask_picture(img)) is not None}
        big = esrgan([bleed(i.rgba()) for i in batch])
        cover = dict(zip(masks, esrgan(list(masks.values()), "realesr-animevideov3"))) if masks else {}
        for i, img in enumerate(batch):
            write(cached(img.hash), assemble(img, big[i], alpha=cover.get(i)))
        log(f"deterministic: {n}/{len(todo)}", flush=True)
