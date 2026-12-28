# Troubleshooting

`IMAGE` stands for the AppImage; with a build of your own use `pizza2-native`.

```sh
IMAGE --self-test                        # game files, Vulkan, OpenGL, sound, save directory
IMAGE --safe-mode                        # OpenGL, window, original look
IMAGE --export-diagnostics report.txt    # report to attach to an issue; read it before you share it
```

| Symptom | Cause and remedy |
|---|---|
| "Cannot mount AppImage" | FUSE is missing or forbidden. Install `fuse3`, or start with `APPIMAGE_EXTRACT_AND_RUN=1 IMAGE`; that leaves 97 MB in `/tmp/appimage_extracted_*`, which you can delete after playing |
| "version `GLIBC_…` not found" | The system is older than Ubuntu 24.04, or the image was built directly on a newer system |
| "A part of the game's data is only in its program" | The imported game has no `fastfood2.exe`, and `program-content.bin` in the data directory is missing or damaged. Import the game again, or put the file back |
| The installer is refused | It must be complete, with all `.bin` files beside it. Download it again and compare the size |
| Files are damaged or missing | `IMAGE --verify-installation`, then `IMAGE --repair-installation SETUP.exe`. Saves are kept |
| "not supported" | Only GOG 1.004 is supported; the executable is recognised by its hash |
| No picture, or a wrong one | Try `--renderer opengl`, then `--renderer vulkan`; update the GPU driver |
| Redrawn art does not appear | The pictures are a second file, also after an update from 0.2.0: [INSTALL.md](INSTALL.md#enhanced-pictures). When they are installed, choose Enhanced under "Artwork" in the launcher |

Logs are in `~/.local/state/pizza2-native/logs`; `--log-level debug` writes more. Known problems:
[KNOWN_ISSUES.md](KNOWN_ISSUES.md).

In an issue give the distribution, kernel, GPU, driver and the output of `IMAGE --version`. Do not attach game files.
