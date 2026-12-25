#!/usr/bin/env python3
"""Source code that must accompany an AppImage: the LGPL and GPL components that it bundles.

    collect_sources.py IMAGE.AppImage|APPDIR OUTPUT.tar        download, check and pack the sources
    collect_sources.py --check IMAGE.AppImage|APPDIR FILE.tar  fail unless FILE.tar covers the image

sources.json pins the files for Qt and the AppImage runtime. Ubuntu packages come from Launchpad, which keeps every
version, with the SHA-256 it publishes. Images built on Arch or Fedora are for local use and are refused.
"""
import hashlib
import http.client
import io
import json
from pathlib import Path
import re
import subprocess
import sys
import tarfile
import tempfile
import time
import urllib.error
import urllib.parse
import urllib.request

PINNED = json.loads((Path(__file__).resolve().parent / "sources.json").read_text())
LAUNCHPAD = "https://api.launchpad.net/1.0/ubuntu/+archive/primary"


def copyleft(licence):
    """True unless a permissive choice exists."""
    return bool(re.search(r"\b[AL]?GPL|\bMPL", licence)) and " OR " not in licence


def required(inventory):
    """name -> (version, licence, origin) for every component whose source must be offered."""
    result = {name: (entry["version"], entry["licence"], entry["source"])
              for name, entry in sorted(inventory.items()) if copyleft(entry["licence"])}
    runtime = PINNED["appimage-runtime"]
    result["appimage-runtime"] = (runtime["version"], runtime["licence"], f"appimage-runtime {runtime['version']}")
    return result


def pinned(name, version):
    entry = PINNED.get(name)
    if entry and entry["version"] != version:
        raise SystemExit(f"sources.json has {name} {entry['version']}, the image has {version}")
    return entry and entry["files"]


def document(inventory):
    lines = ["# Source code of bundled components", "",
             "This AppImage contains the following LGPL components, unmodified except for the library search path. Their",
             "licence texts are in `usr/share/licenses`.", ""]
    for name, (version, licence, origin) in required(inventory).items():
        lines.append(f"## {name} {version}\n\nLicence: {licence}\n")
        kind, _, rest = origin.partition(" ")
        if files := pinned(name, version):
            for f in files:
                addresses = ", or ".join(f"<{url}>" for url in (f["url"], *f.get("mirrors", ())))
                lines.append(f"- {addresses}  \n  SHA-256 `{f['sha256']}`")
        elif kind == "ubuntu":
            package, source_version = rest.split()
            lines.append(f"- Ubuntu source package <https://launchpad.net/ubuntu/+source/{package}/{source_version}>")
        else:
            lines.append(f"- {origin}. This image was built from a local system and is not meant for distribution.")
        lines.append("")
    lines += ["## Offer", "",
              "Every published image is accompanied by `<image name>-sources.tar`, which contains all files listed above,",
              "in the same place and free of charge. If you received the image without it, take it from the release page of",
              "<https://github.com/sergen213/pizza2-native>. If it is no longer there, ask in the issue tracker of that",
              "project: for at least three years after the release of this image the source code will be provided to anyone",
              "who asks, for no more than the cost of the transfer. The source code of pizza2-native itself is the tag of the",
              "release in the same repository.", "",
              "## Using your own version of a library", "",
              "Run the image with `--appimage-extract`, replace the file in `squashfs-root/usr/lib`, and start",
              "`squashfs-root/AppRun`. This is allowed, and so is examining the programs to debug such a change.", ""]
    return "\n".join(lines)


def download(url, attempts):
    for attempt in range(attempts):
        try:
            with urllib.request.urlopen(url, timeout=60) as response:
                return response.read()
        except (http.client.HTTPException, OSError) as error:
            permanent = isinstance(error, urllib.error.HTTPError) and error.code < 500 and error.code != 429
            if permanent or attempt == attempts - 1:
                raise SystemExit(f"{url}: {error}")
            time.sleep(3 * 2 ** attempt)


