# Changelog

## 1.0.0

- Play Pizza Connection 2 on Linux without Wine or Proton, in Classic mode or with the wide view in Enhanced mode.
- To update, replace the AppImage. Keep your game, saves, settings and any enhanced pictures installed separately.
  See the [installation and upgrade instructions](docs/release-notes/v1.0.0.md).

## 0.2.1

- The enhanced pictures are no longer inside the AppImage, which has 36 instead of 921 MB now. They are a file of their own,
  `PizzaConnection2-Native-Art-1.tar` (888 MB). The game is complete without it: Classic, and Enhanced with the wide view and the original pictures
- One click in the launcher downloads, checks and installs the enhanced pictures and switches them on. You can also download the file yourself and
  choose it there, or install it with `--install-art FILE`. "Remove" gives the space back
- The enhanced pictures stay when you update the program. **After an update from 0.2.0 or 0.1.0 you have to get them once**, because these versions had them inside

## 0.2.0

- Enhanced mode: the ten towns are redrawn: streets, squares, parks and water, houses, monuments, trees, street furniture, vehicles and the airship, at up to
  three times the size, with lit windows at night. People keep their original look
- Enhanced mode: the town moves evenly. Its pictures come in step with the screen, at 60 to 240 Hz, instead of twice at irregular times. Scrolling answers
  sooner, and drawing the town takes about half the time. On a slower computer it comes with every second or third picture of the screen, still evenly
- A language model can play computer players against you: any server with an OpenAI-style interface in your own network, such as Ollama, llama.cpp,
  LM Studio or vLLM, or your own Claude Code or Codex, which uses up your plan with its provider. Off by default; new page "Opponents" in the launcher, with a test of the connection; `--llm` and `--test-llm` on the
  command line. Every game is one conversation with each computer player, which is kept beside the saved game. How to: [docs/llm-opponent.md](docs/llm-opponent.md)
- The settings file can be read only by you while a key is stored in it
- Fixed in Enhanced mode: after about 20 minutes in a busy town, buildings, faces, letters and other pictures were missing. The game kept every outline of
  people behind buildings until the graphics card took no more pictures
- Enhanced pages and towns appear at once. The original pictures were seen for a moment whenever something was shown for the first time. Small
  pictures are now loaded right after the start, and the page before stays until the next is complete
- The redrawn pictures need about a quarter of the graphics memory, although there are many more of them: at most 566 instead of 2300 MiB in a window of
  2560x1440, also after a tour through all ten towns. They are stored in the formats BC1 and BC7, which graphics cards read directly
- The town is no longer black for a moment after a saved game is loaded, a new game begins or you come back to it. You see the picture before until the
  town is drawn. The original has this fault, too
- Enhanced towns and restaurants appear together with their redrawn windows
- Fixed in Enhanced mode: in some games the windows around the town lost their redrawn look after a few seconds, for as long as you stayed there
- After the window was minimized for a while, all redrawn pictures were loaded again. They stay now
- Fixed in Enhanced mode: the computer page in Rio had black sides
- Enhanced mode: guards have a photo on the page where you hire them. The original shows an empty frame
- Fixed a picture that is upside down with OpenGL and the Mesa driver, which AMD and Intel cards use. Vulkan and NVIDIA cards were not affected
- The game is rewritten as Linux source code. The program from your copy no longer runs: the import reads a few texts, pictures and tables out of it once,
  and afterwards `fastfood2.exe` is not needed any more. Saved games stay exchangeable with the original in both directions
- Fixed faults of the original: people and cars no longer get lost and wander off the map after they waited for each other, which
  could end the game after some time. Saved games in which that already happened repair themselves when they are loaded
- Fixed crashes of the original when you leave the town while zooming, enter a restaurant from far above, dismiss employees,
  click on a name of an earlier baking contest, have the page of a restaurant open while it closes, or when the kidnapper of an
  employee is shot
- Fixed further crashes of the original in long games: advertising for a restaurant that is given up, the balance of a restaurant that is
  gone, errand boys when no way leads to a guest, and towns in which a kind of building is missing
- Fixed the crashes of the original when you click on a page while its restaurant, warehouse, headquarters or employee is just disappearing
- Fixed a fault of the original: "yes" to a question could dismiss another employee, give up another restaurant, or build on the plot of a competitor when
  what the question was about had gone in the meantime. Now nothing happens then
- Fixed a crash of the original on the page of a criminal who works for nobody
- Chance is different after every start again, as in the original

## 0.1.0

- Runs Pizza Connection 2 (GOG 1.004) natively on 64-bit Linux, with sound, music and videos
- Launcher with import from the GOG installer, repair, settings, save backup and diagnostics, in English, German and Turkish
- Vulkan and OpenGL output for any window size, refresh rate and desktop scale
- Enhanced mode: wide city and restaurant views, about 60 pictures per second in the city, edge and keyboard scrolling
- Redrawn artwork for the interface, included in the release's AppImage and optional; with it, the menus, character
  selection, briefings, results, recipes, statistics and the computer page use the full width of wide windows
- Quick save and quick load, optional game speeds from 1x to 8x
- Lost clicks and lost distance while dragging the map are fixed
- Fixed a crash of the original when another page is opened while furniture is on the pointer
