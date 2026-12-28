#!/usr/bin/env python3
"""The separate art pack, made from synthetic pictures."""
import contextlib
import hashlib
import importlib.util
import io
import json
from pathlib import Path
import sys
import tarfile
import tempfile
import unittest
from unittest import mock

TOOLS = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(TOOLS))
import content_gate  # noqa: E402
from test_content_gate import blocks  # noqa: E402

spec = importlib.util.spec_from_file_location("make_art_pack", TOOLS / "make-art-pack.py")
tool = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tool)

NAME = "PizzaConnection2-Native-Art-3.tar"
PNG = content_gate.ART_MAGIC[".png"]

class ArtPack(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.source, self.out = Path(scratch.name) / "pack", Path(scratch.name) / "out"
        self.index = {"schema": 1, "scale": 4, "images": {"0b": {"file": "images/b.bc7", "name": "b.tga"}}, "pages": ["images/b.bc7"],
                      "scenes": {"x": [{"base": "wide/x.1x.png", "file": "wide/x.bc1"}]}}
        self.pictures = {"wide/x.bc1": blocks(b"PC2-BC1\n", 8, 4, 16 + 8 + 8 + 8), "wide/x.1x.png": PNG,
                         "images/b.bc7": blocks(b"PC2-BC7\n", 8, 4, 32 + 16 + 16 + 16)}
        for name, data in {**self.pictures, "index.json": json.dumps(self.index).encode()}.items():
            path = self.source / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)

    def run_tool(self, *arguments):
        with mock.patch.object(sys, "argv", ["make-art-pack.py", *map(str, arguments)]), \
             contextlib.redirect_stdout(io.StringIO()) as output, contextlib.redirect_stderr(output):
            return tool.main(), output.getvalue()

    def make(self):
        status, output = self.run_tool(self.source, "--number", 3, "--out", self.out)
        self.assertEqual(status, 0, output)
        return self.out / NAME

    def entries(self):
        with tarfile.open(self.make(), "r:") as tar:
            return [(m, tar.extractfile(m).read()) for m in tar]

    def repacked(self, entries, format=tarfile.USTAR_FORMAT):
        path = self.out / NAME
        with tarfile.open(path, "w:", format=format) as tar:
            for member, data in entries:
                member.size = len(data)
                tar.addfile(member, io.BytesIO(data))
        return path

    def refused(self, expected, path, **options):
        problems = tool.check(path, **options)
        self.assertTrue(any(expected in p for p in problems), problems)

    def test_content_and_headers(self):
        entries = self.entries()
        self.assertEqual([m.name for m, _ in entries], ["NOTICE.txt", "images/b.bc7", "wide/x.1x.png", "wide/x.bc1", "index.json"])
        for m, _ in entries:
            self.assertEqual((m.type, m.mode, m.uid, m.gid, m.uname, m.gname, m.mtime), (tarfile.REGTYPE, 0o644, 0, 0, "", "", 0))
        content = {m.name: data for m, data in entries}
        self.assertEqual(json.loads(content.pop("index.json")), {**self.index, "pack": 3})
        self.assertEqual(content, {**self.pictures, "NOTICE.txt": content_gate.ART_NOTICE.read_bytes()})

    def test_same_bytes_and_their_hash(self):
        first = self.make().read_bytes()
        (self.source / "images/b.bc7").touch()
        self.assertEqual(self.make().read_bytes(), first)
        digest = hashlib.sha256(first).hexdigest()
        self.assertEqual((self.out / f"{NAME}.sha256").read_text(), f"{digest}  {NAME}\n")
        status, output = self.run_tool("--check", self.out / NAME)
        self.assertEqual(status, 0, output)
        self.assertIn(f"size   {len(first)}\nsha256 {digest}\n", output)

    def test_incomplete_source_leaves_nothing(self):
        (self.source / "wide/x.1x.png").unlink()
        status, output = self.run_tool(self.source, "--number", 3, "--out", self.out)
        self.assertEqual(status, 1)
        self.assertIn("wide/x.1x.png: missing", output)
        self.assertEqual(list(self.out.iterdir()), [])

    def test_missing_files(self):
        entries = self.entries()
        for at, (member, _) in enumerate(entries):
            self.refused(f"{member.name}: missing", self.repacked(entries[:at] + entries[at + 1:]))

    def test_extra_file(self):
        self.refused("images/a.png: the index does not name it", self.repacked([(tarfile.TarInfo("images/a.png"), PNG), *self.entries()]))

    def test_order_and_duplicates(self):
        entries = self.entries()
        for changed in (entries[::-1], [entries[1], entries[0], *entries[2:]], [entries[0], *entries]):
            self.refused("not sorted", self.repacked(changed))

    def test_original_game_file(self):
        self.refused("wide/x.1x.png: is an original game file", self.make(), hashes={hashlib.sha256(PNG).hexdigest()})

    def test_rules_of_the_content_gate(self):
        entries = self.entries()
        for at, data, expected in ((0, b"other", "NOTICE.txt: not the project's notice"), (1, b"RIFF", "images/b.bc7: only PNG"),
                                   (3, blocks(b"PC2-BC1\n", 8, 4, 41), "holds 41 bytes instead of 40")):
            self.refused(expected, self.repacked([*entries[:at], (entries[at][0], data), *entries[at + 1:]]))

    def test_other_headers(self):
        for field, value in (("mode", 0o755), ("uid", 1000), ("uname", "me"), ("mtime", 1), ("type", tarfile.SYMTYPE), ("type", tarfile.DIRTYPE)):
            entries = self.entries()
            setattr(entries[1][0], field, value)
            self.refused("images/b.bc7: not a regular file", self.repacked(entries))

    def test_other_formats(self):
        entries = self.entries()
        self.refused("not a regular file", self.repacked(entries, tarfile.GNU_FORMAT))
        path = self.make()
        good = path.read_bytes()
        path.write_bytes(b"\x1f\x8b" + good)
        self.refused("no tar entry at byte 0", path)
        path.write_bytes(good[:700])
        self.refused("NOTICE.txt: cut off", path)
        for changed in (good[:-512], good + bytes(10240), good[:-1] + b"x"):
            path.write_bytes(changed)
            self.refused("does not end as it should", path)

    def test_names_outside_the_folder(self):
        for name in ("../a.png", "/a.png", "images//a.png", "images/../../a.png"):
            self.refused(f"{name}: leaves the folder", self.repacked([(tarfile.TarInfo(name), PNG), *self.entries()]))

    def test_number_of_the_pack(self):
        path = self.make()
        self.refused("this is pack 3", path.rename(self.out / "PizzaConnection2-Native-Art-4.tar"))
        entries = self.entries()
        for changed, expected in ({**self.index, "pack": 0}, "no number"), (self.index, "no number"), ({**self.index, "schema": 2, "pack": 3}, "schema 1"):
            self.refused(expected, self.repacked([*entries[:-1], (entries[-1][0], json.dumps(changed).encode())]))

if __name__ == "__main__":
    unittest.main()
