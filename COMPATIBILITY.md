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
| CachyOS, kernel 7.4 | verified | verified: import, play, save, restart, load |
| Ubuntu 24.04 | configuration checked | launcher starts in a clean root file system (on the host's kernel) |
| Arch, SteamOS 3.10, Debian 13, Fedora | configuration checked | expected |
| Ubuntu 22.04, Debian 12 | – | no, glibc is too old |
| Kernel with `ia32_emulation=0` | verified with a prototype in a virtual machine | unverified |
| Flatpak without `--allow=multiarch` | no, from its source code | – |
| ARM, 32-bit x86 | no | no |

## Graphics

| GPU | Vulkan | OpenGL |
|---|---|---|
| NVIDIA GTX 1080 Ti (580.196.11) | verified | verified |
| AMD, Intel, Steam Deck | unverified | unverified |

## Display and input

Real pointer input through the compositor (KWin, Wayland), every click on the intended pixel:

| Window | Desktop scale | Mode |
|---|---|---|
| 1920x1080, 2560x1440, 3840x2160, 3440x1440, 2560x1600, 1280x800 | 100, 125, 150, 175, 200 % in turn | Classic |
| 1920x1080, 3440x1440, 5120x1440, 1280x1024, 1080x1920 | 100 % | Enhanced |
| 2560x1440 | 150 % | Enhanced and Classic |
| 1280x800, 2560x1600, 1920x1080, 3440x1440, 5120x1440 at 100 %, 2560x1440 at 150 % | as listed | Enhanced, main menu at the right edge, Vulkan and OpenGL in turn |

## Saves

Verified in both directions with the original program under Wine; details in
[docs/compatibility-matrix.md](docs/compatibility-matrix.md) and [docs/save-compatibility.md](docs/save-compatibility.md).
