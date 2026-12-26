# Changelog

## Unreleased

- A language model can play computer players against you: any server with an OpenAI-style interface in your own network, such as Ollama, llama.cpp,
  LM Studio or vLLM. Off by default; new page "Opponents" in the launcher, with a test of the connection; `--llm` and `--test-llm` on the
  command line. It remembers its plans in a file beside the saved game. How to: [docs/llm-opponent.md](docs/llm-opponent.md)
- The settings file can be read only by you while a key is stored in it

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
- Fixed faults of the original: people and cars no longer get lost and wander off the map after they waited for each other, which
  could end the game after some time. Saved games in which that already happened repair themselves when they are loaded
- Fixed crashes of the original when you leave the town while zooming, enter a restaurant from far above, dismiss employees,
  click on a name of an earlier baking contest, or have the page of a restaurant open while it closes
- Chance is different after every start again, as in the original
