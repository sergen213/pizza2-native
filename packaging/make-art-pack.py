#!/usr/bin/env python3
"""Packs the finished enhanced pictures into the file that players download beside the program.

    make-art-pack.py PACK_DIR --number N --out DIR      writes PizzaConnection2-Native-Art-N.tar and its .sha256
    make-art-pack.py --check FILE.tar                   checks a finished file

N is the number of the pack, not the version of the program: a release with the same pictures uses the same file.
Both print the size and the SHA-256 for src/installer/art_pack.h.

The file is a plain ustar archive with nothing but regular files: sorted, index.json last, all with the same owner, rights and
time, so the same pictures always give the same bytes. index.json gets the number of the pack. The rules for the content are those
of content_gate.py; besides, there must be exactly the pictures that the index names.
"""
import argparse
import hashlib
import io
import json
from pathlib import Path
import posixpath
import sys
import tarfile
import tempfile

import content_gate

FILE_NAME = "PizzaConnection2-Native-Art-{}.tar"
INDEX, NOTICE = "index.json", "NOTICE.txt"

def entry(name, size):
    """TarInfo's own defaults are what we want: a regular file, 0644, owner 0 without a name, time 0."""
    result = tarfile.TarInfo(name)
    result.size = size
    return result

def write(source, number, target):
    files = {p.relative_to(source).as_posix(): p for p in source.rglob("*") if p.is_file()}
    index = json.loads(files.pop(INDEX).read_bytes()) | {"pack": number}
    files[NOTICE] = content_gate.ART_NOTICE
    with tarfile.open(target, "w:", format=tarfile.USTAR_FORMAT) as tar:
        for name, path in sorted(files.items()):
            data = path.read_bytes()
            tar.addfile(entry(name, len(data)), io.BytesIO(data))
        data = json.dumps(index).encode()
        tar.addfile(entry(INDEX, len(data)), io.BytesIO(data))

def pictures_of(value):
    """Every file name in the index, wherever it stands."""
    if isinstance(value, str):
        return {value} if value.endswith(tuple(content_gate.ART_MAGIC)) else set()
    parts = value.values() if isinstance(value, dict) else value if isinstance(value, list) else ()
    return set().union(*map(pictures_of, parts))

def index_problems(data, names, file_name):
    try:
        index = json.loads(data)
    except ValueError:
        index = None
    if not isinstance(index, dict) or index.get("schema") != 1:
        return [f"{INDEX}: not an index with schema 1"]
    problems, number = [], index.get("pack")
    if type(number) is not int or number < 1:
        problems.append(f"{INDEX}: no number of the pack")
    elif file_name != FILE_NAME.format(number):
        problems.append(f"{INDEX}: this is pack {number}, so the file must be called {FILE_NAME.format(number)}")
    expected = [*sorted(pictures_of(index) | {NOTICE}), INDEX]
    problems += [f"{name}: missing" for name in expected if name not in names]
    problems += [f"{name}: the index does not name it" for name in sorted(set(names) - set(expected))]
    if not problems and names != expected:
        problems.append(f"the files are not sorted with {INDEX} last, or one is there twice")
    return problems

def check(path, hashes=None):
    """Returns the list of problems; empty means the file may be handed out."""
    if hashes is None:
        hashes = content_gate.known_hashes()
    problems = [] if hashes else ["no original-file hashes are available, so the check would be incomplete"]
    names, index = [], None
    with path.open("rb") as f:
        # Read by hand, because tarfile skips over what it does not need to report, such as extended headers.
        while (block := f.read(tarfile.BLOCKSIZE)).strip(b"\0"):
            start = f.tell() - tarfile.BLOCKSIZE
            try:
                found = tarfile.TarInfo.frombuf(block, "ascii", "strict")
                name, size = found.name, found.size
                plain = block == entry(name, size).tobuf(tarfile.USTAR_FORMAT, "ascii", "strict")
            except (tarfile.HeaderError, ValueError) as error:
                return [*problems, f"no tar entry at byte {start}: {error}"]
            if not plain:
                return [*problems, f"{name}: not a regular file with the fixed owner, rights and time"]
            data, padding = f.read(size), f.read(-size % tarfile.BLOCKSIZE)
            if len(data) < size or padding.strip(b"\0"):
                return [*problems, f"{name}: cut off or badly padded"]
            names.append(name)
            if posixpath.normpath(name) != name or name.startswith(("/", "../")):
                problems.append(f"{name}: leaves the folder of the pack")
            if hashlib.sha256(data).hexdigest() in hashes:
                problems.append(f"{name}: is an original game file")
            if error := content_gate.art_error(name, data):
                problems.append(f"{name}: {error}")
            if name == INDEX:
                index = data
        end = f.tell() - len(block)
        whole = -(-(end + 2 * tarfile.BLOCKSIZE) // tarfile.RECORDSIZE) * tarfile.RECORDSIZE
        if f.read().strip(b"\0") or f.tell() != whole:
            problems.append(f"does not end as it should at byte {whole}")
    return problems + ([f"{INDEX}: missing"] if index is None else index_problems(index, names, path.name))

def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("pack", nargs="?", type=Path, metavar="PACK_DIR")
    parser.add_argument("--number", type=int, metavar="N")
    parser.add_argument("--out", type=Path, metavar="DIR")
    parser.add_argument("--check", type=Path, metavar="FILE")
    args = parser.parse_args()
    if args.check:
        target, problems = args.check, check(args.check)
    else:
        if not (args.pack and args.number and args.out):
            parser.error("PACK_DIR, --number and --out are required, or --check")
        args.out.mkdir(parents=True, exist_ok=True)
        target = args.out / FILE_NAME.format(args.number)
        with tempfile.TemporaryDirectory(prefix=".art-pack-", dir=args.out) as scratch:
            work = Path(scratch) / target.name
            write(args.pack, args.number, work)
            if not (problems := check(work)):
                work.replace(target)
    for problem in problems:
        print("art pack:", problem, file=sys.stderr)
    if problems:
        print(f"art pack: REFUSED, {len(problems)} problem(s)")
        return 1
    digest = content_gate.sha256(target)
    if not args.check:
        Path(f"{target}.sha256").write_text(f"{digest}  {target.name}\n")
    print(f"{target}: passed\nsize   {target.stat().st_size}\nsha256 {digest}")
    return 0

if __name__ == "__main__":
    sys.exit(main())
