# Widescreen analysis

Subject: `fastfood2.exe` GOG 1.004. Implemented in `src/game/widescreen.cpp` (hooks) and `widescreen_layout.*`
(arithmetic); everything below was checked in the running game unless it is marked. "Jodka" is the MIT-licensed patch
(github project by Jodka), which runs city and restaurant at 1920x1080.

## 1. Layout

Keep the logical height at 600 and widen only the city and restaurant screens. `W` = logical width (even), `dx` = W - 800.

| Display | W | dx | Iso view | At zoom 1 | At zoom 2 |
|---|---|---|---|---|---|
| 4:3 | 800 | 0 | 596x551 | 1192x1102 | 2384x2204 |
| 16:9 | 1066 | 266 | 862x551 | 1724x1102 | 3448x2204 |
| 21:9 (2560x1080) | 1422 | 622 | 1218x551 | 2436x1102 | not offered |
| 32:9 | 2132 | 1332 | 1928x551 | 3856x1102 | not offered |
| widest | 2234 | 1434 | 2030x551 | 4060x1102 | not offered |

W = 600 x window width / window height, rounded down to an even number, from 800 to 2234. Narrower and portrait windows
get 800. Beyond 2234 the presenter pads: the first zoom level would no longer fit into the smallest city (5.1).

Vertical layout, art and text size stay the same, so no vertical re-anchoring is needed. Jodka also grows the height,
which is where most of its extra work (tiling panels downwards, vertical camera limits) comes from.

| Screen | Treatment |
|---|---|
| City (scenes 1, 2, 3) | wide |
| Restaurant interior (scene 4) | wide, room in the middle if it is narrower than the view |
| Pizza editor 5, statistics 6, options 7 | wide with an art pack (section 6.1), else 800x600 centred |
| Main menu, briefing, free play, results 9/0xa/0xb, video 0xc, movies, loading | 800x600 centred |

## 2. Layout and dependencies

Original 800x600: iso view (0,0)-(596,551), sidebar x 596..800, status bar y 551..600.

| Depends on | How |
|---|---|
| Frame size | constructor arguments of the window manager (0x523100) → `wm+0x270/+0x274`, surfaces, ctx bounds |
| Iso canvas, buffer and spans | `[0x571958]`, `[0x57195c]` read by 0x4859c0 and on zoom change by 0x485140 |
| Culling, camera limits, picking, placement, minimap frame, centring | `[0x571950]`, `[0x571954]` (= base << zoom), so they follow automatically |
| Flying objects | spawn at the art edge (0x4dc760, 0x4f26f0), independent of view width |
| UI positions | constants in the window builders, re-anchoring needed |
| Mouse limits | only the pizza editor has constants (0x4062f8, 0x4063cb, 0x4063f9). No edge scrolling exists; scrolling is by right drag (0x4894d0) |
| Tooltip limits | `wm+0x270/+0x274` through 0x5272f0 |
| Menu limits | `[0x574734]`, `[0x574738]` |

Functions reading the current view size: 0x481870, 0x485140, 0x4859c0, 0x489180, 0x4894d0, 0x48b600, 0x48b8a0, 0x4ed0a0,
0x4ef4f0, 0x4ef9e0, 0x4f03f0, 0x4f3490, 0x4f4400. Base size: 0x4859c0, 0x485140, 0x4ed0a0, 0x4dc760, 0x4f26f0. None holds
its own copy of 596 or 551.

## 3. Values to change

### 3.1 At start

Only `[0x571950]` and `[0x571958]` = W - 204, before the game runs. All users derive their sizes from them: 0x4859c0 makes
the canvas gadget 0x2a and the buffers, restaurants are constructed with them while a game loads. The fixed screens do not
use them. The primary surface, `GetSystemMetrics` and the window rectangle are W wide from the host's side; the drawing
context takes its size from every `Lock`.

### 3.2 On every scene change

0x485bb0 rebuilds the windows when `GLE+0x2dc` holds a new scene. Before it runs, under the lock `*(wm+0x1c8)`:

