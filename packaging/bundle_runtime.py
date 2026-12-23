#!/usr/bin/env python3
"""Copies the shared libraries, Qt plugins and their licence texts that the AppImage needs into an AppDir.

    bundle_runtime.py APPDIR

Libraries that must match the host stay out: the C and C++ runtime, GPU drivers and loaders, and the display, audio
and font services every desktop has. Everything else is bundled, because distributions disagree about the rest.
Licence texts come from the package that owns each library. PC2_DEP_LICENCES covers libraries that no package owns:
"GLOB=DIR:GLOB=DIR", first match wins.
"""
from collections import defaultdict
from fnmatch import fnmatch
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

HOST = re.compile(
    r"(ld-linux.*|libc|libm|libmvec|libdl|libpthread|librt|libresolv|libutil|libanl|libnss_.*|libstdc\+\+|libgcc_s"
    r"|libGL|libGLX.*|libEGL.*|libGLES.*|libOpenGL|libGLdispatch|libglapi|libvulkan|libdrm.*|libgbm|libnvidia.*"
    r"|libX11|libX11-xcb|libxcb|libwayland-(client|cursor|egl|server)"
    r"|libasound|libpulse.*|libpipewire.*|libdbus-1|libudev|libsystemd|libfontconfig|libfreetype)\.so.*")
REQUIRED_PLUGINS = ["platforms/libqxcb.so", "platforms/libqoffscreen.so"]
# Names differ between Qt 6 versions, so one of each group is enough.
REQUIRED_GROUPS = [["platforms/libqwayland.so", "platforms/libqwayland-generic.so"], ["wayland-shell-integration/libxdg-shell.so"]]
OPTIONAL_PLUGINS = ["platforms/libqwayland-egl.so", "wayland-graphics-integration-client/libqt-plugin-wayland-egl.so",
                    "wayland-decoration-client/libbradient.so", "wayland-decoration-client/libadwaita.so",
                    "platformthemes/libqxdgdesktopportal.so", "platforminputcontexts/libcomposeplatforminputcontextplugin.so",
                    "imageformats/libqsvg.so", "iconengines/libqsvgicon.so"]


def run(*command):
    env = {k: v for k, v in os.environ.items() if k not in ("LD_LIBRARY_PATH", "LD_PRELOAD")} | {"LC_ALL": "C"}
    return subprocess.run(command, check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, env=env).stdout


def dependencies(binary):
    """soname -> resolved path for the full closure of one ELF file."""
    result = {}
    for line in run("ldd", str(binary)).splitlines():
        if "not found" in line:
            raise SystemExit(f"{binary}: {line.strip()}")
        if match := re.match(r"\s*([^\s/]+) => (/\S+)", line):
            result[match[1]] = Path(match[2])
    return result


def owner(path):
    """(package, version, licence id, licence files) of an installed library."""
    for rule in filter(None, os.environ.get("PC2_DEP_LICENCES", "").split(":")):
        pattern, directory = rule.split("=", 1)
        if fnmatch(str(path), pattern):
            info = json.loads((Path(directory) / "package.json").read_text())
            texts = [p for p in sorted(Path(directory).iterdir()) if p.name != "package.json"]
            return info["name"], info["version"], info["licence"], texts
    real = path.resolve()
    if shutil.which("pacman"):
        package, version = run("pacman", "-Qoq", str(real)).split()[0], ""
        fields = dict(re.findall(r"^(\S[^:]*?)\s*: (.*)$", run("pacman", "-Qi", package), re.M))
        version, licence = fields["Version"], fields["Licenses"]
        texts = [Path(line.split(" ", 1)[1]) for line in run("pacman", "-Ql", package).splitlines()
                 if "/share/licenses/" in line and not line.endswith("/")]
        for token in re.findall(r"[A-Za-z0-9.+-]+", licence):  # Arch keeps common texts in one place
            for folder in ("licenses", "exceptions", "."):
                common = Path("/usr/share/licenses/spdx") / folder / f"{token}.txt"
                if common.is_file():
                    texts.append(common)
        return package, version, licence, texts
    if shutil.which("rpm") and not shutil.which("dpkg-query"):
        package, version, licence = run("rpm", "-qf", "--qf", "%{NAME}\t%{VERSION}-%{RELEASE}\t%{LICENSE}", str(real)).split("\t")
        return package, version, licence, [Path(p) for p in run("rpm", "-qL", package).splitlines() if Path(p).is_file()]
    for name in (str(real), str(real).removeprefix("/usr")):  # merged /usr: dpkg may know the old path
        try:
            package = run("dpkg-query", "-S", name).split(": ")[0].split(",")[0]
            break
        except subprocess.CalledProcessError:
            continue
    else:
        raise SystemExit(f"no package owns {path}; add it to PC2_DEP_LICENCES")
    version = run("dpkg-query", "-W", "-f=${Version}", package)
    return package.split(":")[0], version, "see copyright", [Path("/usr/share/doc") / package.split(":")[0] / "copyright"]


