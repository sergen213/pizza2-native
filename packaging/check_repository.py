#!/usr/bin/env python3
"""Fails when a tracked file is an original game file, a game or media format, or suspiciously large."""
from pathlib import Path
import subprocess
import sys

from content_gate import GAME_EXTENSIONS, HASHES, sha256

ROOT = Path(__file__).resolve().parent.parent
MAX_TRACKED = 2 << 20


def main():
    hashes = set(HASHES.read_text().split())
    names = subprocess.run(["git", "ls-files", "-z"], cwd=ROOT, check=True, stdout=subprocess.PIPE).stdout.split(b"\0")
    problems = []
    for name in filter(None, names):
        path = ROOT / name.decode()
        if path.is_symlink() or not path.is_file():
            continue
        if path.stat().st_size and sha256(path) in hashes:
            problems.append(f"{name.decode()}: is an original game file")
        if path.suffix.lower() in GAME_EXTENSIONS:
            problems.append(f"{name.decode()}: extension {path.suffix} is not allowed")
        if path.stat().st_size > MAX_TRACKED:
            problems.append(f"{name.decode()}: larger than {MAX_TRACKED} bytes")
    print("\n".join(problems) or "repository content: passed")
    return bool(problems)


if __name__ == "__main__":
    sys.exit(main())