| Value | Scenes 1..4 | Others | Use |
|---|---|---|---|
| `wm+0x270`, `[0x574734]` | W | 800 | limits of tooltips and menus, middle of message boxes |
| `[0x405d02]` (operand of `push 0x320`) | W | 800 | width of the game's own screenshot |
| minimap window, left edge | 635 + dx | 635 | the only window that lives through all scenes |
| `wm+0x238` | 1 if the mode changed | same | clear and draw everything |

### 3.3 Other 800x600 constants, leave unchanged

| `push 0x320` | `push 0x258` | Use |
|---|---|---|
| 0x40442c, 0x404448 | 0x404427, 0x40443c | static rectangles for the windowed mode |
| 0x404828 | 0x404823 | windowed `CreateWindow` |
| 0x405d01 | 0x405cfc | screenshot, see 3.2 |
| 0x406955 (and pixel count 480000 at 0x40697e) | 0x406950 | grey background behind the loading window. Only reached from fixed screens |
| 0x4a05a8 | 0x4a05a3 | gamma preview |
| 0x4cea18 | 0x4cea13 | movie background, stays centred |
| 0x524468 | 0x524463 | dead transition code |
| 0x4760a4, 0x4760e9 | – | not a size: value of a gadget property (0x52f9d0) in window 0x475f90 |

Click masks `mask.pcx` / `ki.pcx` use a fixed 800-byte row (0x53d720, 0x489040, 0x4825c0, 0x5123f0). They belong to fixed
screens; this is a further reason to keep those at 800x600.

## 4. Re-anchoring

Do this only for scenes 1..4. The windows are rebuilt at every scene change, except the minimap.

### 4.1 Main window (builders 0x430a80, 0x41a2b0, 0x44d4a0)

At entry of 0x4859c0 its argument is the window object and all its static gadgets exist. Changing between scenes 1, 2 and
3 can keep this window (`GLE+0x294` = 1); 0x4859c0 is then not called and the window is already adjusted.

- Window: `+8` RECT and `+0x18` content RECT: right = W.
- Each gadget in `+0xec` (count `+0xf0`, 8 bytes per entry) with hit RECT left (`+0x28`) >= 534 (0x216) and top < 551:
  add dx to `+0x28`, `+0x30` and `+0x38`. All others stay. Gadget 0x2a is created afterwards at (0,0) and stays.
- 0x216 is the arch `mauerbogen`, the leftmost element of the sidebar; it overlaps the view's right edge as before.
- Set `window+0xe0` = 1.

The status bar stays left, including the message icons (7000 and up, x = 290 + 32 n), which are added later and can lie
right of 534. The bar of the last zoom level (0x1f4e in the city; the same number is the arch in the restaurant) gets
dx wider, its label 0x1f4f moves by dx/2. No other gadget is created in the main window after 0x4859c0: positions of
all gadgets were compared with a run at 800 columns on every tab of every screen.

### 4.2 Sidebar windows

| Window | Created by | Original position |
|---|---|---|
| Panels, `submenue.spr` 239x382 | 0x523bb0, 81 call sites with `push 0x231` | (561,218) |
| Tabs, `dummysprite.spr` 39x303 | 0x523bb0, 8 sites with `push 0x237` | (567,248) |
| City list | 0x523bb0, `push 0x256` | (598,0) |
| Minimap | 0x523ad0, one site 0x481751, `push 0x27b` | (635,33) |

Hook 0x523bb0 `(x, y, name, callback)` (thiscall, pops 0x10, safe length 7): if the scene is 1..4 and x >= 0x231, add dx
to x. One hook covers all sites, and child positions are relative to the window. Windows of scenes 5..7 use the same
function and are left alone because the scene number is set before they are built (0x485bb0).

The minimap window is created once and is **not** hidden in scenes 5, 6 and 7. Move it at every scene change: window from
0x528040(`GLE+0x2dac`, 0), set `+8` and `+0x18` RECTs to x = 635 + dx in scenes 1..4 and 635 otherwise, then set
`wm+0x238` = 1.

The three question boxes at (187,248), 426 wide, move by dx/2 in the same hook. The introduction of the campaign (skin
`RQ_MISSION.spr`, 0x566eb4, created at (0,0) by 0x46d290) moves by dx: its right end is cut to fit the arch.

