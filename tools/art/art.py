#!/usr/bin/env python3
"""Builds the private high-resolution art pack in .local/art. See `art.py --help`; needs numpy, scipy, opencv."""
import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from pc2art import assets, upscale          # noqa: E402


def order(i):
    n = i.name
    return (3 if "anims/" in n else 2 if n.startswith("isodaten/") else 0, -i.h)


def det(args):
    every = sorted((i for i in assets.images().values() if not i.name.startswith("backgrounds/") and args.only in i.name), key=order)
    upscale.deterministic(every)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    sub = p.add_subparsers(required=True)
    c = sub.add_parser("det", help="deterministic 4x of everything except the city ground")
    c.add_argument("--only", default="", help="substring of the name")
    c.set_defaults(run=det)
    a = p.parse_args()
    a.run(a)


if __name__ == "__main__":
    main()
