# Known issues

## Not verified

- A campaign played by hand from start to end. Scripts played missions, campaigns and free games of up to 50 days, see [TEST_RESULTS.md](TEST_RESULTS.md).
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
- Some rewritten functions were compared through their callers. Coverage of a function does not imply that every branch was exercised; see [port status](docs/port-status.md).

## Enhanced mode

- Screens that the original draws as a fixed 800x600 picture (menus, character selection, briefings, results, recipes,
  statistics, computer) fill wide windows only with the art pack, a [second file](INSTALL.md#enhanced-pictures): what continues them to the sides does
  not exist in the original files. Without the pack they are centred with black bars. Films and credits always keep them.
- In wide menus the page behind "Please wait a little..." stays in colour; the original turns it grey.
- With the art pack, the towns, the interface, the menus and the backgrounds of these pages are redrawn. People, furniture, portraits and ingredients keep
  their original pixels. Small writing on signs in the town, which cannot be read in the original either, can look like invented letters. 23 interface pictures stay original because their generated versions were not good enough.
- From about 21:9 on, the texture of the status bar visibly repeats and small rooms have wide dark margins.
- The farthest zoom needs 5 to 11 ms per redraw: on the test computer the town came 55 to 83 times per second there on a screen of 165 Hz.
- The even picture needs 15 to 21 % more of the processor than before. A limit of 60 pictures per second (launcher, or `--fps-limit 60`) lowers that.
- OpenGL is not fully even at 165 Hz with NVIDIA; Vulkan is.
- After changing the window size or a graphics reset, a static screen shows original pixels until the game redraws it.

## Behaviour of the original

- Quitting from the main menu ends the game without a question.
- Quick load always returns to the city view.
- Damage inside a save that keeps all section sizes is not noticed: the format has no checksum.
- The faults of the original that are repaired are listed in the [port status](docs/port-status.md#faults-of-the-original-that-are-repaired).

## Language model as opponent

- With one opponent a model with 35 billion parameters was about as good as the computer player of the game, with three opponents it was worse. These were
  few games of 10 days against a script. Other models, human players and longer games were not tried.
- At high game speed a slow model makes few decisions; the daily business goes on without it.
- Percentages of prices that the model has set are kept in a file beside the saved game. Without that file the usual prices apply.

## Limits by design

- With the redrawn pictures the game needs up to 0.57 GB on the graphics card in a wide window of 2560x1440, and more on a card without BC7
  pictures. With an own pack of PNG files it can be more than 2 GB; on cards with less than 6 GB it loads fewer of these ahead.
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
