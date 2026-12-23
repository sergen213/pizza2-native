# Drawing functions and hooks

Subject: `fastfood2.exe` GOG 1.004, image base 0x400000. Frame order and object layouts: `rendering-analysis.md`.

All functions are **thiscall** (object in ECX, callee pops) unless marked cdecl or stdcall. "Pops" is the operand of
`ret`. The listed bytes are whole instructions, contain no relative branch and no jump in the function targets their
inside, so they can be copied to a trampoline unchanged. Bytes, return size and jump targets were checked by a script
against the executable.

Not safe to copy unchanged: 0x539280 (retarget ctx `(pixels, w, h, pitchBytes)`, pops 0x10) and 0x53c7d0 (sprite
deleting destructor) both contain a relative `call` in the first bytes. Hook 0x53cf40 instead of 0x53c7d0.

## 1. What to hook

Every ordinary 16-bit draw passes one of 0x53a780, 0x5358d0, 0x5374e0, 0x539380, 0x5395a0, 0x539550, 0x53d6c0 or a
shape function. Every iso draw passes 0x53b300, 0x53b8f0, 0x53bf00, 0x5376b0 or a 3-byte line.

1. **Hook the lowest function.** It has the final position and data. Take identity (which sprite, which frame) from the
   wrapper one level up (0x53d570, 0x53d600, 0x53d650, 0x53d690, 0x5343d0, 0x5344e0, 0x5346a0) through a per-thread
   "current source" variable. Do not record both levels.
2. **Destination = `ctx+0x28`.** The same functions draw into the frame, canvas sprites, pictures and window backgrounds.
   Keep one GPU layer per pixel pointer. A draw whose source data pointer is itself a layer is a layer copy (this is how
   the iso view and the minimap reach the frame).
3. **Always call the original.** The game reads its own pixels (hit tests 0x53a3f0, background capture 0x537390,
   save-under), and the CPU result is the reference for tests.
4. **Fallback**: section 7 lists functions that write pixels directly. After those, upload the changed CPU rectangle to
   the layer.
5. The recorder must be per thread (rendering-analysis 2).

### Cache keys

- Sprite: data pointer `+0x2c` (or `+0x30`), current palette pointer `+0x28`, orientation `+0x36`. Free on 0x53cf40.
- **Palette contents change in place.** 0x48ce70 `(palette, is565, variant 0..7)` rebuilds the 256 16-bit entries at
  `+4` from the 24-bit master palette with swapped or merged channels just before a recoloured object is drawn
  (called from 0x4ee010 and 0x4edf30 when the cell's byte `+0x2d` != 0). Key on palette content (or on
  palette + variant by hooking 0x48ce70), not on the pointer.
- ANI: animation object + frame index. The sprite header inside an ANI object is rewritten for every draw under lock
  0x5842a0; read it only inside the hooked call.
- Font: font object + character.

## 2. Sprites

