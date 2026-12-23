# Installation audit

Subject: the 52 files imported from GOG 1.004 English. Startup, registry layout and the working directory are described in
[executable-versions.md](executable-versions.md), file formats in [resource-formats.md](resource-formats.md), saves in
[save-compatibility.md](save-compatibility.md), imported libraries in [dependencies.md](dependencies.md).

## Files

| File | Bytes | Role |
|---|---|---|
| `fastfood2.exe` | 1,568,768 | game |
| `binkw32.dll` | 291,840 | Bink video 1.0t by RAD Game Tools |
| `language.ldf` | 123,641 | interface text |
| `Resources/main.pak` | 50,439,167 | sprites, fonts, pictures, tables |
| `Resources/iso.pak` | 153,087,393 | city and restaurant graphics |
| `Resources/movie.pak` | 143,582,272 | videos |
| `Resources/sound.pak` | 101,793,940 | music, effects, speech |
| `Resources/update.pak` | 245,120 | searched before `main.pak` |
| `Isokarten/` (41 files) | 3,568,636 | 25 maps, 15 styles, `palette.db` |
| `texture.dat`, `cs.txt`, `FAST FOOD TYCOON II.VER` | 2,865 | the executable does not contain these names |

## Executable

| Item | Finding |
|---|---|
| Architecture | PE32 i386, GUI, base 0x400000, no relocation table, no export or TLS directory |
| Sections | `.text` 0x15AABC, `.rdata` 0x6758, `.data` 0x15000, `.rsrc` 0x66C8 |
| Compiler | linker 6.0 (Visual C++ 6), linked 2000-12-15 |
| Version resource | Software 2000, "Software 2000 Pizza2", 1.0.0.1 |
| SHA-256 | `18cfd32e0ac5d6d98162ec016e058a2b51808d9ca49ebee933ce3166ff9922fd` |

## What it needs from the system

| Need | Evidence | Consequence for the port |
|---|---|---|
| Fixed address, 32-bit pointers | no relocations | image is mapped at 0x400000 and run in 32-bit mode |
| Case-insensitive names | shipped `Resources`, `Isokarten`, mixed `.STY`/`.iso`; code uses `%sresources\%s`, `save\games\…` | `resolve_nocase()`, ASCII only |
| Program directory as working directory | `chdir` at 0x403FDF | the host sets it |
| Write access for `Save\{Games,Menu,Piz}` | `mkdir` after the `chdir` in WinMain | redirected to the save directory; the installation stays read-only |
| `HKLM\SOFTWARE\Software2000\Pizza Connection 2` | 0x4031B0, called from 0x406BB0, 0x406CD0, 0x4CB950, 0x4CBA60 | emulated |
| DirectDraw 16-bit, 800×600 | window rectangle set at 0x404420 | native `ddraw` implementation |
| `timeGetTime`, `QueryPerformanceCounter` | imports | see [timing-analysis.md](timing-analysis.md) |
| Western single-byte text | `language.ldf`, `cs.txt` | conversion at the host border |

The game never opens a shipped file for writing: the known write targets are saves, recipes, menus, screenshots and two
developer files ([save-compatibility.md](save-compatibility.md)). Shipped files can therefore be validated by hash at any time.

Two archive locations are tried: `<program directory>\resources\` and `<drive>:\resources\` (0x404460). The second one is the
CD of the retail version and is not needed with the GOG files.

## Compatibility components

None are included. DirectX redistributables and GOG helpers are in the installer but not among the game files
([installer-analysis.md](installer-analysis.md)).
