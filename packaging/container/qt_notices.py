#!/usr/bin/env python3
"""Lists the third-party code inside the official Qt binaries from their SBOM: qt_notices.py SBOM_DIR > THIRD-PARTY.txt"""
import json
from pathlib import Path
import sys

print("Third-party code in Qt, from the bill of materials that Qt ships. Licence texts are in this directory.\n")
seen = set()
for path in sorted(Path(sys.argv[1]).glob("*.spdx.json")):
    if not path.name.startswith(("qtbase", "qtsvg", "qtwayland")):
        continue
    data = json.loads(path.read_text())
    for package in data["packages"]:
        name = package["name"].split("_Attribution_")[-1]
        entry = (name, package.get("versionInfo", ""), package.get("licenseConcluded", ""), package.get("copyrightText", ""))
        if not ("_Attribution_" in package["name"] or name.startswith("Bundled")) or entry in seen:
            continue
        seen.add(entry)
        print(f"{name} {entry[1]}\nLicence: {entry[2]}\n{entry[3]}\n")
    for text in data.get("hasExtractedLicensingInfos", []):
        if text["licenseId"] not in seen and "Commercial" not in text["licenseId"]:
            seen.add(text["licenseId"])
            print(f"---- {text['licenseId']} ----\n{text.get('extractedText', '')}\n")