| Address | Pops | Hook length and bytes | Arguments and effect |
|---|---|---|---|
| 0x53a780 | 0x1c | 6: `55 8b ec 83 ec 28` | `(ctx, data, palette16, x, y, strideBytes or -1, height or -1)`. **All 16-bit sprites end here.** Raw, keyed, RLE and alpha; 8 and 16 bit. Clips to ctx |
| 0x53d570 | 0xc | 6: `56 8b f1 8a 46 39` | `(ctx, x, y)` draw sprite. Uses the rotated copy `+0x30` when present. Calls 0x53a780 |
| 0x53d600 | 0x14 | 6: `56 8b f1 8a 46 39` | `(ctx, spans, x, y, light or -1)` iso sprite. -1 = ambient. Calls 0x53b300 |
| 0x53b300 | 0x1c | 6: `55 8b ec 83 ec 30` | `(ctx, spans, data, palette16, x, y, light)`. Writes colour and light. Clips **only** to spans |
| 0x53d650 | 0x10 | 6: `56 8b f1 8a 46 39` | `(ctx, spans, x, y)` light sprite. Calls 0x53bf00 |
| 0x53bf00 | 0x14 | 6: `55 8b ec 83 ec 28` | `(ctx, spans, data, x, y)`: light = max(light, sprite value) |
| 0x53d690 | 0xc | 8: `8b 44 24 0c 8b 54 24 08` | `(ctx, x, y)` man shadow. Calls 0x53b8f0 with mode -2 |
| 0x53b8f0 | 0x1c | 9: `55 8b ec 81 ec 24 02 00 00` | `(ctx, data, palette16, x, y, mode, colorref)`, see 3. Clips to ctx, ignores spans |
| 0x53c130 | 0x18 | 6: `55 8b ec 83 ec 18` | `(dstCtx, spans, src, x, y, zoom)` compose colour x light into 16 bit. Writes only inside spans |
| 0x53a270 | 0x10 | 5: `51 53 55 8b e9` | `(ctx, destination pixels, x, y)` copy frame to sprite memory (cursor save-under). 16-bit raw sprites only |
| 0x53d6c0 | 0x4 | 7: `56 8b f1 57 8a 46 39` | `(colour or -1)` fill the whole sprite; -1 = colour key, i.e. make transparent |
| 0x53a3c0 | 0x0 | 7: `55 8b ec 57 8b 4d 10` | cdecl run fill of 16-bit words, used by 0x53d6c0 |
| 0x53d840 | 0x4 | 6: `55 8b ec 83 ec 14` | `(orientation 0..7)` rotate/mirror into `+0x30` |
| 0x53dd90 | 0x0 | 6: `83 ec 08 55 8b e9` | fill with a checker pattern (missing data) |
| 0x53a3f0 | 0x10 | 5: `83 ec 08 53 55` | pixel hit test, does not draw |

Sprite object, 0x50 bytes, vtable 0x55c82c:

| Offset | Meaning |
|---|---|
| +4 byte | flags: 1 RLE, 2 colour key, 4 has offset, 0x10 alpha |
| +5 byte | bits per pixel, 8 or 16 |
| +6, +8 s16 | pitch in bytes, height |
| +0xa, +0xc s16 | x, y offset, **added to the position by the blitters** |
| +0x12, +0x14 | width, height |
| +0x18, +0x1c | data size, colour key |
| +0x20 | palette object; 16-bit entries at +4 |
| +0x24, +0x34 | palette array and count |
| +0x28, +0x2c, +0x30 | current palette, pixel data, rotated pixel data |
| +0x36, +0x37 | orientation, width and height swapped |
| +0x38, +0x39 | lazy, loaded |
| +0x3c | name (lazy only) |

Pixel encodings:

- RLE: pairs of (key, count) for transparent runs; all other pixels are literal.
- Alpha, 8 bit: byte pairs (a, palette index); a = 0 is a run to skip. Alpha, 16 bit: words with a in the high byte
  followed by a 555 colour. a = 0x3c is opaque, 1..0x3b blends with a/60.
- Alpha colours stay 555 even on a 565 surface; the blitter converts them. All other colours are in surface format.
- Blend table 0x584518: 16 rows of 64 ints, `entry[row][d + 31] = trunc(row * d / 15)` with `d` = source - destination
  channel difference (0x53a140, constant 1/15 at 0x55c820). So the original has 16 alpha steps.

`0x53a780` contains separate loops for each encoding with and without MMX, all inside one function; one entry hook covers
them. No other 16-bit sprite blitter exists.

## 3. Iso specifics

Destination is 3 bytes per pixel: u16 colour, u8 light. `ctx+0x20` is the pitch in **bytes** here.

`0x53b8f0` modes (called through 0x5344e0; sites 0x4eebaf people, 0x4eed96 and 0x4eee0b symbols):

| Mode | Effect | GPU equivalent |
|---|---|---|
| -1 | colour bytes, opaque | normal draw |
| 0 | write marker 0xffff where the person will be | none (first half of a normal draw) |
| 1 | write the outline colour where the destination is not 0xffff | needs the visibility result |
| 2 | write the person's colour where the marker is still there | normal draw, already occluded by later objects |
| -2 | light = min(light, value) where colour is not 0xffff | min blend on the light layer |

