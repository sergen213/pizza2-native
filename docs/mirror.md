# High-resolution mirror

Code: `src/mirror`. Hooked functions and their arguments: `draw-hooks.md`.

## How it works

1. `recorder.cpp` hooks 29 functions of the game. Each handler runs the original, then notes what it drew. Pixels are
   copied out of guest memory only when an image is new or changed.
2. `ddraw.cpp` calls `publish_frame()` when the primary surface changes. The iso view is published when the game has
   composed it.
3. `replay.cpp` (own thread) draws every frame twice: in software at 800x600 with the game's exact blend rules, and as GPU
   operations at N times the size with replacement art.
4. The software result is compared with the guest picture **in every frame**. Differing rectangles are taken from the guest
   pixels, and the images involved are read again. A wrong or unrecorded draw therefore costs sharpness, not correctness.
   An image that is involved more than three times is always taken from the guest pixels, without its art. So a difference that comes back
   with every redraw has to be repaired, however small it is.
5. `player.cpp` runs the operations on the main thread. `Options::on_ready` announces new work. A town that would be seen too early waits there
   (`timing-analysis.md`, section 10).

Original pixels are point sampled at the layer scale and stay as sharp as in Classic. Only replacement art, and city
views zoomed out further than the layer scale can show, are filtered.

| Case | Treatment |
|---|---|
| Canvases (sprites the game draws into) | kept as a list of draws and replayed at high resolution, with their colour key |
| Copies of the screen (window backgrounds) | GPU copy of the layer |
| Films | guest pixels of each frame |
| Slider bars, grey loading background | guest pixels, because they are made by pixel loops |
| Lines, discs | the pixels that have the drawn colour |
| City ground | picture and baked shadows are separate: replacement ground is multiplied with one shade for each original pixel, see "City ground" |
| Recoloured or rotated images | art of the base image, recoloured or turned the same way |
| Light | light plane of the guest, one value per original pixel |
| People behind buildings | normal draw at the first pass; the outline comes from the guest buffer |
| Sprite cursor | drawn on top, never part of the layer |

The hook makes the game redraw the complete iso view on every tick (`view+0xf4` = 1). The game's own partial redraw misses
some changed decorations and leaves pieces of two pictures: 14240 differing rectangles in 685 mostly zoomed-out views.
With complete redraws there were none. Time per tick, partial and complete: 18.4 and 20.3 ms at the farthest zoom.

## Replacement art

Format: comment in `src/mirror/mirror.h`. A pack holds PNG files, or finished ones (`.bc7` and `.bc1`, `src/formats/blocks.h`) that `tools/art/bc7` makes of them.

| | PNG | finished |
|---|---|---|
| On the card | RGBA8, the card makes the smaller levels | BC7 with all levels, a quarter of it |
| Card without BC7, picture that the game has recoloured or turned | the same | decoded on a background thread, then as PNG |
| Pages | loaded ahead, stay | loaded when they are shown; the last three or so stay |

Of our present pack the game recolours the roofs of restaurants, stores and headquarters, in the colours of the companies. These are pixels on the card.

Files are read on three background threads. What is needed now comes first; meanwhile the other art is loaded ahead, two files at a time and at most
about 8 MiB for one frame of the player. Single pictures come first, then the pages around the main menu, then those of the towns. What the index of a pack
lists as `pages` is left out.

A page appears with all of its art. Until then the page before it is seen, at most 3 s for the first page and 1 s for a later one. A town or a restaurant
waits in the same way when it opens, at most 3 s because it shows many more pictures than a page. Afterwards it does not wait for the art of what comes into
the view, which would stutter: the original is shown until the file is ready, then the game redraws its screen once. Nothing waits for art that is
missing in the pack or cannot be read. Only the picture waits; input, sound and the game go on.

In both looks the game itself shows no town before its map has been drawn for the first time (`sim::waits_for_map()`). The map is drawn on another
thread than the windows, and after loading the town was black for up to a second.

Textures that the present frame does not use are dropped above a limit: the game's own pictures first, then pages, then what stands in towns, other art last. All sizes
count the smaller levels.

| Pack | Limit |
|---|---|
| PNG files | a third of the card's memory, at least 683 MiB and at most 2 GiB; 1.33 GiB when its size is unknown (OpenGL) |
| with a list of pages | 192 MiB, of which 48 MiB are for pages and 84 MiB for what stands in towns; four times as much without BC7. Less on a card below 2.3 GiB |

Loading ahead stops at 7/8 of the limit. When a card refuses a picture, the limit is halved and nothing is loaded ahead any more. The layers and the ground
of a town are not in these numbers.

### What stands in a town

Houses, monuments, trees, street furniture and traffic have `object` in the index. They are never loaded ahead. `towns` lists for each city what its map holds. All of that is
loaded when the city opens, before the town is seen, so nothing is read while the user moves the view; what only stood in the city before is given back first. What somebody builds
is not in the list and comes when it is seen, or lies just outside the view, and so does the balloon. On a card below 2.3 GiB nothing is loaded before it is seen.

Objects have three times the size of the original, lit windows and the body of the balloon two times. A city's list takes 66 (Rio) to 81 MiB (London), so all of it stays while
the city is open. Measured in Berlin over 70 s of moving the view, near and far: 1 MiB of object art was uploaded.

### City ground

The index names the streets of a city under `grounds`. The file is read on a loader thread when the city opens, never ahead, and the town waits for it like for
its other art. When the city is closed, or another one is loaded, the card gets it back; so there is only one at a time. While it is shown, the original picture is not on the card,
only its shades (11 MiB). It does not count in the limits above and is not dropped with the art that was not used for long.