### 4.3 Background `bg001.spr`

800x600 sprite, drawn at (0,0) by the call at 0x52f400. In scenes 1..4 this one call is replaced by clipped draws of the
same sprite: x W-204..W, y 0..551 with offset dx, and the bar y 551..600 in pieces. The first piece shows the left end, the
last one (offset dx) the right end, and between them the picture is continued by jumping back to an earlier column that
looks alike. `layout::stretch` picks the jumps from the pixels of the plain columns 300..585: the cheapest combination that
adds up to dx, where a difference in the local mean colour counts more than one between single, dithered pixels. No seam is visible at the tested widths; at 21:9 and wider one can
see that the texture repeats.

All draws go through 0x53d570 with the clip in the context, so a recorder of the drawing functions sees them.

## 5. Limits of the art

### 5.1 City

All ten city pictures `backgrounds\*.tga` are 4096x2048, 8 bit. Measured camera range plus view:

| City | Grid | Columns | Limited by |
|---|---|---|---|
| Paris | 66x66 cells of 152x152 | 4062 | grid |
| the other nine | 72x72 of 164x164 | 4094 | picture |

- So zoom 2 is possible up to W = 1219 and zoom 1 up to W = 2235, in every city.
- 0x4ed360 applies the minimum first and the maximum last. If the view is wider than the map, the camera goes left of the
  minimum and 0x5376b0 reads before the start of the row; it has no left clip. Jodka reports a crash at 0x53779f from
  this.
- The zoom is limited in 0x485a80, its only setter, and in 0x485ac0, which decides whether the button is shown.

### 5.2 Restaurant interior

Backgrounds `filiale_*_back.spr`, zoom always 0. Horizontal positions relative to `view+0x2c`: art starts at offset - 48;
camera minimum 65, maximum = width + offset - 96 - view (never below 0), if the grid edge is not smaller.

| Size | Width, x offset | Middle of the view at W = 1066 / 1400 / 2234 |
|---|---|---|
| small | 799, 74 | yes / yes / yes |
| medium | 927, 74 | yes (picture covers the view) / yes / yes |
| large | 1055, 73 | scrolls / yes / yes |

1. **Camera** (hook on 0x4ed0a0): when the original minimum exceeds the maximum the room is put in the middle,
   `x = (picture left + picture right - view) / 2`, by storing matching margins in `+0x1016c` and `+0x10168`. Otherwise the
   original range stays.
2. **Bare margins** were never cleared. The call of the ground draw at 0x4efc73 now fills them first: over 160 columns
   the mean colour of the picture's edge fades out (light 136 to 4; below 3 the dither of the compose step wraps around to
   full light), the rest is black. Colour and light go directly into
   the 3-byte buffer; the content depends on the picture alone, so partial redraws match.
3. **Culling corners** 0x4eda60 (upper left) and 0x4edaf0 (upper right): the originals look up the cell under the corner and
   read its contents, which only exist close to the room (in a small restaurant 984 <= x <= 2096), hence Jodka's crash at
   0x4edb4a. Both are replaced: the cell's number comes from its address, and outside the grid column and row are computed
   from `x = x0 + (column - row) * w/2`, `y = y0 + (column + row) * h/2`, which holds for every cell of both kinds of map.
   All readers check column and row.
4. **Placing furniture** 0x489180: refused (`GLE+0x358` = 0) unless the cells up to two steps around the pointer have
   contents. A piece covers up to that many, and the original reads them unchecked.
5. **Building site**: the 596x551 picture `GLE+0x300`, drawn at 0x4851f9, is centred on a cleared canvas.

### 5.3 Zoom-2 bar

At zoom 2 the view is 2204 rows high but the art has 2046, which leaves 39 screen rows without ground. The game hides them
with gadget 0x1f4e `hscreenzoom.spr` (597x39 at y 512), shown only at zoom 2 (0x485140). It is drawn by the call at 0x52b3e5 and extended to W-204 like the status bar, with the
plain columns 45..540. Up to six rows of the buffer above the bar have no ground at the lowest camera position; the
original has the same.

