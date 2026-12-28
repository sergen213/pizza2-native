#!/usr/bin/env python3
"""Builds the private high-resolution art pack in .local/art. See `art.py --help`; needs numpy, scipy, opencv."""
import argparse
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from pc2art import assets, fonts, generate, ground, menu, pack, pages, pieces, scenes, town, upscale, wide          # noqa: E402


def order(i):
    n = i.name
    return (3 if "anims/" in n else 2 if n.startswith("isodaten/") else 0, -i.h)


def det(args):
    upscale.BULK = True
    every = sorted((i for i in assets.images().values() if not i.name.startswith("backgrounds/") and args.only in i.name), key=order)
    if args.recheck:
        upscale.recheck(every)
    upscale.deterministic(every)


def gen(args):
    if args.again:
        generate.judge_again()
    generate.run(args.group, args.workers, scope=re.compile(""))


def scene(args):
    scenes.masters(args.workers, only=args.only)
    scenes.singles(args.workers)
    scenes.follow(only=args.only)


def surround(args):
    wide.run(args.only, args.workers)
    wide.join(args.only)
    if not args.only:
        wide.backdrop()


def city(args):
    upscale.BULK = True
    ground.run()


def build(args):
    if args.variants:
        generate.restore_variants()
    pack.build()
    if args.verify:
        pack.verify()
    if args.previews:
        pages.previews(pack.PACK, json.loads((pack.PACK / "index.json").read_text()))


def ui(args):
    """Everything the shipped pack needs."""
    if args.again:
        generate.judge_again()
    generate.run(None, args.workers)
    pieces.run(args.workers)
    pieces.sidebar(args.workers)


def menu_right(args):
    if not menu.build():
        sys.exit("a generated part failed its check")


def objects(args):
    if args.write or args.again:
        town.write(args.again)
    if args.take:
        town.take(args.workers)
    if args.contact:
        town.contact(town.OUT / "contact")


def in_game(args):
    if not pages.build(args.only, args.workers, args.again):
        sys.exit("a generated part failed its check")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    sub = p.add_subparsers(required=True)
    c = sub.add_parser("det", help="deterministic 4x of everything except the city ground")
    c.add_argument("--only", default="", help="substring of the name")
    c.add_argument("--recheck", action="store_true", help="first run the gate over existing results and redo failures")
    c.set_defaults(run=det)
    c = sub.add_parser("gen", help="GPT Image 2 restoration of small art, checked and resumable")
    c.add_argument("group", nargs="*", help="groups to run; all when omitted")
    c.add_argument("--workers", type=int, default=6)
    c.add_argument("--again", action="store_true", help="first judge all finished sheets with the current gate")
    c.set_defaults(run=gen)
    c = sub.add_parser("scenes", help="full-screen backgrounds")
    c.add_argument("--only")
    c.add_argument("--workers", type=int, default=4)
    c.set_defaults(run=scene)
    c = sub.add_parser("wide", help="outpainted surroundings of the 4:3 screens")
    c.add_argument("--only")
    c.add_argument("--workers", type=int, default=4)
    c.set_defaults(run=surround)
    sub.add_parser("menu", help="main menu with the column at the right edge of wide windows").set_defaults(run=menu_right)
    c = sub.add_parser("pages", help="pizza editor, statistics, computer and start pages for wide windows")
    c.add_argument("--only", help="substring of a scene's name")
    c.add_argument("--workers", type=int, default=6)
    c.add_argument("--again", action="store_true", help="assemble finished scenes again; finished requests are not repeated")
    c.set_defaults(run=in_game)
    sub.add_parser("ground", help="city grounds: writes the blocks for Kandinsky, joins the cities whose blocks are redrawn, at 3x").set_defaults(run=city)
    c = sub.add_parser("town", help="what stands and drives in the towns")
    c.add_argument("--write", action="store_true", help="sheets for Kandinsky with everything that is not redrawn")
    c.add_argument("--again", nargs="+", help="a new sheet for each of these drawings")
    c.add_argument("--take", action="store_true", help="cut the finished sheets")
    c.add_argument("--contact", action="store_true", help="pictures of all objects, the original above ours, in town/contact")
    c.add_argument("--workers", type=int, default=4)
    c.set_defaults(run=objects)
    sub.add_parser("fonts", help="glyphs from fitted outlines").set_defaults(run=lambda a: fonts.run())
    c = sub.add_parser("pack", help="write .local/art/pack")
    c.add_argument("--verify", action="store_true")
    c.add_argument("--previews", action="store_true", help="draw every page at four window widths into review/pages-*.png")
    c.add_argument("--variants", action="store_true", help="first derive all colour variants again from their masters")
    c.set_defaults(run=build)
    c = sub.add_parser("ship", help="copy of the pack for an AppImage, large pictures at 3x")
    c.add_argument("out", type=Path)
    c.set_defaults(run=lambda a: pack.ship(a.out))
    c = sub.add_parser("ui", help="interface art: sheets, assemblies, pictograms, sidebar")
    c.add_argument("--workers", type=int, default=6)
    c.add_argument("--again", action="store_true", help="first judge all finished sheets with the current gate")
    c.set_defaults(run=ui)
    a = p.parse_args()
    a.run(a)


if __name__ == "__main__":
    main()
