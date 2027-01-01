# Save compatibility

Target: GOG 1.004 `fastfood2.exe`. The format was read from the code and checked against four saves made by the original
under Wine (`.local/saves-reference`): header, directory order, end marker and entry 7 = size all match.
"Live" = tested in the native build. "Inferred" marks conclusions.

The native save and load routines use the original format. The host chooses where the files are stored, protects writes
and finds original saves.

## 1. Files the game writes

All paths are relative to the current directory (the program directory after start-up).

| File | Written by | Content |
|---|---|---|
| `save\games\save_%03d.piz` | 0x487520, manual and Ctrl+Q | game |
| `save\games\auto_%03d.piz` | 0x487520 from 0x48B570 | automatic save, same format |
| `save\piz\%s.piz` | 0x498930 | one recipe: dword 0x2E, then the recipe (0x510640) |
| `save\menu\%s.men` | 0x49B8D0 | menu: dword 0x2E, count, recipes |
| `pizza_shot%d.tga` | 0x405D3C | screenshot (Ctrl+P), first free number |
| `profile.txt` | 0x403711 | never in practice: the flag 0x57B558 is read at four places and written nowhere |
| `C:\test.spr` | 0x52A71C | developer code; whether players can reach it was not checked |
| a file chosen in a dialog | 0x531FE0 | developer dialog, windowed mode only |

Registry: `Options` and `Sound` (`executable-versions.md`, section 3). No high-score, profile or campaign progress file
was found; campaign state is inside the game save (inferred).

Directories are created at start-up as `Save`, `Games`, `Menu`, `Piz` but opened as `save\games` and so on: **lookup must
ignore case**.

## 2. Slots, list, delete

* A new save takes the first `save_%03d` that `fopen(…, "rb")` cannot open, from 0 (0x4A13E0). The number is not
  limited to three digits.
* Overwriting keeps the number of the selected entry. A renamed file such as `save_backup.piz` cannot overwrite a numbered slot.
  Import it through the launcher to give it a free slot. Ctrl+Q writes again to the slot used last in this session.
* The list (0x4A1570) uses `FindFirstFileA`/`FindNextFileA`, reads 0xF0 bytes and shows a file only if the magic matches.
* Delete is `_unlink` after a question (0x4A0FC8, 0x4A1EB6, 0x4CE15D).
* Recipes are loaded by their **position in the enumeration** (0x498BD0), so the host must return names in a stable
  order: sort them case-insensitively, as NTFS does.

## 3. Game file format

Little-endian, no compression, no encryption, **no checksum**.

### 3.1 Header, 0xF0 bytes

| Offset | Size | Field |
|---|---|---|
| 0x00 | 64 | title (Windows-1252, NUL-terminated) |
| 0x40 | 64 | company name |
| 0x80 | 64 | name of the player character |
| 0xC0 | 1 | number of companies |
| 0xC1 | 6 | slot: 0 none, 1 player, 2 other |
| 0xC8 | 4 | hour |
| 0xCC | 4 | minute |
| 0xD0 | 4 | quarter 0..3 |
| 0xD4 | 4 | year |
| 0xD8 | 16 | `SYSTEMTIME` of the save, local time |
| 0xE8 | 4 | 0x11 |
| 0xEC | 4 | magic 0x13738317 (0x48769A) |

### 3.2 Payload (writer 0x487B50, reader 0x488110)

| Offset | Content |
|---|---|
| 0xF0 | directory: 8 dwords, absolute file offset of the **end** of each section |
| 0x110 | format version, 0x2E |
| 0x114 | 0x5B8 bytes copied from 0x57BB20 (game settings) |
| 0x6CC | game fields, 12 subsystem blocks, clock, statistics, iso engine |
| then | iso maps, characters, cities, persons, cars, players (6), companies (6), AI slots, current branch, extra block 0x487940 |
| last 4 | end marker 0x2A |

Directory index → section: 0 cities, 1 iso maps, 2 characters, 3 players, 4 cars, 5 companies, 6 persons, 7 end of
file. It is first written as zeros and filled in at the end by seeking back to 0xF0 (0x488097). Entry 7 = 0 therefore marks
an interrupted save, and entry 7 of a good file equals its size.

### 3.3 Raw structures and pointers

* The AI block is a dword 0x168 followed by six raw 0x168-byte records (0x4F6E20). They contain old **32-bit
  pointers**, which the loader replaces after reading (0x4F6FB0: record +0x30, +0x34; it also resets +0x04). The pointer width is that
  of the original code, which the port keeps.
* Other objects are written field by field and referenced by id or index (inferred from the readers, not checked for
  each field). Stale values in saves are harmless as long as the original loader reads them.
* Uninitialised stack or padding bytes may be present, so two saves of the same state need not be identical (inferred).
* No path is stored in the parts that were read.

## 4. Validation by the game

| Check | Where |
|---|---|
| magic | only in the list; **the loaders do not check it** |
| directory entry 7 ≠ 0 | 0x488110 |
| version > 0x28 | 0x488110; no upper limit |
| position after a section = its directory entry | iso maps, characters, cities, persons, cars, players. Not for companies and AI |
| counts | characters < 1 000 000; persons and cars ≤ 100 000 |
| stream error | after each object |
| end marker 0x2A | last |

Damage inside a section that keeps its length is not detected.

What happens on failure:

