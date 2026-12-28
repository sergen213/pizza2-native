"""The names on the awnings of the shops. On the small awnings of w_buere the letters of the original are three pixels wide, and Kandinsky reads some of
them wrong: FKISCHKAUF. They get the word that it read right on a large awning of the same shop. The boards at the docks are nowhere large enough,
so their three lines are lettered anew."""
import re

import cv2
import numpy as np

from . import upscale as U

S = U.SCALE
HEIGHT = 13
# The upper left corner of the cloth and its width, in pixels of the original, by house, view and wall.
CLOTH = {("buer", 0, "R"): (66.6, 155.2, 92), ("buer", 1, "L"): (8.6, 109.8, 90), ("buer", 3, "L"): (8.6, 109.8, 90),
         ("buere", 0, "L"): (7.1, 109.6, 72), ("buere", 0, "R"): (85, 145.5, 73), ("buere", 1, "R"): (60.4, 155.4, 71), ("buere", 3, "L"): (7.1, 118.6, 73)}
# By shop: how often the word stands on an awning, and its parts: the house, its wall, the first and last column on the cloth made level.
WORDS = {"ger": (1, ("w_buer_ger0", "R", 20, 69)), "fra": (2, ("w_buer_fra0", "R", 47, 84)), "nob": (2, ("w_buer_nob0", "R", 47, 84)),
         "usa": (2, ("w_buer_usa1", "L", 3, 11.75), ("w_buer_usa0", "R", 54.75, 88))}
ALSO = {"w_buer_fra1", "w_buer_fra3", "w_buer_nob1", "w_buer_nob3"}

# The upper left corner of the lettering on the boards; the lines are 4.1 pixels apart: text and width.
BOARDS = {"h_docka2": (30.7, 102.35, "L"), "h_docka3": (108, 109, "R"), "h_dockb2": (12.9, 74.85, "L"), "h_dockb3": (107.8, 92.5, "R")}
LINES = ("CONTAINER", 24.6), ("CARGO", 15.6), ("INTERNATIONAL", 34.7)


def of(name):
    """[(shop, wall)] whose word is replaced."""
    if name in BOARDS:
        return [(None, BOARDS[name][2])]
    m = re.fullmatch(r"w_(buere?)_(ger|fra|nob|usa)([0-3])", name)
    if not m or m[1] == "buer" and name not in ALSO:
        return []
    return [(m[2], wall) for house, view, wall in CLOTH if (house, view) == (m[1], int(m[3]))]


def _level(name, wall, scale):
    """2x3 matrix from the cloth made a rectangle at S times the size to a picture at `scale`, and the rectangle's size."""
    down = 0.5 if wall == "L" else -0.5
    if name in BOARDS:
        x, y, w, lean = *BOARDS[name][:2], 36, 0
    else:
        house, view = re.fullmatch(r"w_(buere?)_...(\d)", name).groups()
        x, y, w = CLOTH[house, int(view), wall]
        lean = -1.16 * down
    k = scale / S
    return np.array([[k, k * lean, x * scale], [k * down, k * (1 + down * lean), y * scale]], np.float32), (w * S, HEIGHT * S)


def _cloth(rgba, name, wall):
    m, size = _level(name, wall, S if rgba.shape[0] > 400 else 1)
    return cv2.warpAffine(U.bleed(rgba, 0), m, size, flags=cv2.INTER_CUBIC | cv2.WARP_INVERSE_MAP, borderMode=cv2.BORDER_REPLICATE)


def _bare(cloth):
    """The cloth without its letters, which are brighter."""
    row = np.ones((1, 15 * S + 1), np.uint8)
    soft = cv2.GaussianBlur(cloth, (0, 0), 1.5)
    return cv2.GaussianBlur(np.dstack([cv2.morphologyEx(soft[..., i], cv2.MORPH_OPEN, row, borderType=cv2.BORDER_REPLICATE) for i in range(3)]), (0, 0), sigmaX=12, sigmaY=0.6)


def _letters(cloth):
    """How much of each pixel is letter."""
    light = np.maximum((cloth - _bare(cloth)).mean(2), 0)
    return np.clip(light / np.percentile(light, 97), 0, 1).astype(np.float32)


