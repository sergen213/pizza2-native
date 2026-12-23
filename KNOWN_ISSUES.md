# Known issues

## Not verified yet

- Playing a complete game.
- The Steam version and the German GOG version. Executables other than GOG 1.004 are refused.
- Steam Deck, AMD and Intel GPUs.

## Limits by design

- x86-64 only; `modify_ldt` must be allowed. Flatpak needs `--allow=multiarch`.
- `fsin`, `fpatan` and `fyl2x` come from the CPU, so the last bit may differ between AMD and Intel, as on Windows.

## Packaging

- An image built directly on CachyOS needs a new glibc and an x86-64-v3 CPU. Use the container build to share it.
- The source offer for bundled LGPL libraries is not automated.
- Mounting through FUSE has not been tested; the tests used `APPIMAGE_EXTRACT_AND_RUN=1`.
- GNOME on Wayland draws no title bar for the game window when libdecor is missing on the host (inferred from SDL's design).
