# Installer analysis

File: `setup_pizza_connection_2_1.004_(1.006_de)_hotfix_(20623).exe`, 450,440,920 bytes, sha256
`5fd959f7b065015e8e666a99bfc532d3e06bacf33fd93f56fdd82a4ea86c2f51`. Examined with innoextract 1.9 and by reading the bytes;
the installer was not executed. Every kept file passes the installer's own checksums.

| Property | Value |
|---|---|
| Type | Inno Setup, data version 5.5.7 (unicode), one file, no password |
| Title | Pizza Connection 2 |
| Product version | `1.004 (1.006 DE) Hotfix.[51199057373375775]`; the number is the GOG build |
| GOG id | 1175067557 |
| Language | en-US |
| Setup table | file offset 182,636 (`rDlPtS…`), revision 1: total size 450,433,636, header at 449,884,942, data at 185,856 |

The file is 7,284 bytes longer than the total size in the table (the code signature follows, inferred). A smaller file is an
incomplete download. A data offset of 0 means that the data is in `<name>-1.bin`, `<name>-2.bin`, …; both rules were checked by
changing copies of the installer.

## Contents: 332 files, 567,252,531 bytes

| Part | Files | Bytes | Kept |
|---|---|---|---|
| top level (executable, `binkw32.dll`, `language.ldf`, `texture.dat`, `cs.txt`, `.VER`) | 6 | 1,987,114 | yes |
| `Resources/` | 5 | 449,147,892 | yes |
| `Isokarten/` | 41 | 3,568,636 | yes |
| `goggame-1175067557.*` | 3 | 141,873 | no: launcher metadata |
| `__redist/` | 158 | 104,090,747 | no: DirectX June 2010 setup, GOG script interpreter |
| `app/` | 2 | 492,508 | no: icon, `webcache.zip` |
| `commonappdata/` | 1 | 708,096 | no: GOG uninstall helper |
| `tmp/` | 116 | 7,115,665 | no: licence texts, pictures and helper DLLs of the setup program |

GOG adds no wrapper (`ddraw.dll`, dgVoodoo or similar) and no patched executable. The only compatibility measure in the
files is a flag list for Windows in `goggame-1175067557.info`: `DWM8And16BitMitigation DISABLETHEMES DISABLEDWM HIGHDPIAWARE`.
The compiled setup script, which may write registry values, was not examined.

## Other builds

From GOG's [public build list](https://content-system.gog.com/products/1175067557/os/windows/builds?generation=2) and its
depot manifests:

| Build | Date | Languages |
|---|---|---|
| 49776585092270050 | 2017-01-03 | en |
| 49857001519743320 | 2017-01-31 | en, de |
| 51199057373375775 (this one) | 2018-05-09 | en, de |

The 52 game files have the same names everywhere. The English files are identical in all three builds. German differs in
five files, and is the same in both builds that have it:

| File | English | German | German MD5 |
|---|---|---|---|
| `language.ldf` | 123,641 | 132,828 | `ae584dd03425295524f0687b49716e50` |
| `Resources/main.pak` | 50,439,167 | 50,429,859 | `66df7d79cfc970726e3807bed3cc0442` |
| `Resources/movie.pak` | 143,582,272 | 157,178,708 | `9b093a70cbf19f3b86834d3a84535535` |
| `Resources/sound.pak` | 101,793,940 | 102,889,732 | `4b837b6ca081c3d865ce82a7b6f1cda9` |
| `Resources/update.pak` | 245,120 | 235,576 | `604523d080a449817e19886011099fc5` |

`fastfood2.exe` is the same file in every build and language.

## innoextract behaviour the port relies on

| Case | Result |
|---|---|
| not an Inno Setup file | exit 2, "Not a supported Inno Setup installer!" |
| truncated file | exit 2, "Could not determine setup data version!" |
| damaged data with `--extract --test` | exit 2, stops at the error; the partly written file stays |
| missing part | exit 2, `could not open slice 0: "<name>-1.bin"` |
| `--include /Name` | matches from the top, whole path components, ignoring case |
| `--list --list-sizes --silent` | one `<bytes> <path>` per line |
| locale | names with Turkish and German characters work with `LC_ALL=C` and with an uninstalled locale |

The Arch package and the official static build (used in the AppImage) give the same files.