def _places(word, cloth, count):
    """Where the original word stands on the original cloth: [(match, left, top, width, height)]."""
    out, w = [], cloth.shape[1]
    for half in range(count):
        part = cloth[:, half * w // count:(half + 1) * w // count]
        best = (-1,)
        for sx in np.arange(0.7, 1.06, 0.01):
            for sy in np.arange(0.9, 1.11, 0.05):
                t = cv2.resize(word, None, fx=sx, fy=sy, interpolation=cv2.INTER_AREA)[:part.shape[0]]
                if t.shape[1] <= part.shape[1]:
                    _, match, _, (x, y) = cv2.minMaxLoc(cv2.matchTemplate(part, t, cv2.TM_CCOEFF_NORMED))
                    best = max(best, (match, x + half * w // count, y, t.shape[1], int(round(word.shape[0] * sy))))
        out.append(best)
    return out


def _written():
    """The lines of a board as letters, at S times the size."""
    c = np.zeros((HEIGHT * S, 36 * S), np.float32)
    for n, (text, width) in enumerate(LINES):
        (w, h), below = cv2.getTextSize(text, cv2.FONT_HERSHEY_SIMPLEX, 2, 6)
        a = np.zeros((h + 16, w + 8), np.uint8)
        cv2.putText(a, text, (4, h + 8), cv2.FONT_HERSHEY_SIMPLEX, 2, 255, 6, cv2.LINE_AA)
        a = a[:, np.flatnonzero(a.any(0))[0]:np.flatnonzero(a.any(0))[-1] + 1]
        a = a[np.flatnonzero(a.any(1))[0]:np.flatnonzero(a.any(1))[-1] + 1]
        a = cv2.resize(a, (int(width * S), int(3.4 * S)), interpolation=cv2.INTER_AREA)
        top = int((0.2 + 4.1 * n) * S)
        c[top:top + a.shape[0], S // 2:S // 2 + a.shape[1]] = a / 255
    return c


def write(d, source):
    """The redrawn picture of drawing `d` with the right words. `source` gives the drawing of a name. Returns (rgba, how well the words match)."""
    big, found = U.read(d.file("redrawn")).astype(np.float32), []
    for shop, wall in of(d.name):
        cloth = _cloth(big, d.name, wall)
        inside = np.zeros(cloth.shape[:2], np.float32)
        if shop:
            count, *parts = WORDS[shop]
            whole = lambda picture: np.hstack([_letters(_cloth(picture(source(n)), n, w))[S:12 * S, int(a * S):int(b * S)] for n, w, a, b in parts])
            word, bare, old = whole(lambda s: U.read(s.file("redrawn"))), _bare(cloth), _letters(cloth)
            new = np.zeros_like(old)
            for match, x, y, w, h in _places(whole(lambda s: s.day), _letters(_cloth(d.day, d.name, wall)), count):
                new[y:y + h, x:x + w] = np.maximum(new[y:y + h, x:x + w], cv2.resize(word, (w, h), interpolation=cv2.INTER_AREA)[:new.shape[0] - y])
                found.append((round(match, 2), round(w / word.shape[1], 2)))
            inside[S:-2 * S, 3 * S:-3 * S] = 1
            new = np.clip((new - 0.06) / 0.88, 0, 1)
        else:                                       # dark on light
            bare, old, new = 255 - _bare(255 - cloth), _letters(255 - cloth), _written()
            inside[2:-2, 2:-2] = 1
        change = np.median((cloth - bare)[old > 0.9], axis=0)
        # only where a letter was or comes
        here = cv2.GaussianBlur(cv2.dilate(np.maximum(old * inside > 0.25, new > 0.05).astype(np.float32), np.ones((5, 5), np.uint8)), (0, 0), 1)
        m, _ = _level(d.name, wall, S)
        back = lambda a: cv2.warpAffine(a, m, big.shape[1::-1], flags=cv2.INTER_LINEAR)
        big[..., :3] = big[..., :3] * (1 - back(here)[..., None]) + back((bare + change * new[..., None]) * here[..., None])
    return np.clip(big + 0.5, 0, 255).astype(np.uint8), found
