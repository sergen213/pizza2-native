#!/usr/bin/env python3
"""The repository check against a synthetic Git repository."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import check_repository  # noqa: E402

LISTING = "\n".join(f"undefined4 FUN_00{n:06x}(void) {{ int iVar{n}; }}" for n in range(0x401000, 0x401010)).encode()


class RepositoryCheck(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)
        subprocess.run(["git", "init", "-q"], cwd=self.root, check=True)
        self.put("packaging/icon/pizza2-native.svg", b"<svg/>")
        self.put("scripts/reference/relay.reg", b"Windows Registry Editor")
        self.put("docs/notes.md", b"FUN_00401000 draws the menu")

    def put(self, name, data):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)

    def refused(self, name, data, reason):
        self.put(name, data)
        problems = check_repository.check(self.root, set())
        self.assertTrue(any(p.startswith(f"{name}: ") and reason in p for p in problems), problems)

    def test_own_files_pass(self):
        self.assertEqual(check_repository.check(self.root, set()), [])

    def test_other_registry_file(self):
        self.refused("scripts/other.reg", b"x", "extension .reg")

    def test_art_by_extension_and_by_content(self):
        self.refused("tools/art/menu.png", b"\x89PNG\r\n", "image outside")
        self.refused("tools/art/menu.txt", b"\x89PNG\r\n", "image outside")
        self.refused("tools/art/menu.bc7", b"x", "image outside")
        self.refused("tools/art/menu.bin", b"PC2-BC7\n", "image outside")
        self.refused("tools/art/street.bc1", b"x", "image outside")

    def test_art_pack_index(self):
        self.refused("art/index.json", b'{"schema": 1, "entries": []}', "art pack")

    def test_decompiler_output_in_any_file(self):
        self.refused("src/game/all.cpp", LISTING, "decompiler output")

    def test_ignored_files_are_not_checked(self):
        self.put(".gitignore", b"/.local/\n")
        self.put(".local/decomp.c", LISTING)
        self.assertEqual(check_repository.check(self.root, set()), [])


if __name__ == "__main__":
    unittest.main()
