#!/usr/bin/env python3
"""Compares two directories of equally named 800x600 pictures; reports the share of differing pixels and their box."""
import pathlib
import sys
import numpy
from PIL import Image

reference, native = map(pathlib.Path, sys.argv[1:3])
tolerance = int(sys.argv[3]) if len(sys.argv) > 3 else 8
for a in sorted(reference.glob("*.png")):
    b = native / a.name
    if not b.exists():
        print(f"{a.stem:28} missing")
        continue
    x, y = (numpy.asarray(Image.open(p).convert("RGB")).astype(int) for p in (a, b))
    if x.shape != y.shape:
        print(f"{a.stem:28} size {x.shape} vs {y.shape}")
        continue
    different = numpy.abs(x - y).max(axis=2) > tolerance
    box = ""
    if different.any():
        rows, columns = numpy.where(different)
        box = f"box {columns.min()},{rows.min()} - {columns.max()},{rows.max()}"
    print(f"{a.stem:28} {100 * different.mean():7.3f} %  {box}")