A town brings about 60 MiB at once. Only 24 MiB of the memory for uploads are on the card, the rest is in the computer's memory. Before, each change of the city took
160 MiB more for some seconds. Measured over five changes between Berlin and London: the allocations on the card stay between 344 and 360 MiB from the first one on. Over the main menu, the page for a free game, every page of a town, both
zooms, a restaurant and a second city the whole process takes at most 466 MiB with the grounds, and 537 MiB with the objects of the towns too.
Three rounds through all ten cities, with every page, by day and by night, take at most 566 MiB, and the later rounds need no more than the first: an image from 768 KiB on has
memory of its own. Without that, small pictures settled in the holes that pages left in the shared blocks, and the process grew to 698 MiB.

It has three times the size of the original, 12288x6144, in BC1: 48 MiB on the card, half of BC7. Grain of stone and grass hides what BC1 loses. On the screen (2560x1440, zoom 0)
it was 40.4 dB from the picture without loss; BC7 at 2.5 times the size, which takes 67 MiB, 35.3 dB.

The largest level is left out (then the ground has 1.5 times the size of the original) when the card takes no texture of that size, on a card below 2.3 GiB, and on one without BC1,
where the file becomes pixels: 96 instead of 384 MiB. A PNG ground that is too large for the card is not used.

A player that does not run, for example in a minimized window, gets nothing after 90 batches, and of those only the
textures. When it runs again it gets new layers; its textures stay, and its last picture is shown until the new one is complete.

Measured with our pack before it had grounds and objects of the towns, in a window of 2560x1440 on the development machine, Vulkan, through the main menu, all pages, a town and a restaurant:

| | PNG | finished |
|---|---|---|
| Card memory of the process, at most | 2300 MiB | 479 MiB |
| of that all textures and layers, at most | | 291 MiB |
| Single pictures ready after the window opens | 5.0 s (with the pages) | 0.6 s |
| A page that is not on the card appears after | 130 to 230 ms | 9 to 19 ms |

Without BC7 the finished pack takes at most 967 MiB, and a page 83 to 165 ms. Without any art the process takes 76 MiB.

## Checking

`PC2_MIRROR_VERIFY=1` logs every difference with the draws that cover it. `recorder_stats().fallbacks` counts them.

Measured on the development machine (GTX 1080 Ti) with the click paths of `scripts/reference/paths`:

| Path | Frames | Iso views | Differences |
|---|---|---|---|
| menus (options, continue, credits, character, campaign, free game) | 504 | 0 | 0 |
| city (panels, scrolling, both zooms, leasing) | 1511 | 1265 | 0 |
| restaurant | 1444 | 1200 | 0 |
| pizza editor | 298 | 52 | 0 |
| statistics | 611 | 359 | 0 |
| system (settings, save, load, end, results) | 665 | 362 | 0 |
| city, 1066 wide | 1447 | 1251 | 0 |
| restaurant, 1066 wide | 1413 | 1208 | 0 |

Cost: recording 0.2 to 0.4 ms per frame on the guest threads; replay thread 0.4 to 1.1 ms per frame, 2.2 ms at the farthest
zoom; `Player::update()` 0.1 to 2 ms on average, up to 33 ms when large replacement pictures are uploaded.

At scale 1 the GPU layer was compared with the guest picture on 12 city screens. Nine are within two colour steps (dither,
alpha rounding). The two zoomed-out ones differ because pixels are filtered instead of skipped, and one was taken while
the scene moved.

## Limits

- Not covered by the runs: mission briefing, video scene, won campaign, sprite cursor pixels (left out of the comparison).
- Text in canvases that a pixel loop changed afterwards falls back to guest pixels.
- Uploading a large PNG picture happens in one step on the main thread and can miss a display refresh.

## Split menu in wide windows

The main menu, character selection, free game, briefings and results are 800x600 pictures with the button column baked into
them. In windows wider than 4:3, Enhanced shows the
column (x >= 596) at the right edge of the window and the picture in the middle of a scene that has no column.

- The art pack describes it under `menus` (`src/mirror/mirror.h`): `scene` pieces, `overlay` pieces that belong to the
  column but start left of it (icons, notch), and `replace`: versions of the picture and of the page background without the
  pizza that shines through the column. Without this entry, and at 4:3 or narrower, the menu stays in one piece.
- The replay reports a split only when all pieces are loaded, the replacing pictures were used for everything on screen,
  and the picture left of the split is untouched. A message box there puts the menu back into one piece.
- An entry with `"live": true` also shows the page's own layer left of the split, on top of the scene. All present entries
  use it. Such a page is split as soon as its pieces are loaded, and only a box that crosses column 596 puts it back into
  one piece. The game's own boxes (426 wide) are moved from column 187 to 85 in these menus so that they do not.
- The loading box stands on a copy of the page. The game makes that copy grey in its own memory, which would end the split;
  in wide menus this step is left out (0x406910).
- The game is not changed: it still draws and hit-tests 800x600. `src/app/layout.h` maps both ways for drawing, mouse,
  controller and pointer warps. The gap reports column 595, where no control lies.
- The scene covers windows up to 2240:600.

The pages of a running game (recipes, statistics, computer) are not split here. The game itself draws them wide, see
`widescreen-analysis.md` 6.1. It gets small pictures from `mirror::scene()`; the replay replaces them like any other image.
