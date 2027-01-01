# GOG import

Code: `src/installer`. API: `installer.h`. Command line: `cli.h`. Tests: `tests/installer`.

The port never contains game files. It unpacks the user's own GOG offline installer with
[innoextract](https://constexpr.org/innoextract/) 1.9 (zlib licence), which runs as a child process. The installer's
own code is never executed and the installer file is only read.

## Import

| Stage | What happens |
|---|---|
| Inspect | own check of the setup stub (complete? external parts?), two innoextract calls (header, file list), SHA-256 |
| CheckSpace | free space at the destination ≥ size of the kept files + 32 MiB |
| Extract | innoextract writes the kept files to `<destination>/pizza2.staging-<random>/content` and checks its checksums |
| Verify | only regular files, names and sizes as listed, SHA-256 of each file, `fsync` |
| Commit | `manifest.json`, `fsync` of the directories, `renameat2(RENAME_NOREPLACE)` to `<destination>/<version id>` |

The default destination is `$XDG_DATA_HOME/pizza2-native/installations`. Another destination is recorded in
`installations.json` in the data directory before staging starts, so it is found again later. Each import and repair
writes a log to `$XDG_STATE_HOME/pizza2-native/logs/`.

**Which files are kept.** The game root is the directory that has `Resources/main.pak` next to `fastfood2.exe`: the top
level in the supplied installer, `app/` in installers with the usual Inno Setup layout. Below it everything is kept except `tmp`, `app`,
`commonappdata`, `__redist`, `__support` and other Inno Setup directories, `goggame-*`, `galaxy_*.exe`, `webcache.zip` and
the uninstaller. This gives 52 files (454,703,642 bytes). Applied to the public manifests of all three GOG builds, English
and German, the rule gives the same 52 names.

**Unsafe names.** An installer with an absolute path or `..` in any name is refused before extraction. Kept names must
also be valid UTF-8 without backslash, colon or control characters. After extraction any link or device is refused.

**Existing imports** are never overwritten. The same installer, or another installer with the same files, returns
"already imported". The same executable with other data (another language) gets its own directory.

**Cancelling** stops innoextract's process group and removes the staging directory and every directory the import
created. After the final rename there is nothing left to cancel.

**Interruption.** The staging directory is `flock`ed while in use, and innoextract inherits the lock.
`remove_stale_staging()` runs at start and deletes only unlocked directories that carry our marker file (or are empty).
If the program is killed, innoextract ends with SIGPIPE at its next progress line.

## Versions

| Id | Recognised by | Supported |
|---|---|---|
| `gog-1.004-en-20623` | executable and English `language.ldf` | yes |
| `gog-1.004-de` | same executable, German `language.ldf` (MD5 from GOG's manifests) | yes, not tested: no German installer available |
| `gog-1.004` | same executable, other `language.ldf` | yes |
| `unknown` | any other executable | no; it is imported, but marked |

## Validation and repair

Expected files come from `manifest.json`; without one, from the table of known releases; otherwise only the presence of the
required files is checked. The quick check looks at presence, size and readability, the full check at SHA-256.
Names are compared without case. When `fastfood2.exe` is absent, the data extracted from it must still be intact.
For an imported copy, Repair or importing the same installer again can restore these data without keeping the executable.
If several copies are listed, choose **Use** on the damaged one before **Repair**.

Repair extracts only the bad files, verifies all of them against the manifest, then replaces them one by one with
`rename`. Files that are not in the manifest (saves, mods, configuration) are never touched. An installer of another version
changes nothing. If the manifest itself is damaged, all files are compared with the installer and the manifest is
written again. Installations that were only registered (`--game-dir`, Steam, …) are read-only to the port and cannot be
repaired.

## Detected installations

| Source | Read from |
|---|---|
| Steam (app 599000) | `libraryfolders.vdf`, `appmanifest_599000.acf`; native, Debian, Flatpak and Snap locations |
| Heroic | `gog_store/installed.json`; native and Flatpak |
| Lutris | `exe:` and `prefix:` in the game `.yml` files; native and Flatpak |
| Minigalaxy | `install_dir` in `config.json`; native and Flatpak |
| GOG | `~/GOG Games`, `~/Games`, `~/Games/Heroic`, `~/.wine/drive_c/GOG Games`, GOG Galaxy's directory in `~/.wine` |

Tested with synthetic files only; none of these launchers was installed on the test machine.

## Command line

```
pizza2-native --import-gog SETUP.exe [--game-dir PARENT]
pizza2-native --validate-assets | --verify-installation [--game-dir DIR]
pizza2-native --repair-installation [SETUP.exe] [--game-dir DIR]
pizza2-native --list-installations
```

`--data-dir DIR` replaces `$XDG_DATA_HOME/pizza2-native`. `--validate-assets` is the quick check, `--verify-installation`
the full one. Repair uses the installer path from the manifest if none is given. The first import also becomes the
configured installation.

| Exit code | Meaning |
|---|---|
| 0 | success |
| 1 | read or write error, or damaged data found while extracting |
| 2 | wrong options |
| 3 | file or installation not found |
| 4 | unusable installer: wrong game, incomplete download, parts missing, unsafe names |
| 5 | not enough space |
| 6 | already imported |
| 7 | files missing or damaged |
| 8 | files intact, version not supported |
| 130 | cancelled |

## Measured

Ryzen 7 5700X3D, NVMe, installer in the page cache.

| Operation | Time |
|---|---|
| Inspect | 0.02–0.05 s |
| Complete import | 3.5 s (0.3 s hash, 2.8 s extraction, 0.4 s verification) |
| Quick / full validation | under 0.01 s / 0.3 s |
| Repair of 2 files (`main.pak`, one map) | 0.8 s |

## Limits

* innoextract 1.9 reads Inno Setup up to 6.0.5. A GOG installer made with a newer version is reported as unsupported.
* Installers with RAR `.bin` parts need `unrar` or `unar` on the system. No such installer of this game is known, and this
  path was not tested with a real one.
* FAT, exFAT and network filesystems were not tested. Without `renameat2` or `flock` support the import falls back to an
  existence check and works without the lock.
