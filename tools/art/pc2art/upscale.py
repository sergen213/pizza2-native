"""Deterministic 4x upscaling on the GPU: Real-ESRGAN (ncnn, Vulkan) for colour and silhouette, then back-projection, so
that averaging the result down gives the original picture again. A gate checks every result; Lanczos on the CPU replaces
the ones that fail.

Tool and weights: https://github.com/xinntao/Real-ESRGAN/releases/download/v0.2.5.0/realesrgan-ncnn-vulkan-20220424-ubuntu.zip
sha256 e5aa6eb131234b87c0c51f82b89390f5e3e642b7b70f2b9bbe95b6a285a40c96, unpacked to .local/art/tools. Never shipped."""
import contextlib
import fcntl
import json
import re
import subprocess
import tempfile
import time
from pathlib import Path

import cv2
import numpy as np
from scipy import ndimage

from .assets import ART

SCALE = 4
PAD = 12
TOOL = ART / "tools/realesrgan-ncnn-vulkan"
CACHE = ART / "det"
RECORD = ART / "det.jsonl"
# LINE keeps to the source; PAINT looks sharper but draws scratches and letter-like marks into floors, paving and walls
# (review/gpu-against-cpu.png), so it only served as a template for generated art.
PAINT, LINE = "realesrgan-x4plus", "realesr-animevideov3"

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


def back_project(hr, lr, grain=0.35, weight=None, rounds=2, sigma=1.0):
    """Correct `hr` so its average equals `lr`. Differences at the source's pixel scale (noise, dithering, 5-bit banding)
    are added only by the share `grain`; wider ones (than `sigma` source pixels) completely. `weight` limits the correction to visible pixels."""
    hr = hr.astype(np.float32)
    s = hr.shape[1] // lr.shape[1]
    for _ in range(rounds):
        d = lr - shrink(hr, s)
        if weight is None:
            soft = cv2.GaussianBlur(d, (0, 0), sigma)
        else:
            w = weight[..., None] if weight.ndim == 2 else weight
            soft = cv2.GaussianBlur(d * w, (0, 0), sigma) / (cv2.GaussianBlur(np.broadcast_to(w, d.shape).astype(np.float32), (0, 0), sigma) + 1e-3)
        hr = hr + grow(soft + (d - soft) * grain, s)
    return np.clip(hr, 0, 255)


def within(hr, lr, margin=16):
    """Keep colours inside the range of the surrounding source pixels: corrections of a slightly different outline would
    otherwise show as halos."""
    k = np.ones((3, 3), np.uint8)
    s = hr.shape[1] // lr.shape[1]
    lo = grow(cv2.erode(lr, k), s, cv2.INTER_LINEAR) - margin
    hi = grow(cv2.dilate(lr, k), s, cv2.INTER_LINEAR) + margin
    return np.clip(hr, np.maximum(lo, 0), np.minimum(hi, 255))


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


BULK = False          # set by the long pass, which lets everyone else go first


@contextlib.contextmanager
def gpu():
    """One upscaler at a time: parallel runs only slow each other down. Waiting jobs hold `want` shared; the bulk pass
    needs it exclusively, so it gets the GPU only when nobody else asks."""
    with open(ART / "gpu.want", "w") as want, open(ART / "gpu.lock", "w") as lock:
        fcntl.flock(want, fcntl.LOCK_EX if BULK else fcntl.LOCK_SH)
        if BULK:
            fcntl.flock(want, fcntl.LOCK_UN)
        fcntl.flock(lock, fcntl.LOCK_EX)
        fcntl.flock(want, fcntl.LOCK_UN)
        yield


