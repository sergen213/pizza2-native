#!/usr/bin/env python3
"""Refuses a package that contains anything except this project's own files and reviewed runtime libraries.

    content_gate.py [--art] [--originals DIR] APPDIR|IMAGE.AppImage
    content_gate.py --write-hashes DIR          refresh original-files.sha256 from an extracted game

The licence texts and the source list for the bundled libraries must be complete.

A file must pass every rule: its path is on the allow list, its content matches its type (ELF, text, icon), it is not
an original game file (SHA-256), its extension is not a game or media format, and it is below the size limits.
With --art an art pack may be present: its index, PNG, .bc7 and .bc1 files and the notice that says what they are, nothing else.
original-files.sha256 holds only hashes, so CI can check without owning the game. With --originals (an extracted
game) the project's executables are also searched for embedded pieces of those files.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
HASHES = HERE / "original-files.sha256"
APP_ID = "io.github.sergen213.Pizza2Native"
MAX_FILE = 48 << 20
MAX_SIDE = 16384                    # of a picture, as in src/formats/blocks.cpp
MAX_TOTAL = 320 << 20
MAX_TOTAL_WITH_ART = 1200 << 20     # docs/packaging.md
ART = "usr/share/pizza2-native/art/"
ART_MAGIC = {".png": b"\x89PNG\r\n\x1a\n", ".bc7": b"PC2-BC7\n", ".bc1": b"PC2-BC1\n"}   # src/formats/blocks.h
ART_NOTICE = HERE / "licences/art-notice.txt"

# path pattern -> kind of content
ALLOWED = [(re.compile(p), kind) for p, kind in [
    (r"AppRun", "script"),
    (r"usr/bin/(pizza2-native|pizza2-launcher|innoextract)", "elf"),
    (r"usr/bin/qt\.conf", "text"),
    (r"usr/lib/[A-Za-z0-9_+.-]+\.so(\.[0-9]+)*", "elf"),
    (r"usr/lib/qt6/plugins/[a-z-]+/[A-Za-z0-9_-]+\.so", "elf"),
    (r"(usr/share/applications/)?pizza2-native\.desktop", "text"),
    (rf"usr/share/metainfo/{re.escape(APP_ID)}\.(metainfo|appdata)\.xml", "text"),
    (r"(\.DirIcon|pizza2-native\.(svg|png)|usr/share/icons/hicolor/[a-z0-9]+/apps/pizza2-native\.(svg|png))", "icon"),
    (r"usr/share/licenses/[A-Za-z0-9_+./-]+", "text"),
    (r"usr/share/doc/pizza2-native/[A-Za-z0-9_-]+\.(md|txt|json)", "text"),
]]
GAME_EXTENSIONS = frozenset(
    ".exe .dll .bin .pak .spr .ani .fnt .tab .iso .idx .pix .piz .ldf .sty .dat .db .ver .hashdb .info .cab .msi .zip .7z .rar"
    " .bik .smk .avi .mpg .wav .ogg .mp3 .mid .tga .pcx .bmp .jpg .jpeg .gif .webp .dds .ktx .ttf .otf .reg .dmp .sav".split())


def sha256(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def known_hashes():
    return set(HASHES.read_text().split()) if HASHES.is_file() else set()

def originals_in(directory):
    return sorted(p for p in directory.rglob("*") if p.is_file() and not p.is_symlink() and p.stat().st_size)


def content_error(data, kind):
    if kind == "elf":
        if data[:6] != b"\x7fELF\x02\x01" or data[18:20] != b"\x3e\x00":
            return "not an x86-64 ELF file"
    elif kind == "icon":
        if len(data) > 512 << 10:
            return "icon larger than 512 KiB"
        if data[:8] != b"\x89PNG\r\n\x1a\n" and data != (HERE / "icon/pizza2-native.svg").read_bytes():
            return "not the project icon"
    else:
        if len(data) > 2 << 20 or b"\0" in data:
            return "not a text file"
    return None


def embedded_error(path, samples):
    """Looks for a 32-bit Windows program, a Bink movie or a piece of an original file inside one of our programs."""
    data = path.read_bytes()
    at = data.find(b"MZ")
    while at >= 0:
        header = int.from_bytes(data[at + 60:at + 64], "little")
        if 64 <= header < 4096 and data[at + header:at + header + 6] == b"PE\0\0\x4c\x01":
            return f"contains a 32-bit Windows program at offset {at:#x}"
        at = data.find(b"MZ", at + 1)
    for magic in (b"BIKf", b"BIKg", b"BIKh", b"BIKi"):
        at = data.find(magic)
        while at >= 0:
            size, frames = (int.from_bytes(data[at + o:at + o + 4], "little") for o in (4, 8))
            if 0 < frames < 100000 and 1024 < size <= len(data) - at:
                return f"contains a Bink movie at offset {at:#x}"
            at = data.find(magic, at + 1)
    for name, sample in samples:
        if sample in data:
            return f"contains data from the original file {name}"
    return None


def fingerprints(originals):
    """Up to eight varied 64-byte samples from every original, spread over the file."""
    result = []
    for path in originals:
        size = path.stat().st_size
        with path.open("rb") as f:
            for part in range(8 if size >= 1 << 16 else 1):
                f.seek(size * (2 * part + 1) // 16 if size >= 1 << 16 else size // 3)
                block = f.read(8192)
                windows = (block[i:i + 64] for i in range(0, max(len(block) - 63, 0), 32))
                best = max(windows, key=lambda w: len(set(w)), default=b"")
                if len(set(best)) >= 16:
                    result.append((path.name, best))
    return result


def licence_errors(root):
    """Every licence text that a notice refers to must be in the package, and every library must be named."""
    notices = root / "usr/share/licenses"
    texts = [p.read_text(errors="replace") for p in notices.rglob("*") if p.is_file()] if notices.is_dir() else []
    names = {n for t in texts for n in re.findall(r"/usr/share/common-licenses/([A-Za-z0-9+-]+(?:\.[0-9]+)*)", t)}
    problems = [f"licence text {n} is referred to but missing" for n in sorted(names) if not (notices / "common" / n).is_file()]
    listing = root / "usr/share/doc/pizza2-native/bundled-libraries.json"
    if listing.is_file():
        packages = json.loads(listing.read_text())["packages"]
        problems += [f"{name}: licence is not named" for name, entry in packages.items() if not entry.get("licence") or "see " in entry["licence"]]
        named = {f for entry in packages.values() for f in entry["files"]}
        problems += [f"{p.relative_to(root)}: not in bundled-libraries.json" for p in sorted((root / "usr/lib").rglob("*.so*"))
                     if p.relative_to(root).as_posix() not in named]
        if not (listing.parent / "SOURCES.md").is_file():
            problems.append("SOURCES.md is missing")
    elif (root / "usr/lib").is_dir():
        problems.append("bundled-libraries.json is missing")
    return problems


def art_error(name, data):
    """An art pack holds the pictures of ART_MAGIC, one JSON index and the notice. Also for the separate file, make-art-pack.py."""
    if name == "NOTICE.txt":
        return None if data == ART_NOTICE.read_bytes() else "not the project's notice"
    if name == "index.json":
        return content_error(data, "text")
    suffix = PurePosixPath(name).suffix
    if data[:8] != ART_MAGIC.get(suffix):
        return "only PNG, .bc7 and .bc1 files belong into an art pack"
    return None if suffix == ".png" else blocks_error(data[:34], 16 if suffix == ".bc7" else 8)


def blocks_error(head, block):
    """The start of a .bc7 or .bc1 file: a possible size, then a zstd frame that announces exactly the levels of that size."""
    width, height = (int.from_bytes(head[at:at + 4], "little") for at in (8, 12))
    if not (0 < width <= MAX_SIDE and 0 < height <= MAX_SIDE):
        return f"impossible size {width}x{height}"
    if head[16:20] != b"\x28\xb5\x2f\xfd" or len(head) < 21:
        return "no zstd frame after the size"
    flags = head[20]
    single, dictionary = flags >> 5 & 1, (0, 1, 2, 4)[flags & 3]
    bytes_of_size = (single, 2, 4, 8)[flags >> 6]
    at = 21 + (1 - single) + dictionary
    if flags & 8 or not bytes_of_size or len(head) < at + bytes_of_size:
        return "the zstd frame does not tell its size"
    announced = int.from_bytes(head[at:at + bytes_of_size], "little") + (256 if bytes_of_size == 2 else 0)
    levels = 0
    while True:
        levels += (width + 3) // 4 * ((height + 3) // 4) * block
        if width == height == 1:
            break
        width, height = max(width // 2, 1), max(height // 2, 1)
    return None if announced == levels else f"holds {announced} bytes instead of {levels}"


def check(root, *, art=False, originals=None, hashes=None):
    """Returns the list of violations; empty means the tree may be packaged."""
    root = Path(root)
    problems, total = [], 0
    if hashes is None:
        hashes = known_hashes()
    files = originals_in(Path(originals)) if originals else []
    hashes = hashes | {sha256(p) for p in files}
    if not hashes:
        problems.append("no original-file hashes are available, so the check would be incomplete")
    samples = fingerprints(files)
    for directory, _, names in os.walk(root):
        for name in names:
            path = Path(directory) / name
            relative = path.relative_to(root).as_posix()
            fail = lambda reason: problems.append(f"{relative}: {reason}")
            if path.is_symlink():
                target = Path(os.path.realpath(path))
                if not target.is_relative_to(root.resolve()) or not target.is_file():
                    fail("link leaves the package or is broken")
                continue
            size = path.stat().st_size
            total += size
            if sha256(path) in hashes:
                fail("is an original game file")
            if relative.startswith(ART):
                if not art:
                    fail("this image must not contain an art pack")
                elif error := art_error(relative.removeprefix(ART), path.read_bytes()):
                    fail(error)
                continue
            if path.suffix.lower() in GAME_EXTENSIONS:
                fail(f"extension {path.suffix} is not allowed")
            if size > MAX_FILE:
                fail(f"{size} bytes, larger than {MAX_FILE}")
                continue
            kind = next((k for pattern, k in ALLOWED if pattern.fullmatch(relative)), None)
            if kind is None:
                fail("not on the list of expected files")
            elif error := content_error(path.read_bytes(), kind):
                fail(error)
            if relative.startswith("usr/bin/pizza2-") and (error := embedded_error(path, samples)):
                fail(error)
    problems += licence_errors(root)
    if art and not (root / ART / "NOTICE.txt").is_file():
        problems.append("the notice of the art pack is missing")
    limit = MAX_TOTAL_WITH_ART if art else MAX_TOTAL
    if total > limit:
        problems.append(f"{total} bytes in total, more than {limit}")
    return problems


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("target", nargs="?", type=Path)
    parser.add_argument("--art", action="store_true", help="the image contains an art pack")
    parser.add_argument("--originals", type=Path, metavar="DIR", help="extracted game to compare with")
    parser.add_argument("--write-hashes", type=Path, metavar="DIR")
    args = parser.parse_args()
    if args.write_hashes:
        found = sorted({sha256(p) for p in originals_in(args.write_hashes)})
        HASHES.write_text("\n".join(found) + "\n")
        print(f"{HASHES}: {len(found)} hashes")
        return 0
    if not args.target:
        parser.error("an AppDir or AppImage is required")
    target = args.target.resolve(strict=True)
    with tempfile.TemporaryDirectory(prefix="pc2-gate-") as scratch:
        if target.is_file():
            subprocess.run([target, "--appimage-extract"], cwd=scratch, check=True, stdout=subprocess.DEVNULL)
            target = Path(scratch) / "squashfs-root"
        problems = check(target, art=args.art, originals=args.originals)
    for problem in problems:
        print("content gate:", problem, file=sys.stderr)
    print(f"content gate: {'REFUSED, ' + str(len(problems)) + ' problem(s)' if problems else 'passed'}")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
