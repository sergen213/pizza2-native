# Pizza Connection 2 Native

Runs your own copy of *Pizza Connection 2* (2001, also sold as *Fast Food Tycoon 2*) on 64-bit Linux without Wine or
Proton. The game has been rewritten as Linux source code; the original program does not run ([port status](docs/port-status.md)). The
import reads a few texts, pictures and tables out of it once.

**Status:** 0.2.0 is the first release without the original program: the game is rewritten completely. It can be imported, played, saved and
loaded with sound and videos. What was tested is in [TEST_RESULTS.md](TEST_RESULTS.md), what was not in [KNOWN_ISSUES.md](KNOWN_ISSUES.md).

- **Classic**: the 4:3 picture of 2001, sharp pixels, original timing.
- **Enhanced**: the city and restaurants fill windows from 4:3 to 32:9 without stretching, the picture is redrawn about 60
  times per second instead of 12, and edge scrolling is available. Game rules and speed stay the same.
- Vulkan or OpenGL, high refresh rates, any window size, fractional desktop scales, quick save (F6) and quick load (F8),
  overlay (F10), full screen (F11), screenshot (F12).
- A language model can play computer players against you, on a server of your own or through your own Claude Code or Codex: [docs/llm-opponent.md](docs/llm-opponent.md).
- Saves are exchangeable with the original program in both directions.

**Enhanced pictures: a second file, if you want it.** The game is complete without it: Classic mode, and Enhanced mode with the wide view and the original
pictures. The art pack `PizzaConnection2-Native-Art-1.tar` (888 MB) adds redrawn pictures for Enhanced mode: the towns (streets, buildings, trees,
traffic), the interface, the menus, and the backgrounds that let menus, recipes, statistics and the computer page fill wide windows. One click on
"Download enhanced pictures" in the launcher gets it; [INSTALL.md](INSTALL.md#enhanced-pictures) has the ways without the launcher. You need it only
once: it stays when you update the program. It is not in this repository and not under the GPL, see
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). `tools/art` makes a pack from your own copy. People and furniture are [postponed](ROADMAP.md).

**No original game files are included.** You need the GOG offline installer or an installed copy. Only the GOG version 1.004 is
supported; other versions are recognised by hash and refused.

## Requirements

- x86-64 Linux with a Vulkan or OpenGL driver
- for the AppImage: glibc 2.38 or newer

## Use

```sh
chmod +x PizzaConnection2-Native-*-x86_64.AppImage
./PizzaConnection2-Native-*-x86_64.AppImage
```

The launcher asks for the GOG installer on the first start and unpacks it itself; neither Wine nor a separate
innoextract is needed. `--help` lists the command line options.

Files are kept in `~/.local/share/pizza2-native` (game, saves, enhanced pictures), `~/.config/pizza2-native` (settings) and
`~/.local/state/pizza2-native` (logs). The XDG variables are respected.

## Build

```sh
scripts/install-deps.sh
scripts/build.sh
```

More in [BUILDING.md](BUILDING.md) and [docs/packaging.md](docs/packaging.md).

## Documentation

[Installation](INSTALL.md) · [Troubleshooting](TROUBLESHOOTING.md) · [Test results](TEST_RESULTS.md) · [Known issues](KNOWN_ISSUES.md) · [Security](SECURITY.md) ·
[Architecture](docs/architecture-decisions.md) · [Compatibility](COMPATIBILITY.md) · [Roadmap](ROADMAP.md) ·
[Performance](PERFORMANCE.md) · [Changes](CHANGELOG.md) · [Contributing](CONTRIBUTING.md)

## Licence

GPL-3.0, see [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). *Pizza Connection 2* and its
content belong to their owners. This project is not connected with them.