### 5.4 Cost

The iso buffer at zoom 2 grows from 15.8 MB to 22.8 MB (W=1066). It is filled on the CPU every 83 ms at most. Expected
time grows with the width (x1.45); not measured.

## 6. Fixed screens and what the application has to do

The frame stays W wide all the time. Fixed screens draw into its left 800 columns; the rest is black or old.

- `current_view()` gives the columns to show: {0, W} or {0, 800}. It changes in the hook on Flip (0x539860), directly
  before `Host::present` receives the first picture of the new screen. **Read it in `Host::present`** and keep it with that
  picture; reading it later can pair an old picture with the new view for one frame.
- Mouse: `x_guest = x_shown + view.x`, limited to the view. `warp_mouse` uses guest columns, so the presenter adds its
  offset. When the view changes under a resting pointer, send a mouse move: the same place on the display is now another
  guest column.
- The width of later SetDisplayMode calls is ignored by the host.

Films and results run inside 0x485bb0, so the mode is switched before it, not after.

### 6.1 Wide pages: pizza editor, statistics, computer

With pictures for the space around them (`SceneLoader`, `mirror.h` "scenes") scenes 5 to 7 also use the whole width. The
sidebar moves by dx as in the city, the status bar grows, and the content stands in the middle of the space left of the
sidebar, moved by cx = dx / 2.

| Place | Change |
|---|---|
| Window background, calls at 0x52f400 (sprite) and 0x52f422 (picture) | page art, then sidebar, brick arch and status bar out of the original picture |
| 0x523bb0 and 0x523c90 with position (0,0) | the window becomes W wide. Statistics put a second one over the main window; its 800x600 sprite is drawn in two parts: the paper left of column 577 by cx, the panel by dx |
| 0x530f80, the one function that adds a gadget to a window | content + cx, sidebar + dx, status bar unchanged. Sidebar begins at column 525 (main window) or 565 (statistics) |
| 0x5314a0, 0x5314f0 (get position), 0x531400 (set) | the game keeps working with its own positions. 0x5211a0 hands over a position already moved |
| 0x4062fa, 0x4063cc, 0x4063fa | columns where the pointer changes between arrow and ingredient, + dx |

The brick arch is a hidden gadget in scenes 5 and 6, because the pictures `bg002.tga` and `bg003.tga` contain it; it is
drawn with the background there.

**Recipes store screen positions** of their ingredients, and these go into saved games. The pointer's column is therefore
reduced by cx where it reaches the recipe: 0x49da50 and 0x499d20 (put down) and 0x53d720 (is the ingredient on the dough,
a mask with 800 bytes per row). The gadgets that show them (numbers from 100000) get cx like all content.

## 7. Tests

`tests/widescreen/layout_test.cpp` covers the arithmetic. `live.py` plays the user's game through `widescreen_driver`,
without a window, and compares with a run at 800 columns without the module:

| Part | Checks |
|---|---|
| layout | every icon and tab of every screen, scenes back and forth: same scene and panel as at 800, position of every window and gadget |
| cities | every city and zoom, camera in the four corners by minimap clicks, right-button dragging, no unpainted pixel in the map buffer |
| rooms | three sizes, building sites, chairs and tables moved and put down all over the view, cell under the pointer |
| pizza | tomatoes put down at the same places of the picture: the recipe stores the same positions as at 800 |
| windows | tooltips at both edges, question boxes, list of buildings |
| campaign | introduction box, its button, clicks beside it |
| soak | random play at 4x speed including quick save and load |

## 8. Alternatives rejected

- **Stretch 4:3**: no gain in view, distorted.
- **Non-integer zoom**, so that ultrawide displays could see the complete city: the compose step takes every 2^z-th pixel.
  Possible later with GPU filtering.
- **Larger height as well** (Jodka): shows more, but UI gets smaller, needs vertical tiling, and zoom 1 and 2 exceed the
  art height. Higher output resolution is the job of the GPU mirror, not of the logical size.
- **Rewriting all position constants**: more than 80 sites in window builders; one hook does the same.
