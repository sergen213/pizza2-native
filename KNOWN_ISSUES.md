# Known issues

## Not verified

- A campaign played from start to end. The longest single sessions were 10 minutes, one of them at 8x speed.
- Suspend and resume, changing monitors while playing, and a system without any sound device.
- Edge scrolling and controllers with real devices. Keyboard scrolling was tested.
- AMD and Intel GPUs, Steam Deck, and any machine other than the one in [TEST_RESULTS.md](TEST_RESULTS.md).
- The Steam version and the German GOG version. Executables other than GOG 1.004 are refused.
- Comparison with real Windows. The reference was the original program under Wine 11.23.
- Late games with many large restaurants at 8x speed.

## Native port

- A copy of the game without `fastfood2.exe` cannot be imported: some texts, pictures and tables are only in there. After the import the
  file is not needed any more.
- Films and sound no longer use the original libraries. They were compared by their data, not by ear on a real sound device.
- Some rewritten functions were read or run but not compared one by one; port status names them.

## Enhanced mode

- Screens that the original draws as a fixed 800x600 picture (menus, character selection, briefings, results, recipes,
  statistics, computer) fill wide windows only with an art pack, as in the release's AppImage: what continues them to the sides does not exist in the
  original files. Without a pack they are centred with black bars. Films and credits always keep them.
- In wide menus the page behind "Please wait a little..." stays in colour; the original turns it grey.
- With an art pack, the interface, the menus and the backgrounds of these pages are redrawn. City, people, furniture, portraits and ingredients keep
  their original pixels. 23 interface pictures stay original because their generated versions were not good enough.
- From about 21:9 on, the texture of the status bar visibly repeats and small rooms have wide dark margins.
- The farthest zoom needs about 20 ms per redraw, so the city moves at about 50 pictures per second there.
- After changing the window size or a graphics reset, a static screen shows original pixels until the game redraws it.

## Behaviour of the original

- Quitting from the main menu ends the game without a question.
- Quick load always returns to the city view.
- Damage inside a save that keeps all section sizes is not noticed: the format has no checksum.
- One crash of the original is fixed: opening another page while furniture is on the pointer.

## Limits by design

- x86-64 only, and the first 2 GiB of the address space must be free for the game: its objects keep the pointers of 32 bits that saved games and
  tables were made for.
- Hotkeys cannot be changed. The launcher has no "Continue" button; use "Continue game" in the main menu.

## Packaging

- An image built directly on CachyOS needs a new glibc and an x86-64-v3 CPU. Use the container build to share it.
- On Fedora 45, Arch, openSUSE Tumbleweed and Debian 13 only the start of the program and the connection to a language model were tried, in
  bare root file systems on the kernel of the test computer, not on installed systems.
- `https://` addresses of a language model need the package `ca-certificates` of the system. A self-signed certificate is refused, and
  there is no switch to accept it.
- Mounting through FUSE has not been tested, because the test session refuses mounts; the tests used `APPIMAGE_EXTRACT_AND_RUN=1`.
- The GitHub workflows have never run.
- GNOME on Wayland draws no title bar for the game window when libdecor is missing on the host (inferred from SDL's design).