People in the city are drawn as 0, then other objects over them, then 1, then 2. Replaying "0" as a normal draw at its
position in the order gives the same visible person as 0 + 2. The outline (1) depends on what covered the marker: read it
back by comparing the CPU buffer in the outline's rectangle before and after the original call, and draw the changed
pixels as a small texture.

The GPU version needs two layers, colour and light, and a multiply at the end:

- 0x53b300 / 0x5376b0: draw colour; also draw the light value with the sprite's coverage into the light layer.
- 0x53bf00: **max** blend into light. Mode -2: **min** blend into light.
- Radius rings 0x4899d0 / 0x4f3510: light pixels max(0xa0, ambient). Not a primitive; copy from the CPU light plane.
- Compose: `out = channel5 * (L >> 3) / 32`, L = light + dither (-3..4, limited to 255); green also has 5 bits. Even full
  light gives 31/32. On the GPU multiply by light/256 without dither.

`src/renderer/canvas.h` has Opaque, Alpha, Additive and Multiply. Max and Min are missing. The mirror keeps light as a
CPU plane and upload it each iso frame (the buffer has it at byte 2 of each pixel); this is exact and simple.

Recommended: set `view+0xf4` = 1 before 0x4ef9e0. The spans then cover the whole view and the per-row span clip, which a
GPU scissor cannot express, disappears. All cells of the view are iterated in either case. Done; it also removes torn decorations (`mirror.md`).

Spans object `[0x58072c]`: `+4` width, `+8` height, `+0xc` max spans per row (15), `+0x10` row stride in shorts, `+0x14`
rows of s16 pairs (x0, x1) ending with 0xffff. When a row is full the closest spans are merged.

## 4. Animations

| Address | Pops | Hook length and bytes | Arguments and effect |
|---|---|---|---|
| 0x5343d0 | 0x18 | 6: `56 57 8b 7c 24 10` | `(ctx, state, double x, double y)` to 0x53a780 |
| 0x5344e0 | 0x24 | 6: `56 57 8b 7c 24 14` | `(ctx, spans, state, double x, double y, mode, colorref)`. Mode -2, alpha or non-8-bit frames go to 0x53b300 with ambient light, all others to 0x53b8f0 |
| 0x5346a0 | 0x1c | 6: `56 57 8b 7c 24 14` | `(ctx, spans, state, double x, double y)` light animation to 0x53bf00 |

ANI object: `+0x20/+0x24/+0x28/+0x2c` u16 arrays pitch, height, x offset, y offset; `+0x48` number of states; `+0x4c`
states of 0x48 bytes ([0] animation or -1, s16 `+0x32` frame, byte `+0x3e` active); `+0x50` animations of 0x98 bytes
(doubles x `+0x70`, y `+0x78`); `+0x7c` palette; `+0x80` frame data pointers.

## 5. Text

| Address | Pops | Hook length and bytes | Arguments and effect |
|---|---|---|---|
| 0x535740 | 0x8 | 6: `53 55 8b 6c 24 10` | `(ctx, str)` draw a string at the pen |
| 0x535800 | 0x8 | 5: `51 8a 44 24 0c` | `(ctx, char)` draw one character, advance the pen |
| 0x5358d0 | 0x18 | 6: `55 8b ec 83 ec 24` | `(ctx, data, width*2, height, x, y)` glyph. Clips to ctx |
| 0x535570 | 0xc | 10: `8b 44 24 04 89 81 a0 09 00 00` | `(x, y, align)` pen from the top of the line; align 0 left, 1 right, 2 centre |
| 0x535520 | 0xc | 10: `8b 44 24 04 8b 91 b4 09 00 00` | `(x, y, align)` pen from the baseline |
| 0x535500 | 0x4 | 10: `8b 44 24 04 89 81 b8 09 00 00` | `(COLORREF)` text colour |

