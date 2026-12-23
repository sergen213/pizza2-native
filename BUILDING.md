# Building

```sh
scripts/install-deps.sh          # Arch, CachyOS, Ubuntu, Debian, Fedora; --check only reports
scripts/build.sh                 # builds and tests build/linux-release
build/linux-release/src/launcher/pizza2-launcher
```

No game files are needed. Presets, options, distribution notes and what was tested: [docs/building.md](docs/building.md).

An AppImage that runs on glibc 2.39 and newer (needs podman, docker or bubblewrap):

```sh
packaging/build-in-container.sh
packaging/smoke-test.sh dist/PizzaConnection2-Native-*-x86_64.AppImage
```

Contents, checks, licences and source code: [docs/packaging.md](docs/packaging.md).
