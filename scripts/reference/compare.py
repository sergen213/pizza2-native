#!/usr/bin/env python3
"""Compares two capture folders by file name: compare.py <reference> <other> [--diff DIR] [--tolerance N]

Prints, per picture, the share of pixels whose largest channel difference exceeds the tolerance and the largest
difference. The default tolerance 8 hides the two ways of widening RGB565 to 8 bits (repeat the high bits or fill
with zeros). Exit status 1 when a picture is missing or has another size.
"""
import argparse
import pathlib
import sys

import numpy
from PIL import Image

parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
parser.add_argument("reference", type=pathlib.Path)
parser.add_argument("other", type=pathlib.Path)
parser.add_argument("--diff", type=pathlib.Path, help="write a picture of the differing pixels")
parser.add_argument("--tolerance", type=int, default=8)
options = parser.parse_args()

status = 0
for path in sorted(options.reference.glob("*.png")):
    other_path = options.other / path.name
    if not other_path.exists():
        print(f"{path.stem:32} MISSING")
        status = 1
        continue
    one = numpy.asarray(Image.open(path).convert("RGB")).astype(int)
    two = numpy.asarray(Image.open(other_path).convert("RGB")).astype(int)
    if one.shape != two.shape:
        print(f"{path.stem:32} SIZE {one.shape[1]}x{one.shape[0]} / {two.shape[1]}x{two.shape[0]}")
        status = 1
        continue
    distance = numpy.abs(one - two).max(axis=2)
    differs = distance > options.tolerance
    rows, columns = numpy.nonzero(differs)
    box = f"  box {columns.min()},{rows.min()}-{columns.max()},{rows.max()}" if differs.any() else ""
    print(f"{path.stem:32} {100 * differs.mean():7.3f}%  max {distance.max():3d}{box}")
    if options.diff and differs.any():
        options.diff.mkdir(parents=True, exist_ok=True)
        Image.fromarray((differs * 255).astype(numpy.uint8)).save(options.diff / path.name)
sys.exit(status)
