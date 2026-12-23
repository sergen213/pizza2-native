# Pizza Connection 2 Native

Runs your own copy of *Pizza Connection 2* (2001, also sold as *Fast Food Tycoon 2*) on 64-bit Linux without Wine or
Proton. The program from your copy runs directly on the CPU; the Windows functions it needs are replaced by native ones.

**Status: in development, no release yet.** The original main menu runs; playing has not been verified. What has been verified is in [TEST_RESULTS.md](TEST_RESULTS.md), what is
missing in [KNOWN_ISSUES.md](KNOWN_ISSUES.md).

**No game files are included.** You need the GOG offline installer or an installed copy. Only the GOG version 1.004 is
supported; other versions are recognised by hash and refused.

## Requirements

- x86-64 Linux with a Vulkan or OpenGL driver
- a kernel with `modify_ldt`: the default on Arch, SteamOS, Ubuntu, Debian and Fedora
- for the AppImage: glibc 2.39 or newer

## Use

```sh
chmod +x PizzaConnection2-Native-*-x86_64.AppImage
./PizzaConnection2-Native-*-x86_64.AppImage
```

The launcher asks for the GOG installer on the first start and unpacks it itself; neither Wine nor a separate
innoextract is needed. `--help` lists the command line options.

Files are kept in `~/.local/share/pizza2-native` (game, saves), `~/.config/pizza2-native` (settings) and
`~/.local/state/pizza2-native` (logs). The XDG variables are respected.

## Build

```sh
scripts/install-deps.sh
scripts/build.sh
```

More in [docs/building.md](docs/building.md) and [docs/packaging.md](docs/packaging.md).

## Documentation

[Architecture](docs/architecture-decisions.md) · [Compatibility](COMPATIBILITY.md) · [Roadmap](ROADMAP.md) ·
[Performance](PERFORMANCE.md) · [Changes](CHANGELOG.md) · [Contributing](CONTRIBUTING.md)

## Licence

GPL-3.0, see [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). *Pizza Connection 2* and its
content belong to their owners. This project is not connected with them.