def main():
    appdir = Path(sys.argv[1]).resolve(strict=True)
    patchelf = os.environ.get("PATCHELF", "patchelf")
    binaries = [appdir / "usr/bin" / name for name in ("pizza2-native", "pizza2-launcher")]
    library_dir, plugin_dir = appdir / "usr/lib", appdir / "usr/lib/qt6/plugins"
    library_dir.mkdir(parents=True, exist_ok=True)

    wanted = {}
    for binary in binaries:
        wanted |= dependencies(binary)
    shipped = {}  # file in the AppDir -> its source
    if any(name.startswith("libQt6") for name in wanted):
        qmake = shutil.which("qmake6") or shutil.which("qmake-qt6") or shutil.which("qmake")
        source = Path(run(qmake, "-query", "QT_INSTALL_PLUGINS").strip())
        chosen = list(REQUIRED_PLUGINS)
        for group in REQUIRED_GROUPS:
            chosen += [name for name in group if (source / name).is_file()] or [group[0]]
        chosen += [name for name in OPTIONAL_PLUGINS if (source / name).is_file()]
        for name in chosen:
            if not (source / name).is_file():
                raise SystemExit(f"Qt plugin {name} is missing in {source}; install the Qt 6 Wayland and xcb plugins")
            target = plugin_dir / name
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2((source / name).resolve(), target)
            target.chmod(0o755)
            run(patchelf, "--set-rpath", "$ORIGIN/../../..", str(target))
            shipped[target] = source / name
            wanted |= dependencies(source / name)
        (appdir / "usr/bin/qt.conf").write_text("[Paths]\nPrefix = ..\nPlugins = lib/qt6/plugins\n")

    host = sorted(name for name in wanted if HOST.fullmatch(name))
    for name, path in sorted(wanted.items()):
        if HOST.fullmatch(name):
            continue
        target = library_dir / name
        shutil.copy2(path.resolve(), target)
        target.chmod(0o755)
        run(patchelf, "--set-rpath", "$ORIGIN", str(target))
        shipped[target] = path
    for binary in binaries:
        run(patchelf, "--set-rpath", "$ORIGIN/../lib", str(binary))

    packages = defaultdict(list)
    for target, source in shipped.items():
        package, version, licence, texts = owner(source)
        packages[package, version, licence, tuple(texts)].append(target)
    inventory = {}
    notices = appdir / "usr/share/licenses"
    for (package, version, licence, texts), targets in sorted(packages.items()):
        folder = notices / re.sub(r"[^A-Za-z0-9_+.-]", "_", package)
        folder.mkdir(parents=True, exist_ok=True)
        for text in texts:
            if text.is_file():
                shutil.copyfile(text, folder / re.sub(r"[^A-Za-z0-9_+.-]", "_", text.name))
        if not any(folder.iterdir()):
            raise SystemExit(f"no licence text for {package} ({licence})")
        inventory[package] = {"version": version, "licence": licence,
                              "files": sorted(t.relative_to(appdir).as_posix() for t in targets)}
    document = appdir / "usr/share/doc/pizza2-native/bundled-libraries.json"
    document.parent.mkdir(parents=True, exist_ok=True)
    document.write_text(json.dumps({"from_host": host, "packages": inventory}, indent=2) + "\n")
    print(f"bundled {len(shipped)} libraries and plugins from {len(inventory)} packages; from the host: {' '.join(host)}")


if __name__ == "__main__":
    main()