Font object, arrays indexed by char - 0x20 (224 entries): `+0` width*2, `+0xe0` height, `+0x1c0` advance, `+0x2a0`
x offset, `+0x380` y offset, `+0x460` data pointers (4 bytes each); `+0x9a0/+0x9a4` pen, `+0x9b0` line height, `+0x9b4`
baseline, `+0x9b8` colour, `+0x9c4` alignment.

Glyph data: 0, n = skip n pixels; 0xf = opaque; 1..0xe = alpha row of the blend table. For replacement fonts hook
0x535800 (character, pen and colour known) and suppress 0x5358d0 beneath it. Keep the original advance values: layout is
computed from them.

## 6. Pictures, fills, clip, shapes

| Address | Pops | Hook length and bytes | Arguments and effect |
|---|---|---|---|
| 0x5374e0 | 0x1c | 6: `83 ec 0c 53 8b d9` | `(ctx, dx, dy, w, h, sx, sy)` picture to ctx, w/h -9999 = all. Clips to ctx |
| 0x5376b0 | 0x18 | 6: `55 8b ec 83 ec 18` | `(ctx, spans, sx, sy, 0, 0)` 8-bit city ground to the 3-byte buffer, sets ambient light. Clips right and bottom of the source, **not** left or top |
| 0x537390 | 0xc | 5: `51 53 55 8b e9` | `(ctx, x, y)` ctx to picture (window background capture) |
| 0x5374b0 | 0x0 | 5: `8b d1 57 33 c9` | clear picture |
| 0x539380 | 0x1c | 6: `55 8b ec 83 ec 24` | `(x, y, w, h, srcCtx, sx, sy)` ctx to ctx, opaque |
| 0x539550 | 0x0 | 7: `8b d1 53 56 8b 72 28` | clear ctx to 0 |
| 0x5395a0 | 0xc | 5: `8b 44 24 0c 53` | `(RECT*, colour, isColorref)` fill rectangle, clips to ctx |
| 0x539660 | 0x10 | 7: `8b 41 64 8b 54 24 04` | `(l, t, r, b)` set clip |
| 0x5396e0 | 0x0 | 8: `33 c0 33 d2 66 8b 51 1c` | clip = whole ctx |
| 0x5396b0 | 0x10 | 7: `8b 54 24 04 8b 41 04` | get clip |
| 0x5377d0 | 0x4 | 6: `8b 41 04 8d 14 00` | attach picture pixels to a ctx |
| 0x539ea0 | 0x0 | 7: `6a ff 68 3b ad 55 00` | make child ctx |
| 0x539840 | 0x4 | 8: `33 c0 33 d2 8a 44 24 06` | COLORREF to 16 bit, does not draw |
| 0x538da0 | 0x18 | 7: `83 ec 28 8b 44 24 34` | `(x, y, w, h, toBack, srcSurface)` primary/back copy |
| 0x539860 | 0x0 | 5: `a1 fc 44 58 00` | Flip |
| 0x52bbc0 | 0x8 | 9: `56 8b f1 8b 86 b8 00 00 00` | Bink frame into a picture |

