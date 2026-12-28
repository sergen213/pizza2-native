#!/usr/bin/env python3
"""The content gate against a synthetic AppDir and synthetic "original" files."""
import hashlib
import json
from pathlib import Path
import random
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import content_gate  # noqa: E402

ELF = b"\x7fELF\x02\x01\x01" + bytes(11) + b"\x3e\x00" + bytes(200)
ORIGINAL = random.Random(1).randbytes(9000)
PE32 = b"MZ" + bytes(58) + (128).to_bytes(4, "little") + bytes(64) + b"PE\0\0\x4c\x01" + bytes(64)


def blocks(kind, width, height, size, checksum=4):
    """The start of an art file; `size` is what its zstd frame announces, in four bytes."""
    return kind + width.to_bytes(4, "little") + height.to_bytes(4, "little") + b"\x28\xb5\x2f\xfd" + bytes([0xa0 | checksum]) + size.to_bytes(4, "little") + bytes(40)


class ContentGate(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.app, self.game = Path(scratch.name) / "app", Path(scratch.name) / "game"
        self.game.mkdir()
        (self.game / "daten.pak").write_bytes(ORIGINAL)
        self.put("AppRun", b"#!/bin/sh\n")
        self.put("usr/bin/pizza2-native", ELF)
        self.put("usr/lib/libSDL3.so.0", ELF + b"sdl")
        self.put("usr/share/licenses/sdl3/LICENSE.txt", b"text\n")
        self.libraries("Zlib", "usr/lib/libSDL3.so.0")
        self.put("usr/share/doc/pizza2-native/SOURCES.md", b"text\n")

    def libraries(self, licence, *files):
        data = {"packages": {"sdl3": {"version": "3", "licence": licence, "files": files}}}
        self.put("usr/share/doc/pizza2-native/bundled-libraries.json", json.dumps(data).encode())

    def put(self, name, data):
        path = self.app / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)

    def problems(self, **options):
        return content_gate.check(self.app, originals=self.game, hashes=set(), **options)

    def refused(self, expected, **options):
        problems = self.problems(**options)
        self.assertTrue(any(expected in p for p in problems), problems)

    def test_clean_tree_passes(self):
        self.assertEqual(self.problems(), [])

    def test_original_under_an_expected_name(self):
        self.put("usr/lib/libdaten.so.1", ORIGINAL)
        self.refused("libdaten.so.1: is an original game file")

    def test_original_known_only_by_hash(self):
        self.put("usr/share/licenses/x/NOTICE", b"readme of the game\n")
        digest = hashlib.sha256(b"readme of the game\n").hexdigest()
        self.assertTrue(any("original" in p for p in content_gate.check(self.app, hashes={digest})))

    def test_modified_original_by_extension(self):
        self.put("usr/lib/daten.pak", ORIGINAL + b"x")
        self.refused("extension .pak")

    def test_unknown_file(self):
        self.put("usr/share/extra", b"text")
        self.refused("usr/share/extra: not on the list")

    def test_binary_disguised_as_licence(self):
        self.put("usr/share/licenses/x/NOTICE", ORIGINAL + b"\0")
        self.refused("not a text file")

    def test_game_data_inside_our_program(self):
        self.put("usr/bin/pizza2-native", ELF + ORIGINAL)
        self.refused("data from the original file daten.pak")

    def test_windows_program_inside_our_program(self):
        self.put("usr/bin/pizza2-native", ELF + PE32)
        self.refused("32-bit Windows program")

    def put_art(self):
        self.put("usr/share/pizza2-native/art/ui/menu.png", b"\x89PNG\r\n\x1a\n")
        self.put("usr/share/pizza2-native/art/ui/page.bc7", blocks(b"PC2-BC7\n", 8, 4, 32 + 16 + 16 + 16))
        self.put("usr/share/pizza2-native/art/ground.bc1", blocks(b"PC2-BC1\n", 8, 4, 16 + 8 + 8 + 8))
        self.put("usr/share/pizza2-native/art/index.json", b"{}")
        self.put("usr/share/pizza2-native/art/NOTICE.txt", (content_gate.HERE / "licences/art-notice.txt").read_bytes())

    def test_art_only_when_announced(self):
        self.put_art()
        self.refused("must not contain an art pack")
        self.assertEqual(self.problems(art=True), [])

    def test_art_needs_its_notice(self):
        self.put_art()
        (self.app / "usr/share/pizza2-native/art/NOTICE.txt").unlink()
        self.refused("notice of the art pack is missing", art=True)

    def test_other_files_in_an_art_pack(self):
        self.put_art()
        for name, data in (("sound.png", b"RIFF"), ("page.bc7", b"\x89PNG\r\n\x1a\n"), ("ground.bc1", b"PC2-BC7\n"), ("page.dds", b"DDS ")):
            self.put(f"usr/share/pizza2-native/art/{name}", data)
            self.refused(f"{name}: only PNG, .bc7 and .bc1 files", art=True)

    def test_block_pictures_with_other_content(self):
        self.put_art()
        good = blocks(b"PC2-BC7\n", 8, 4, 80)
        for data, expected in ((good[:12] + bytes(4) + good[16:], "impossible size 8x0"),
                               (blocks(b"PC2-BC7\n", 8, 40000, 80), "impossible size 8x40000"),
                               (good[:16] + ORIGINAL, "no zstd frame"), (good[:20], "no zstd frame"),
                               (good[:20] + b"\0\x58" + bytes(40), "does not tell its size"), (good[:22], "does not tell its size"),
                               (blocks(b"PC2-BC7\n", 8, 4, 81), "holds 81 bytes instead of 80"),
                               (blocks(b"PC2-BC7\n", 8, 8, 80), "holds 80 bytes instead of 112")):
            self.put("usr/share/pizza2-native/art/ui/page.bc7", data)
            self.refused(expected, art=True)

    def test_original_inside_an_art_pack(self):
        self.put("usr/share/pizza2-native/art/daten.bin", ORIGINAL)
        self.refused("is an original game file", art=True)

    def test_oversized_file(self):
        with (self.app / "usr/lib/libbig.so").open("wb") as f:
            f.write(ELF)
            f.truncate(content_gate.MAX_FILE + 1)
        self.refused("larger than")

    def test_link_leaving_the_package(self):
        (self.app / "usr/lib/libx.so").symlink_to("/etc/hostname")
        self.refused("link leaves the package")

    def test_missing_common_licence(self):
        self.put("usr/share/licenses/x/copyright", b"see /usr/share/common-licenses/LGPL-2.1.\n")
        self.refused("LGPL-2.1 is referred to but missing")
        self.put("usr/share/licenses/common/LGPL-2.1", b"text\n")
        self.assertEqual(self.problems(), [])

    def test_unnamed_licence_and_unlisted_library(self):
        self.libraries("see copyright")
        self.refused("sdl3: licence is not named")
        self.refused("libSDL3.so.0: not in bundled-libraries.json")

    def test_missing_source_list(self):
        (self.app / "usr/share/doc/pizza2-native/SOURCES.md").unlink()
        self.refused("SOURCES.md is missing")

    def test_no_hashes_at_all(self):
        self.assertTrue(content_gate.check(self.app, hashes=set()))


if __name__ == "__main__":
    unittest.main()
