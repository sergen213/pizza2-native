# Widescreen analysis

Subject: `fastfood2.exe` GOG 1.004. Addresses verified against the bytes. "Jodka" is the MIT-licensed patch
(github project by Jodka), which runs city and restaurant at 1920x1080; its results are reported, not reproduced here.

## 1. Proposal

Keep the logical height at 600 and widen only the city and restaurant screens. `W` = logical width (even), `dx` = W - 800.

| Display | W | dx | Iso view | At zoom 1 | At zoom 2 |
|---|---|---|---|---|---|
| 4:3 | 800 | 0 | 596x551 | 1192x1102 | 2384x2204 |
| 16:9 | 1066 | 266 | 862x551 | 1724x1102 | 3448x2204 |
| 21:9 | 1400 | 600 | 1196x551 | 2392x1102 | 4784x2204 |

Vertical layout, art and text size stay the same, so no vertical re-anchoring is needed. Jodka also grows the height,
which is where most of its extra work (tiling panels downwards, vertical camera limits) comes from.

| Screen | Treatment |
|---|---|
| City (scenes 1, 2, 3) | wide |
| Restaurant interior (scene 4) | wide, with margin clearing |
| Pizza editor 5, statistics 6, options 7 | 800x600 centred |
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

### 3.1 At start, before the window manager is created

| Address | Original | New | Effect | Risk |
|---|---|---|---|---|
| 0x574734 (data) | 800 | W | SetDisplayMode, menu limit | none |
| 0x406827 (immediate of `push 0x320` at 0x406826) | 20 03 00 00 | W | frame width, `wm+0x270` | none; every wm rectangle follows |
| host `GetSystemMetrics(SM_CXSCREEN)` | – | W | fullscreen window size | none |

Height immediate at 0x406822 (`push 0x258` at 0x406821) and `[0x574738]` stay 600.

### 3.2 Per scene

Write `[0x571958]` = W - 204 at entry of 0x4859c0 (thiscall, pops 4, safe prologue 7 bytes `53 55 56 8b 74 24 10`; only
scenes 1..4 call it). At that point the previous view is gone and `GLE+0x290` already has the new scene. 0x4859c0 derives `[0x571950]`, the canvas
gadget 0x2a and the buffers. Do not write `[0x571950]` alone: buffer size and culling must agree.

### 3.3 Other 800x600 constants, leave unchanged

| `push 0x320` | `push 0x258` | Use |
|---|---|---|
| 0x40442c, 0x404448 | 0x404427, 0x40443c | static rectangles for the windowed mode |
| 0x404828 | 0x404823 | windowed `CreateWindow` |
| 0x405d01 | 0x405cfc | screenshot. 800 columns of a wide frame; widen if screenshots from the game are kept |
| 0x406955 (and pixel count 480000 at 0x40697e) | 0x406950 | grey background behind the loading window, see 6 |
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
- Each gadget in `+0xec` (count `+0xf0`, 8 bytes per entry) with hit RECT left (`+0x28`) >= 534 (0x216): add dx to
  `+0x28`, `+0x30` and `+0x38`. All others stay. Gadget 0x2a is created afterwards at (0,0) and stays.
- 0x216 is the arch `mauerbogen`, the leftmost element of the sidebar; it overlaps the view's right edge as before.
- Set `window+0xe0` = 1.

Status bar text and icons left of 534 stay left. The zoom-2 bar 0x1f4e and its label 0x1f4f stay left, but see 5.3.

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

Dialogs at (187,248) (426 wide) can be centred the same way with dx/2. Optional.

### 4.3 Background `bg001.spr`

800x600 sprite, drawn at (0,0) by 0x52f2e0 → 0x53d570. In scenes 1..4 replace that one draw by clipped draws of the same
sprite (0x539660 sets the clip; restore it afterwards):

| Destination | Sprite x |
|---|---|
| x W-204..W, y 0..600 | dx |
| x 0..596, y 551..600 | 0 |
| x 596..W-204, y 551..600 | tile a plain part of the bar. Jodka uses source columns 300..500 |

With replacement art, one drawn wide picture is better. *Hypothesis: the tiled bar has no visible seam; check on a
screenshot.*

## 5. Limits of the art

### 5.1 City

All ten city pictures `backgrounds\*.tga` are 4096x2048, 8 bit. From the limits in 0x4ed0a0, the margins of 0x4eae00 and
the source position computed for 0x5376b0 the reachable part is source x 1..4095 and y 2..2046, i.e. **4094 pixels
wide**. This matches the picture size exactly and confirms the formula.

- W = 1066: 3448 at zoom 2. Fits.
- W = 1400: 4784 at zoom 2. **Does not fit.** The largest W that allows zoom 2 is 1227.
- 0x4ed360 applies the minimum first and the maximum last. If the view is wider than the art, the camera goes left of the
  minimum and 0x5376b0 reads before the start of the row; it has no left clip. Jodka reports a crash at 0x53779f from
  this.

Fix: at 0x485a80 `(zoom)`, the only setter of the zoom, limit the value to 1 when `(W-204)<<2` > 4094, and let 0x485ac0
return the same maximum (it controls the zoom-out button and already returns 1 on weak machines). Better alternative
later: a non-integer GPU zoom, limited to 4094 pixels.

The right limit is the smaller of art edge and grid edge. *Hypothesis: in all cities the art edge is the smaller one.*
Check at run time in each city: `[view+0x10160] - [view+0x10168] - [view+0x2c] - [view+0x1016c]` must be >= the view
width.