| Address | Pops | Hook length and bytes | Arguments and effect |
|---|---|---|---|
| 0x521740 | 0x14 | 7: `83 ec 0c 8b 44 24 20` | canvas `(x0, y0, x1, y1, colorref)` line |
| 0x521790 | 0x14 | 5: `83 ec 08 53 55` | `(x0, y0, x1, y1, brush*)` line with a brush {int type 0 pixel / 1 sprite, sprite*, colour16} |
| 0x521dd0 | 0xc | 6: `53 55 8b 6c 24 14` | `(x, y, brush*)` one brush step: writes a pixel, or draws the brush with 0x53d570 |
| 0x521a50 | 0x14 | 7: `83 ec 0c 8b 44 24 20` | `(l, t, r, b, colorref)` rectangle outline (minimap view frame) |
| 0x5219a0 | 0x14 | 5: `83 ec 08 53 55` | `(l, t, r, b, colorref)` filled rectangle |
| 0x521bc0 | 0x8 | 7: `6a ff 68 eb a5 55 00` | make round brush sprite |
| 0x521380 | 0x0 | 5: `8b 49 60 6a ff` | clear canvas (0x53d6c0 with -1) |
| 0x53e5a0 | 0x0 | 7: `8b 4c 24 10 83 ec 3c` | cdecl `(ctx, x, y, radius, colour16)` dithered disc on the minimap |
| 0x52d1c0 | 0x14 | 7: `83 ec 24 8b 44 24 38` | stdcall `(ctx, cx, cy, radius, colorref)` filled circle (text bullet) |
| 0x53de60 | 0x0 | 7: `53 55 56 8b 74 24 10` | cdecl `(ctx, x0, y0, x1, y1, colour, isColorref)` line in the 3-byte buffer (debug paths) |
| 0x53e1e0 | 0x0 | 8: `83 ec 08 53 8b 5c 24 10` | cdecl two-colour line, 3-byte |
| 0x53e140 | 0x0 | 5: `8b 4c 24 08 56` | cdecl `(ctx, x, y, colour16)` plot, 3-byte |
| 0x53e190 | 0x0 | 5: `8b 4c 24 08 56` | cdecl read pixel, 3-byte |

Clip in ctx: `+4` left, `+8` right, `+0xc` top, `+0x10` bottom, right and bottom exclusive. The shape functions on
canvases convert COLORREF with 0x539840 and work on `canvas+0x68`.

## 7. Functions that write pixels directly

They bake into their own sprite or picture, so they run rarely. Upload the result (rule 4 in section 1).

| Address | Pops | Hook length and bytes | Arguments and effect |
|---|---|---|---|
| 0x5301f0 | 0x0 | 6: `64 a1 00 00 00 00` | window background from gradient, skin, frame pieces and tiles into `window+0x50` |
| 0x530a60 | 0x0 | 6: `55 8b ec 83 e4 f8` | 4-corner dithered gradient used by it |
| 0x52a440 | 0x0 | 6: `55 8b ec 83 e4 f8` | slider bar sprite |
| 0x52e570 | 0x14 | 6: `64 a1 00 00 00 00` | `(x, y, screenW, screenH, text)` tooltip sprite, position limited to the screen |
| 0x4f4400 | 0x8 | 7: `6a ff 68 6e a0 55 00` | `(ctx, RECT*)` bake objects into the 8-bit city ground |
| 0x4f4ae0 | 0xc | 6: `55 8b ec 83 ec 2c` | part of the ground bake |
| 0x4f4960 | 0x10 | 5: `83 ec 18 53 55` | part of the ground bake |
| 0x406910 | 0x0 | 7: `6a ff 68 3b 7d 55 00` | grey copy of the 800x600 frame behind the loading window |
| 0x4a0540 | 0x0 | 7: `6a ff 68 cb 87 55 00` | gamma preview |

