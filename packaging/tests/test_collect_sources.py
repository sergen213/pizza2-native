#!/usr/bin/env python3
"""The completeness check for the source archive, without network access."""
import hashlib
import json
from pathlib import Path
import sys
import tarfile
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import collect_sources  # noqa: E402

INVENTORY = {
    "libglib": {"version": "2.80-6", "licence": "LGPL-2.1-or-later", "source": "ubuntu glib2.0 2.80-6"},
    "libzstd1": {"version": "1.5", "licence": "BSD-3-Clause OR GPL-2.0-only", "source": "ubuntu libzstd 1.5"},
    "libpng": {"version": "1.6", "licence": "libpng-2.0", "source": "ubuntu libpng 1.6"},
}


class CollectSources(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.app, self.tar = Path(scratch.name) / "app", Path(scratch.name) / "sources.tar"
        documents = self.app / "usr/share/doc/pizza2-native"
        documents.mkdir(parents=True)
        (documents / "bundled-libraries.json").write_text(json.dumps({"packages": INVENTORY}))

    def archive(self, versions, damaged=False):
        manifest = {}
        with tarfile.open(self.tar, "w") as tar:
            for name, version in versions.items():
                manifest[name] = {"version": version, "files": [{"file": "a.tar", "sha256": hashlib.sha256(b"code").hexdigest()}]}
                collect_sources.add(tar, f"sources/{name}/a.tar", b"cod" if damaged else b"code")
            collect_sources.add(tar, "sources/manifest.json", json.dumps(manifest).encode())
        return collect_sources.check(self.app, self.tar)

    def test_only_copyleft_components_are_required(self):
        self.assertEqual(set(collect_sources.required(INVENTORY)), {"libglib", "appimage-runtime"})

    def test_complete_archive(self):
        self.assertEqual(self.archive({"libglib": "2.80-6", "appimage-runtime": "20251108"}), [])

    def test_missing_component_and_other_version(self):
        self.assertEqual(len(self.archive({"libglib": "2.80-7"})), 2)

    def test_damaged_file(self):
        self.assertEqual(len(self.archive({"libglib": "2.80-6", "appimage-runtime": "20251108"}, damaged=True)), 2)

    def test_document_links_the_exact_source_package(self):
        self.assertIn("https://launchpad.net/ubuntu/+source/glib2.0/2.80-6>", collect_sources.document(INVENTORY))

    def test_mirrors_are_tried_and_must_match_the_checksum(self):
        answers = {"https://b/": b"something else", "https://c/": b"code"}

        def download(url, attempts):
            if url not in answers:
                raise SystemExit(f"{url}: unreachable")
            return answers[url]
        digest = hashlib.sha256(b"code").hexdigest()
        with mock.patch.object(collect_sources, "download", download):
            self.assertEqual(collect_sources.fetch("https://a/", digest, ["https://b/", "https://c/"]), b"code")
            with self.assertRaises(SystemExit) as failure:
                collect_sources.fetch("https://a/", digest, ["https://b/"])
        self.assertIn("https://a/: unreachable", str(failure.exception))
        self.assertIn("checksum mismatch: https://b/", str(failure.exception))


if __name__ == "__main__":
    unittest.main()