### 5.2 Restaurant interior

Backgrounds `filiale_*_back.spr`, zoom always 0. Horizontal positions relative to `view+0x2c`: art starts at offset - 48;
camera minimum 65, maximum = width + offset - 96 - view (never below 0), if the grid edge is not smaller.

| Size | Width, x offset | Art covers | W=1066 view | W=1400 view |
|---|---|---|---|---|
| small | 799, 74 | 26..825 | 0..862, bare 26 left, 37 right | 0..1196, bare 26 and 371 |
| medium | 927, 74 | 26..953 | 43..905, covered | 0..1196, bare 26 and 243 |
| large | 1055, 73 | 25..1080 | scrolls, covered | 0..1196, bare 25 and 116 |

Consequences:

1. **Bare margins are never cleared** and keep old pixels. Before the ground draw (call 0x4efc73) fill the parts of the
   3-byte buffer outside the art with colour 0 and light 0xf8.
2. **Null dereference in 0x4edaf0**: it looks up the cell under the **top right** corner of the drawn rectangle (`right` = rect+8,
   `top` = rect+4). When there is none it only logs and still reads `cell+8` (0x4edb47); for an unused cell the payload is
   null and 0x4edb4a faults. Jodka saw the crash at 0x4edb4a. Replace the function:
   `(RECT*, int* col, int* row)` pops 0xc. When the cell has no payload, compute the index from its address:
   `(cell - [view+0x4c]) / 12`, then `% [view+0x1c]` and `/ [view+0x1c]`; when there is no cell, use the last column and
   row.
3. The same missing check is in the placement test 0x489180 (cell from 0x4ed5a0, then `cell+8`). Return 0 and set
   `GLE+0x358` = 0 when the cell or its payload is null.
4. Optional: centre small rooms by moving the camera, `x = (art left + art right - view) / 2`, instead of leaving all bare
   space on the right.

In the city the visible rectangle stays inside the area that the original camera can already reach (5.1), so points 2 and
3 should not occur there. *[Inference, not tested.]*

At W = 1400 a small room fills about two thirds of the view. If that looks poor, use a smaller view for scene 4
(for example W = 1066 content centred); it is only another value for `[0x571958]` plus the matching dx.

### 5.3 Zoom-2 bar

At zoom 2 the view is 2204 rows high but the art has 2046, which leaves 39 screen rows without ground. The game hides them
with gadget 0x1f4e `hscreenzoom.spr` (597x39 at y 512), shown only at zoom 2 (0x485140). In a wide view the bar must
be extended from 597 to W-204, by tiling or wide art; otherwise uncleared pixels show there.

### 5.4 Cost

The iso buffer at zoom 2 grows from 15.8 MB to 22.8 MB (W=1066). It is filled on the CPU every 83 ms at most. Expected
time grows with the width (x1.45); not measured.

## 6. Fixed screens

The frame stays W wide all the time (recreating the window manager per scene is not possible). Fixed screens draw into its
left 800 columns. The presenter shows columns 0..800 centred, and input subtracts the same offset. Rules:

- `mode = wide` if `GLE` exists, `GLE+0x2d94` (byte, loop running) is not 0 and `GLE+0x290` is 1..4, else fixed. Switch together with
  the first frame after 0x485bb0, not before.
- Mouse: `x_guest = x_logical - (W - 800) / 2`, clamped to 0..799 in fixed screens. `GetCursorPos`, `SetCursorPos`
  (0x527e20) and `ScreenToClient` must use the same mapping.
- Set `wm+0x238` = 1 on every change so that nothing old remains.
- Set `wm+0x270` and `[0x574734]` to 800 while a fixed screen is active, under the lock `*(wm+0x1c8)`. Otherwise tooltips
  and menus can lie beyond column 800 and message boxes (0x5268c0 centres on `wm+0x270`) are off centre. All other users
  of `wm+0x270` were read: whole-screen rectangles (0x523fe0, 0x5243c0, 0x526e50), windowed-mode size and retarget
  (0x523e20, 0x525cf0, 0x5246e0, 0x526200). In fullscreen mode none of them sets the surface size. The host must ignore the
  width of a later SetDisplayMode (sent again on `WM_ACTIVATEAPP`).
- The grey loading background (0x406910) copies 800 columns of the frame. From a wide screen the copy is the left part
  of the city. Cosmetic.

## 7. Order of work and risk

| Step | Risk | Check |
|---|---|---|
| 1. 3.1 + centred presentation for everything, view unchanged | low | all screens identical to 4:3, mouse exact |
| 2. City: 3.2, 4.1 to 4.3 | medium | hit areas of every sidebar icon and tab; minimap frame; panel after scene change |
| 3. Zoom limit and bar (5.1, 5.3) | medium | all cities, all zooms, all four corners |
| 4. Interior (5.2) | high | all three sizes, placing furniture at the edges and outside the room, both upper corners |

The parts most likely to be missed: gadgets created in the main window *after* 0x4859c0 keep their original x and need the
same rule; the exact list was not established. Log gadgets whose left is in 534..800 while W > 800.

## 8. Alternatives rejected

- **Stretch 4:3**: no gain in view, distorted.
- **Larger height as well** (Jodka): shows more, but UI gets smaller, needs vertical tiling, and zoom 1 and 2 exceed the
  art height. Higher output resolution is the job of the GPU mirror, not of the logical size.
- **Rewriting all position constants**: more than 80 sites in window builders; one hook does the same.