* From the main menu (0x404AF0) a message with the failing part appears. If objects had already been replaced
  (game+0x2E24 ≠ 0) the quit event is set and **the program ends** (0x404D6B).
* In a game (0x4A0B80) the running game was already discarded by then, so it cannot continue (inferred).

The native build therefore checks the file before the original loader runs (section 7.2).

After loading, the clock period is forced back to 3125 ms (0x4DD616), whatever the file says.

## 5. Autosave (0x48B570)

* A counter advances once per 60 s of real time, only while the game is not paused and the options view is not open.
* Settings in `Options`: +0x148 minutes (list at 0x568D88: 1, 2, 5, 10, 15, 20, 25, 30, 45, 60, 120; −1 = off; default 5),
  +0x14C counter, +0x150 number of slots (1 to 30, default 4), +0x154 next slot. They persist in the registry, so the rotation continues in
  the next session, across different games: automatic saves of another campaign are overwritten.
* The clock is paused while writing. Saving runs on the main thread and blocks input.

## 6. Weak points of the original writer

1. The target is opened with truncation (mode 0x82, 0x487787). A crash, full disk or power loss destroys the old save.
2. The stream state is read before the final flush (0x4878AE..0x4878CC). An error in that last flush is not reported.
3. If the open fails and the file is read-only, the attribute is removed and the file overwritten (0x4877B5..0x487814).

## 7. Host design

### 7.1 Location

Redirect every relative path whose first component is `save` (any case) and `pizza_shot*.tga` to the user's save
directory. This must also cover `mkdir`, `chdir Save`, `chdir ..`, `FindFirstFileA`, `DeleteFileA` and
`Get/SetFileAttributesA`. `chdir ..` must return to the virtual program directory, not to the parent of the real save
directory. The installed game data stays read-only.

### 7.2 Safe writing and loading (`src/win32/files.cpp`, `src/game/saves.cpp`, `src/game/save_format.cpp`)

Writing, for every file below `save\` that the game creates or truncates:

1. The data goes to `.<name>.tmp` in the same directory. The old file stays visible until the end.
2. On close: `fsync`; for `save\games` the structural check below; the old file becomes `<name>.bak` (one generation); `rename`;
   `fsync` of the directory.
3. On any error the temporary file is deleted, the old file stays and the user sees a message.
4. Temporary files of a killed process are removed at the next start.

Check: size ≥ 0x6CC, magic, version 0x29..0x2E, directory entries rising in file order, entry 7 = size, end marker. It runs
before a load from the main menu (0x404AF0), from the page in the game (0x4A0B80) and before a quick load. The same checks
and rival-memory lookup apply to `.piz`, `.PIZ` and mixed-case extensions. A refused file
shows its reason in the game's own window; the running game continues. **Damage that keeps all section sizes is not detected**,
because the format has no checksum.

Quick save and quick load run on the game's main thread between two passes of its main loop, only in views 1 to 7 and
not while a modal dialog is open (requests expire after 2 s). The slot is `save_999.piz`, title "Quicksave", also listed on
the normal pages. A quick load first opens the system view, because loading frees the objects the restaurant views use,
and ends in the city.

`autosave_minutes` sets +0x148 to the nearest value the options page offers, once, after the options were read.

### 7.3 Import of original saves

Sources, searched ignoring case and opened read-only:

* `<original installation>\Save\{Games,Menu,Piz}`
* `%LOCALAPPDATA%\VirtualStore\<path without drive>\Save\…`: Windows redirects writes there when the game is in
  `Program Files` and runs without administrator rights (general Windows behaviour, not observed for this game)
* the same folders inside a Wine or Proton prefix

| Type | Accept when |
|---|---|
| Game | size ≥ 0x6CC, magic, version 0x29..0x2E, directory entries inside the file and rising in the order iso maps, characters, cities, persons, cars, players, companies, end; entry 7 = size; last dword 0x2A |
| Recipe | first dword 0x2A..0x2E (0x498CCC..0x498CD8) |
| Menu | first dword is a plausible version; lower limit not checked, warn instead of refusing |

Copy to the next free slot, never over an existing file, keep the original bytes and time stamp, and skip a file whose
hash is already present. Report every refused file with the reason.

Version 0x2E is the only one this executable writes. The reader accepts 0x29 and above; differences between those
versions were not analysed.

### 7.4 Language

Saves hold names as Windows-1252 text. Loading a German save in the English version should work (inferred: the version
number is the same and the GOG executable is identical), but has not been tried.

## 8. Tests

| Test | Result |
|---|---|
| Four Wine saves (new game, leased branch, open restaurant, campaign) loaded from the main menu, run at 8× for 5 s, saved again | all loaded and ran; new files pass the check |
| Two native saves loaded in the original under Wine, one from the main menu and one from the page in the game | both loaded with the right clock and ran on |
| Quick save, 4 s at 8×, quick load; from views 1, 7 and 6 | clock back at the saved step; load 128 to 147 ms, save 51 to 66 ms |
| Save right after a load, compared with the loaded file | characters, cities, players, companies identical; maps, persons, cars and AI slots differ by animation state that moved on |
| Save file cut in half: quick load, page in the game, main menu | refused with a message; the running game continues, or the main menu returns |
| Process killed (`SIGKILL`) 12 times during continuous saving | current file and `.bak` complete every time; leftovers removed at the next start |

Not tested: a full disk, power loss, saves of other versions, damage inside a section.