def esrgan(pictures, model=LINE, side=1500):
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
        with gpu():
            p = subprocess.run(["nice", str(TOOL), "-i", str(src), "-o", str(dst), "-n", model, "-s", "4", "-t", "200", "-m", str(ART / "tools/models"), "-f", "png"],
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


def on_cpu(img):
    """The same steps with Lanczos instead of the model; the fallback and the baseline for comparisons."""
    return assemble(img, grow(bleed(img.rgba()), SCALE, cv2.INTER_LANCZOS4), alpha=None)


def examine(img, rgba):
    """Gate numbers of a finished 4x picture. colour: mean difference to the source at its own size; ssim: structure at
    source size; shift: displacement in source pixels; stray: share of pixels far outside the colours around the
    source pixel, i.e. invented detail; cover: mean silhouette difference."""
    lr = img.rgba()
    va = lr[..., 3].astype(np.float32) / 255
    small = shrink(rgba)
    a, b = bleed(lr, 0), small[..., :3].astype(np.float32)
    v = va > 0.6 if (va > 0.6).sum() >= 12 else va > 0
    if not v.any():
        return {"colour": 0.0, "ssim": 1.0, "shift": 0.0, "stray": 0.0, "cover": 0.0}
    d = np.abs(cv2.GaussianBlur(a, (0, 0), 1) - cv2.GaussianBlur(b, (0, 0), 1)).max(axis=2)
    ga, gb = (cv2.cvtColor(np.clip(x, 0, 255).astype(np.uint8), cv2.COLOR_RGB2GRAY).astype(np.float32) for x in (a, b))
    mu = lambda x: cv2.GaussianBlur(x, (0, 0), 1.5)
    ma, mb = mu(ga), mu(gb)
    ssim = ((2 * ma * mb + 40) * (2 * (mu(ga * gb) - ma * mb) + 60)) / ((ma * ma + mb * mb + 40) * (mu(ga * ga) - ma * ma + mu(gb * gb) - mb * mb + 60))
    shift = 0.0
    if v.sum() >= 100 and ga[v].std() > 8 and min(ga.shape) >= 8:
        # least squares over the gradients (Lucas-Kanade)
        inner = cv2.erode(v.astype(np.uint8), np.ones((3, 3), np.uint8), borderValue=0) > 0
        if inner.sum() >= 40:
            sa, sb = cv2.GaussianBlur(ga, (0, 0), 0.8), cv2.GaussianBlur(gb, (0, 0), 0.8)
            g = np.stack([cv2.Sobel(sa, cv2.CV_32F, 1, 0, scale=0.125)[inner], cv2.Sobel(sa, cv2.CV_32F, 0, 1, scale=0.125)[inner]], 1).astype(np.float64)
            n = g.T @ g
            if np.linalg.eigvalsh(n)[0] > 1.0 * len(g):
                shift = float(np.abs(np.linalg.solve(n, g.T @ (sb - sa)[inner])).max())
    k = np.ones((5, 5), np.uint8)
    lo, hi = grow(cv2.erode(a, k), SCALE, cv2.INTER_NEAREST) - 48, grow(cv2.dilate(a, k), SCALE, cv2.INTER_NEAREST) + 48
    x = rgba[..., :3].astype(np.float32)
    stray = ((x < lo) | (x > hi)).any(axis=2)[rgba[..., 3] > 128]
    return {"colour": round(float(d[v].mean()), 2), "ssim": round(float(ssim[v].mean()), 3), "shift": round(shift, 3),
            "stray": round(float(stray.mean()) if stray.size else 0.0, 4), "cover": round(float(np.abs(va - small[..., 3].astype(np.float32) / 255).mean()), 4)}


LIMITS = {"colour": 6.0, "ssim": 0.85, "shift": 0.2, "stray": 0.02, "cover": 0.06}


def faults(m):
    return [k for k, limit in LIMITS.items() if (m[k] < limit if k == "ssim" else m[k] > limit)]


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


def note(img, model, m, bad):
    with open(RECORD, "a") as f:
        f.write(json.dumps({"hash": img.hash, "name": img.name, "model": model, "faults": bad, **m}) + "\n")


def settle(img, rgba, model):
    """Store the result if it passes the gate, the CPU version otherwise. A fault that the CPU version shows as well comes
    from the measurement (posts a pixel wide have no reliable shift), not from the model."""
    m = examine(img, rgba)
    bad = faults(m)
    if bad:
        control = faults(examine(img, on_cpu(img)))
        bad = [k for k in bad if k not in control]
    note(img, "cpu" if bad else model, m, bad)
    write(cached(img.hash), on_cpu(img) if bad else rgba)
    return bad


def deterministic(images, batch_pixels=2_500_000, log=print):
    """Fill the cache for all given pictures; already finished ones are skipped."""
    todo = [i for i in images if not cached(i.hash).exists()]
    n = failed = 0
    start = time.time()
    while n < len(todo):
        batch, pixels = [], 0
        while n < len(todo) and (not batch or pixels < batch_pixels) and len(batch) < 1500:
            batch.append(todo[n])
            pixels += (todo[n].w + 2 * PAD) * (todo[n].h + 2 * PAD)
            n += 1
        masks = {i: m for i, img in enumerate(batch) if (m := mask_picture(img)) is not None}
        big = esrgan([bleed(i.rgba()) for i in batch])
        cover = dict(zip(masks, esrgan(list(masks.values())))) if masks else {}
        failed += sum(bool(settle(img, assemble(img, big[i], alpha=cover.get(i)), LINE)) for i, img in enumerate(batch))
        log(f"{time.strftime('%H:%M:%S')} upscaled {n}/{len(todo)}, {n / (time.time() - start):.1f}/s, {failed} on the CPU", flush=True)


def recheck(images):
    """Gate over results that already exist; the ones that fail are made again."""
    again = []
    for i in images:
        if cached(i.hash).exists():
            m = examine(i, read(cached(i.hash)))
            bad = faults(m)
            if bad and set(bad) - set(faults(examine(i, on_cpu(i)))):
                again.append(i)
                cached(i.hash).unlink()
                print(f"redo {i.name}: {bad} {m}", flush=True)
            else:
                note(i, "kept", m, bad)
    deterministic(again)
    return len(again)
