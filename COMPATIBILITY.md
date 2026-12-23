# Compatibility

Values: **verified** (evidence in [TEST_RESULTS.md](TEST_RESULTS.md)), **expected** (requirements checked, not run),
**unverified**, **no**.

## Game versions

| Version | Executable | State |
|---|---|---|
| GOG 1.004, build 20623 | sha256 `18cfd32e…9922fd` | the target; see TEST_RESULTS for what runs |
| GOG 1.006 German | JoDka22's patch reports the same hash for its German copy | unverified |
| Steam | not available for comparison | unverified |
| CD versions | – | unverified |

## Systems

| System | Kernel support | AppImage |
|---|---|---|
| CachyOS, kernel 7.4 | verified with a prototype | starts with stub programs |
| Ubuntu 24.04 | configuration checked | starts with stub programs in a clean root file system |
| Arch, SteamOS 3.10, Debian 13, Fedora | configuration checked | expected |
| Ubuntu 22.04, Debian 12 | – | no, glibc is too old |
| Kernel with `ia32_emulation=0` | verified with a prototype in a virtual machine | unverified |
| Flatpak without `--allow=multiarch` | no, from its source code | – |
| ARM, 32-bit x86 | no | no |

## Graphics

| GPU | Vulkan | OpenGL |
|---|---|---|
| NVIDIA GTX 1080 Ti | see TEST_RESULTS | see TEST_RESULTS |
| AMD, Intel, Steam Deck | unverified | unverified |
