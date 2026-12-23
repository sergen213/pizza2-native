"""Before/after sheets: source (pixels enlarged), deterministic, generated."""
import cv2
import numpy as np

from .assets import ART

OUT = ART / "review"


def on(rgba, bg=(196, 180, 156)):
    a = rgba[..., 3:].astype(np.float32) / 255
    return (rgba[..., :3] * a + np.array(bg, np.float32) * (1 - a)).astype(np.uint8)


def sheet(path, rows, width=2400, label=True, zoom=1.0):
    """rows: (text, [rgba, ...]) at equal size; pictures of one row stand side by side."""
    tiles = []
    for text, pics in rows:
        h, w = [round(x * zoom) for x in pics[-1].shape[:2]]
        t = np.hstack([cv2.resize(on(p), (w, h), interpolation=cv2.INTER_NEAREST if p.shape[0] < h else cv2.INTER_AREA) for p in pics])
        t = np.pad(t, ((0, 18 if label else 0), (0, max(0, 8 * len(text) - t.shape[1])), (0, 0)), constant_values=60)
        if label:
            cv2.putText(t, text, (2, t.shape[0] - 5), cv2.FONT_HERSHEY_SIMPLEX, 0.42, (255, 255, 255), 1, cv2.LINE_AA)
        tiles.append(t)
    x = y = row = 0
    place = []
    for t in tiles:
        if x + t.shape[1] > width and x:
            x, y, row = 0, y + row + 8, 0
        place.append((x, y))
        x, row = x + t.shape[1] + 10, max(row, t.shape[0])
    c = np.full((y + row, max(width, max(t.shape[1] for t in tiles)), 3), 60, np.uint8)
    for t, (x, y) in zip(tiles, place):
        c[y:y + t.shape[0], x:x + t.shape[1]] = t
    path = OUT / path
    path.parent.mkdir(parents=True, exist_ok=True)
    cv2.imwrite(str(path), c[..., ::-1])
    return path
