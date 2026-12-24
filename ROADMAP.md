# Roadmap

A step is done when [TEST_RESULTS.md](TEST_RESULTS.md) shows the evidence, not when the code exists.

| Step | Done when |
|---|---|
| 1. Import | the GOG installer is imported from the launcher in the AppImage; validation and repair work |
| 2. Start | the original executable reaches the main menu through the native host |
| 3. Play in Classic mode | a new game can be played, saved and loaded, with sound and videos |
| 4. Compare | menus, timing, saves and economy were compared with the original under Wine |
| 5. Presentation | smooth output at the display's rate, correct mouse mapping at every window size |
| 6. Enhanced mode | widescreen city and restaurant; replacement art for the UI, the menus and the pages of a game |
| 7. Stability | long sessions, suspend, display changes, missing audio device |
| 8. Release | clean-system test of the AppImage, source offer for LGPL libraries, approval by the owner |

Later: other game versions (Steam, German GOG 1.006), Steam Deck controls, Flatpak.

## Postponed at the owner's request

On 2026-12-23 the art enhancement was limited to the UI (panels, buttons, tabs, icons, sidebar and status bar) and the
main menu. Everything else is shown with its original pixels in Enhanced mode. Deferred, to be resumed later:

- city ground pictures and buildings
- people and vehicle animations
- furniture and restaurant interiors
- portraits and character parts
- pizza ingredients and dough
- fonts
- a neutral backdrop image for windows that a screen does not fill (`backdrop.png`; the program already supports it).
  Until then films, credits and portrait windows keep black bars in Enhanced mode.

Added since: backgrounds for wide windows of character selection, free game, briefings, results, recipes, statistics and the
computer page.

The generator scripts stay in `tools/art`; what was already generated stays on the development machine, outside the
repository.
