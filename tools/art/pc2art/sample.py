"""Comparison of the GPU models with the CPU baseline: gate numbers, a hold-out test, throughput, and a sheet."""
import subprocess
import threading
import time
from collections import defaultdict
from types import SimpleNamespace

import cv2
import numpy as np

from . import assets, review, upscale
from .assets import ART

CHOICE = {
    "buildings": ["isodaten/sprites/h_bank0.spr", "isodaten/sprites/w_alt_a0.spr", "isodaten/sprites/h_kran0.spr", "isodaten/sprites/s_bigben.spr"],
    "abutting tiles": ["isodaten/sprites/h_bahnhofa0.spr", "isodaten/sprites/h_bahnhofb0.spr", "isodaten/sprites/zaun01_0.spr", "isodaten/sprites/fi_rust_gross_m_k_00.spr", "isodaten/sprites/kmauer_00_.spr"],
    "street furniture": ["isodaten/sprites/laternegr00_0.spr", "isodaten/sprites/b_palme_a.spr", "isodaten/sprites/ampel01_0.spr"],
    "with text": ["isodaten/sprites/s_ende30_l_0.spr", "isodaten/sprites/tele_engl_0.spr", "isodaten/sprites/h_hotel0.spr", "isodaten/sprites/h_kino0.spr", "isodaten/sprites/kiosk_0.spr"],
    "small icons": ["sprites/r_info__00.spr", "sprites/stimmungsicons_00.spr", "sprites/zmi_32.spr", "sprites/pb14_01.spr", "sprites/textpb01__03.spr"],
}
FRAMES = {"people": ("isodaten/anims/koch_m_big.ani", "isodaten/anims/punk_m_big.ani", "isodaten/anims/kid_w_big.ani"),
          "vehicles": ("isodaten/anims/van01a_00.ani", "isodaten/anims/polizei01a_00.ani", "isodaten/anims/lkw01a_00.ani")}
GROUND = {"lon": (1700, 900), "ber": (900, 1200), "tok": (0, 800)}


def crop(name, rgba, soft=False):
    return SimpleNamespace(name=name, stem=name, soft=soft, h=rgba.shape[0], w=rgba.shape[1], hash="", rgba=lambda: rgba.copy())


def pick():
    names, every, out = assets.by_name(), assets.images(), {}
    for g, l in CHOICE.items():
        out[g] = [names[n] for n in l if n in names]
    for g, l in FRAMES.items():
        out[g] = [i for i in every.values() if i.kind == "ani" and i.name.split("#")[0] in l and int(i.name.split("#")[1]) < 4]
    out["city ground"] = []
    for c, (x, y) in GROUND.items():
        a = names[f"backgrounds/{c}.tga"].rgba()
        out["city ground"].append(crop(f"{c} {x},{y}", a[y:y + 200, x:x + 260]))
    return out


def by_model(images, model):
    if model == "cpu":
        return [upscale.on_cpu(i) for i in images]
    masks = {k: m for k, i in enumerate(images) if (m := upscale.mask_picture(i)) is not None}
    big = upscale.esrgan([upscale.bleed(i.rgba()) for i in images], model)
    cover = dict(zip(masks, upscale.esrgan(list(masks.values())))) if masks else {}
    return [upscale.assemble(i, b, alpha=cover.get(k)) for k, (i, b) in enumerate(zip(images, big))]


def holdout(model, pictures):
    """Shrink original art to a quarter, enlarge it again, compare with the original: (PSNR, SSIM, gradient correlation)."""
    small = [upscale.shrink(p[:p.shape[0] // 4 * 4, :p.shape[1] // 4 * 4]) for p in pictures]
    images = [crop("x", np.dstack([s, np.full(s.shape[:2], 255, np.uint8)])) for s in small]
    res = []
    for p, r in zip(pictures, by_model(images, model)):
        a = p[:r.shape[0], :r.shape[1]].astype(np.float32)
        b = r[..., :3].astype(np.float32)
        ga, gb = (cv2.cvtColor(x.astype(np.uint8), cv2.COLOR_RGB2GRAY).astype(np.float32) for x in (a, b))
        mu = lambda x: cv2.GaussianBlur(x, (0, 0), 1.5)
        va, vb, c = mu(ga * ga) - mu(ga) ** 2, mu(gb * gb) - mu(gb) ** 2, mu(ga * gb) - mu(ga) * mu(gb)
        ssim = ((2 * mu(ga) * mu(gb) + 6.5) * (2 * c + 58.5) / ((mu(ga) ** 2 + mu(gb) ** 2 + 6.5) * (va + vb + 58.5))).mean()
        e = [np.hypot(cv2.Sobel(x, cv2.CV_32F, 1, 0), cv2.Sobel(x, cv2.CV_32F, 0, 1)) for x in (ga, gb)]
        res.append((10 * np.log10(255 ** 2 / ((a - b) ** 2).mean()), ssim, np.corrcoef(e[0].ravel(), e[1].ravel())[0, 1], e[1].mean() / e[0].mean()))
    return np.mean(res, axis=0)


def memory():
    return int(subprocess.check_output(["nvidia-smi", "--query-gpu=memory.used", "--format=csv,noheader,nounits"]).split()[0])


class Peak:
    def __enter__(self):
        self.base, self.top, self.stop = memory(), 0, False
        self.t = threading.Thread(target=self.watch)
        self.t.start()
        return self

    def watch(self):
        while not self.stop:
            self.top = max(self.top, memory())
            time.sleep(0.1)

    def __exit__(self, *_):
        self.stop = True
        self.t.join()


def run():
    groups = pick()
    models = ["cpu", upscale.LINE, upscale.PAINT]
    done = {m: {} for m in models}
    flat = [i for g in groups.values() for i in g]
    for m in models:
        with Peak() as p:
            t = time.time()
            for i, r in zip(flat, by_model(flat, m)):
                done[m][id(i)] = r
            t = time.time() - t
        print(f"{m}: {len(flat)} pictures, {sum(i.w * i.h for i in flat) / 1e6:.2f} Mpx in {t:.1f} s = {len(flat) / t:.1f}/s; other GPU users {p.base} MiB, peak {p.top} MiB", flush=True)
    for g, images in groups.items():
        for m in models:
            q = [upscale.examine(i, done[m][id(i)]) for i in images]
            bad = [(i.name, upscale.faults(x)) for i, x in zip(images, q) if upscale.faults(x)]
            print(f"{g:16} {m:24}", " ".join(f"{k} {np.mean([x[k] for x in q]):.3f}" for k in q[0]), f"failed {len(bad)}/{len(images)}", bad[:4], flush=True)
    names = assets.by_name()
    truth = {"city ground": [names[f"backgrounds/{c}.tga"].rgba()[y:y + 256, x:x + 256, :3] for c, (x, y) in GROUND.items()],
             "rendered city": [names[f"sprites/op_back.{c}.spr"].rgba()[100:420, 60:500, :3] for c in ("lon", "ber", "tok")]}
    for g, pics in truth.items():
        for m in models:
            print(f"hold-out {g:14} {m:24} PSNR %.2f SSIM %.3f edge correlation %.3f sharpness %.2f" % tuple(holdout(m, pics)), flush=True)
    rows = [(i.name.split("/")[-1][:40], [i.rgba()] + [done[m][id(i)] for m in models]) for g in groups.values() for i in (g if len(g) < 7 else g[::4])]
    print(review.sheet("gpu-against-cpu.png", rows, 4300))


if __name__ == "__main__":
    run()
