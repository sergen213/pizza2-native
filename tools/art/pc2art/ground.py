"""City ground pictures, 4096x2048 to 8192x4096, in overlapping blocks."""
import cv2
import numpy as np

from . import assets, upscale
from .assets import ART

OUT = ART / "ground"
BLOCK, LAP, S = 1024, 24, 2


def path(img):
    return OUT / f"{img.hash}.png"


def enlarge(img):
    src = img.rgba()[..., :3]
    h, w = src.shape[:2]
    p = np.pad(src, ((LAP, LAP), (LAP, LAP), (0, 0)), mode="edge")
    out = np.empty((h * S, w * S, 3), np.uint8)
    for y in range(0, h, BLOCK):
        for x in range(0, w, BLOCK):
            part = p[y:y + BLOCK + 2 * LAP, x:x + BLOCK + 2 * LAP].astype(np.float32)
            big = upscale.esrgan([part])[0]
            big = cv2.resize(big, (part.shape[1] * S, part.shape[0] * S), interpolation=cv2.INTER_AREA)
            # half of the pixel-scale grain stays: asphalt and grass are noise by design
            big = upscale.back_project(big, part, 0.5)[LAP * S:-LAP * S, LAP * S:-LAP * S]
            out[y * S:(y + BLOCK) * S, x * S:(x + BLOCK) * S] = (big + 0.5).astype(np.uint8)
    return out


def run():
    OUT.mkdir(exist_ok=True)
    for img in assets.images().values():
        if img.name.startswith("backgrounds/") and not path(img).exists():
            rgb = enlarge(img)
            tmp = path(img).with_name("." + path(img).name)
            cv2.imwrite(str(tmp), rgb[..., ::-1], [cv2.IMWRITE_PNG_COMPRESSION, 6])
            tmp.rename(path(img))
            print(img.name, flush=True)