Also: 0x521bc0 (brush), 0x53a270 (save-under), 0x52bbc0 (Bink writes into the picture's memory).

0x52a440 also writes a debug sprite file with `fopen` on an absolute Windows path (`aCTestSpr`). The host's file layer
should let that open fail or discard it.

## 8. Loading and lifetime

| Address | Pops | Hook length and bytes | Arguments and effect |
|---|---|---|---|
| 0x53c7f0 | 0x1c | 7: `6a ff 68 b3 ad 55 00` | `(ctx, pak, name, err*, lazy, sharedPalettes, ?)` constructor with file. **Map object to name here**; `+0x3c` holds the name only if lazy |
| 0x53cea0 | 0x0 | 6: `56 8b f1 8a 46 38` | load the data of a lazy sprite |
| 0x53c710 | 0x14 | 7: `6a ff 68 58 ad 55 00` | `(w, h, key, bpp, flags)` constructor of an empty sprite (canvas). `w` is pixels for 16 bpp; the iso buffer passes w*3 and 8 bpp |
| 0x53cf40 | 0x0 | 7: `6a ff 68 c8 ad 55 00` | destructor. Drop textures here |
| 0x527580 | 0xc | 6: `64 a1 00 00 00 00` | `(..)` cache of named sprites |
| 0x535fc0 | 0x14 | 6: `81 ec 04 01 00 00` | `(name, ctx, pak, err*, 0)` TGA file to picture |
| 0x537230 | 0xc | 6: `64 a1 00 00 00 00` | `(w, h, kind)` constructor of an empty picture |
| 0x537350 | 0x0 | 6: `56 8b f1 8b 46 18` | picture destructor |
| 0x536ea0 | 0xc | 7: `83 ec 24 8b 44 24 30` | 24-bit to 16-bit conversion with dither |
| 0x532c40 | 0x14 | 7: `6a ff 68 87 ac 55 00` | ANI constructor `(ctx, pak, name, err*, lazy)` |
| 0x533400 | 0x0 | 6: `56 8b f1 8a 46 34` | load the frames of a lazy ANI |
| 0x5335f0 | 0x0 | 7: `6a ff 68 a8 ac 55 00` | ANI destructor |
| 0x535180 | 0x10 | 7: `51 53 55 8b 6c 24 1c` | font load `(ctx, pak, name, err*)` |

Picture object: see rendering-analysis 1.7.

## 9. Frame markers

| Address | Pops | Hook length and bytes | Arguments and effect |
|---|---|---|---|
| 0x523fe0 | 0x4 | 8: `83 ec 20 53 8b 5c 24 28` | `(ctx)` compose frame |
| 0x52f2e0 | 0x4 | 7: `6a ff 68 8b aa 55 00` | `(ctx)` one window |
| 0x5287a0 | 0x4 | 7: `56 8b f1 57 8b 46 44` | `(ctx)` menu |
| 0x52e850 | 0x4 | 6: `56 8b f1 8b 46 14` | `(ctx)` tooltip |
| 0x51ebf0 | 0x10 | 6: `64 a1 00 00 00 00` | draw sprite cursor |
| 0x51eb50 | 0x8 | 6: `83 ec 08 56 8b f1` | erase sprite cursor |
| 0x5243c0 | 0x0 | 5: `a1 d8 c0 57 00` | lock, compose, present |
| 0x485140 | 0x4 | 6: `55 8b ec 83 e4 f8` | iso tick (timer thread) |
| 0x4ef9e0 | 0x10 | 5: `83 ec 50 53 55` | `(hwnd, rect, flag, RECT*)` iso draw |
| 0x4ef4f0 | 0x0 | 5: `83 ec 70 53 55` | collect dirty spans |
| 0x4ea400 | 0x0 | 5: `a1 50 0a 58 00` | iso compose |
| 0x4ea230 | 0x18 | 7: `6a ff 68 86 9e 55 00` | `(ctx, w, h, canvasCtx, x, y)` allocate iso buffers |
| 0x534d60 | 0xc | 5: `8b 44 24 04 56` | `(w, h, 15)` spans constructor |
| 0x534e20 | 0x4 | 7: `83 ec 20 8b 54 24 24` | `(RECT*)` add to spans |
| 0x534df0 | 0x0 | 6: `8b d1 57 83 c8 ff` | clear spans |

Order for a fullscreen frame: 0x5243c0 → 0x523fe0 → windows → 0x539860 (Flip). Publish the UI picture at Flip; publish the
iso picture when 0x4ea400 returns on the timer thread. In the UI, the draw of gadget 0x2a's sprite marks where the iso
picture belongs.

## 10. Limits of this analysis

- Arguments shown as `..` or `?` were not resolved.
- No draw bypasses these functions, apart from the pixel loops in section 7. Confirmed at run time for menus, city,
  restaurant, pizza editor and statistics (`mirror.md`): the replay equals the guest picture in every frame.