def fetch(url, sha256=None, mirrors=()):
    """Tries every address in turn; only a file that matches the checksum is accepted."""
    problems = []
    for address in (url, *mirrors):
        try:
            data = download(address, 2 if mirrors else 5)
        except SystemExit as error:
            problems.append(str(error))
            continue
        if not sha256 or hashlib.sha256(data).hexdigest() == sha256:
            return data
        problems.append(f"checksum mismatch: {address}")
    raise SystemExit("\n".join(problems))


def ubuntu_files(package, version):
    query = urllib.parse.urlencode({"ws.op": "getPublishedSources", "source_name": package, "version": version, "exact_match": "true"})
    entries = json.loads(fetch(f"{LAUNCHPAD}?{query}"))["entries"]
    if not entries:
        raise SystemExit(f"Launchpad has no source package {package} {version}")
    files = json.loads(fetch(entries[0]["self_link"] + "?ws.op=sourceFileUrls&include_meta=true"))
    return [{"file": urllib.parse.unquote(f["url"].rsplit("/", 1)[1]), "url": f["url"], "sha256": f["sha256"]} for f in files]


def inventory_of(target):
    relative = "usr/share/doc/pizza2-native/bundled-libraries.json"
    if target.is_dir():
        return json.loads((target / relative).read_text())["packages"]
    with tempfile.TemporaryDirectory(prefix="pc2-sources-") as scratch:
        subprocess.run([target.resolve(), "--appimage-extract", relative], cwd=scratch, check=True, stdout=subprocess.DEVNULL)
        return json.loads((Path(scratch) / "squashfs-root" / relative).read_text())["packages"]


def add(tar, name, data):
    info = tarfile.TarInfo(name)
    info.size, info.mode = len(data), 0o644
    tar.addfile(info, io.BytesIO(data))


def collect(target, output):
    inventory = inventory_of(target)
    manifest = {}
    partial = output.with_name(output.name + ".part")
    with tarfile.open(partial, "w") as tar:
        for name, (version, licence, origin) in required(inventory).items():
            files = pinned(name, version)
            if not files:
                kind, _, rest = origin.partition(" ")
                if kind != "ubuntu":
                    raise SystemExit(f"{name} comes from {origin}: only images from build-in-container.sh can be distributed")
                files = ubuntu_files(*rest.split())
            for f in files:
                add(tar, f"sources/{name}/{f['file']}", fetch(f["url"], f["sha256"], f.get("mirrors", ())))
            manifest[name] = {"version": version, "licence": licence, "files": files}
            print(f"{name} {version}: {len(files)} files")
        add(tar, "sources/SOURCES.md", document(inventory).encode())
        add(tar, "sources/manifest.json", (json.dumps(manifest, indent=2) + "\n").encode())
    partial.rename(output)


def check(target, archive):
    """Returns the problems; empty means that the archive covers the image."""
    problems = []
    with tarfile.open(archive) as tar:
        contents = {m.name: m for m in tar if m.isfile()}
        if "sources/manifest.json" not in contents:
            return ["manifest.json is missing"]
        manifest = json.loads(tar.extractfile(contents["sources/manifest.json"]).read())
        for name, (version, _, _) in required(inventory_of(target)).items():
            entry = manifest.get(name)
            if not entry or entry["version"] != version or not entry["files"]:
                problems.append(f"no source for {name} {version}")
                continue
            for f in entry["files"]:
                member = contents.get(f"sources/{name}/{f['file']}")
                if not member or hashlib.sha256(tar.extractfile(member).read()).hexdigest() != f["sha256"]:
                    problems.append(f"{name}: {f['file']} is missing or damaged")
    return problems


def main():
    arguments = sys.argv[1:]
    if len(arguments) == 3 and arguments[0] == "--check":
        problems = check(Path(arguments[1]), Path(arguments[2]))
        print("\n".join(problems) or "sources: complete")
        return bool(problems)
    if len(arguments) != 2 or arguments[0].startswith("-"):
        print(__doc__, file=sys.stderr)
        return 2
    collect(Path(arguments[0]), Path(arguments[1]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
