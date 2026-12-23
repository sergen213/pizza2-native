# Resource formats

Formats used by `fastfood2.exe` 1.004 (GOG, sha256 `18cfd32e…9922fd`), how the engine loads them, and the objects it
builds in memory. All values are little-endian; addresses are virtual addresses in that executable (image base
0x400000). Readers are in `src/formats`, the command line tool is `tools/pc2-assets`.

**Status.** Everything below is confirmed from the code at the given addresses and from the shipped files, unless a line
says *hypothesis* or *unknown*. Measured on the GOG 1.004 data: 9,142 archive entries, 9 embedded entries and 42 loose
files parse; all 6,955 sprites and 36,713 animation frames decode and consume their pixel data to the last byte.

## Archives (`Resources/*.pak`, embedded `SpriteResource`)

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[0x20] | `ResourceFile-ID-7654` + `\n\r\x1a`, NUL padded |
| 0x20 | char[0x40] | `Created:<date>` |
| 0x60 | u32 | directory size in bytes |
| 0x64 | u32 | version, 100; the loader rejects larger values |
| 0x68 | u32 | 1 = scrambled directory. With 0 the loader never sets its directory pointers, so 0 is unusable |
| 0x6c | byte[] | directory, then file data |

Directory byte `i` is stored as `(plain ^ 0xaa) + i`, modulo 256 (0x401f30). Plain layout: u32 count, `count` records of
20 bytes, NUL-terminated names.

| Record offset | Type | Meaning |
|---|---|---|
| 0 | u64 | Windows FILETIME of the packed file; not read by the game |
| 8 | u32 | size |
| 12 | u32 | data offset, relative to 0x6c |
| 16 | u32 | name offset, relative to the first name |

Data is stored without compression, checksum or gaps. `main`, `movie` and `update` end with 12 extra bytes that no
directory entry covers (*unknown*; the engine never reads them). The loader (file 0x401af0, PE resource 0x401cf0) sorts the
records by name. The embedded archive is the PE resource of type `ResourceFiles`, name `SpriteResource`: eight window-frame
sprites and one font.

### Lookup

0x404500 builds two containers. An archive container holds up to 20 archives and searches them in mount order; the first hit wins (0x402060).

| Container | Pointer | Archives in order |
|---|---|---|
| main | 0x57c5d8 | `update.pak`, `main.pak`, `movie.pak`, embedded |
| iso | 0x57c5dc | `iso.pak` |

Sound has its own class: 0x5475a0 opens `sound.pak` through 0x53fda0 and prefixes names with `Sound\`.

0x402b80 lowercases the requested name, turns `/` into `\` and prepends the directory registered for its extension, even
when the name has a directory already. `x:\…` names are left alone.

| Container | Extension → directory |
|---|---|
| main | spr, ani → `sprites\`; fnt → `fonts\`; tga, pcx → `pictures\`; tab, ini, bin → `daten\`; bik → `movies\`; txt → `update\` |
| iso | spr → `isodaten\sprites\`; ani → `isodaten\anims\`; tga, pcx → `backgrounds\`; iso → `isokarten\`; db, idx → `isodaten\` |

Consequences:
- No name occurs in two main archives, so `update.pak` overrides nothing by position. Its texts are used because `.txt`
  maps to `update\`; the older copies in `main.pak` under `daten\` cannot be reached.
- Loose files are only tried after all archives (container + 0x1ab8 is 0). `language.ldf` is found that way.
- `.iso` and `.sty` files are opened with `ifstream` directly from `Isokarten\`, never through a container.
- Movies are not copied: 0x4025e0 opens the archive with `CreateFileA`, seeks to the entry and passes the handle to Bink.

## Sprites (`.spr`)

33-byte header, pixel data, then a palette for 8-bit images. Loader: 0x53c7f0.

| Offset | Type | Object | Meaning |
|---|---|---|---|
| 0 | u32 | | pixel data size |
| 4 | u8 | | pixel depth again; bit 7 = several palettes (low bits: count), bit 6 = palettes are `palette.db` indices |
| 5 | u8 | +0x04 | flags |
| 6 | u8 | +0x05 | 8 or 16 bits per pixel |
| 7 | s16 | +0x06 | width; for 16-bit images in **bytes** (2 × pixels) |
| 9 | s16 | +0x08 | height |
| 11, 13 | s16 ×2 | +0x0a, +0x0c | position of the trimmed image inside its canvas |
| 15, 17 | s16 ×2 | +0x0e, +0x10 | position in the artist's sheet; never read (*hypothesis* from the values) |
| 19, 21 | u16 ×2 | +0x12, +0x14 | canvas size before trimming, in pixels |
| 23 | u16 | +0x16 | padding |
| 25 | u32 | +0x18 | pixel data size |
| 29 | u32 | +0x1c | transparent palette index or RGB555 colour |

| Flag | Meaning |
|---|---|
| 0x01 | transparent runs are compressed |
| 0x02 | the key at +0x1c is transparent |
| 0x04 | the canvas position is valid; without it the engine uses 0,0 (0x53d100) |
| 0x10 | every pixel has a coverage level |

A file is one image. Animated widgets use numbered files (`PB13_00.spr`, `_01`, …). No shipped sprite uses bits 6 or 7;
the reader rejects them.

Pixel data, always row by row from the top. Runs never cross a row in the shipped data; the engine drops the excess.

| Flags | Unit |
|---|---|
| none / 0x02 | one pixel: u8 index or u16 RGB555 |
| 0x01 (with 0x02) | pixel, or key followed by a run length of the same size (u8 or u16) |
| 0x10, 8-bit | u8 level, u8 index; level 0: the second byte is a transparent run length |
| 0x10, 16-bit | u16 level × 256, u16 RGB555; level 0: the second word is a run length |

Levels are 0, 4, … 60. The blitter uses `level / 4` in 0..15 and `dst + (src − dst) × n / 15` per 5-bit channel (table built
at 0x53a140), so 60 is opaque. The same units occur with and without 0x01 when 0x10 is set.

Palettes are 256 × B, G, R. The engine reduces them to 5 bits per channel by dropping the low 3 bits (0x535e50). On a 565
display green gets a zero low bit, so 565 and 555 hold the same information.

Shipped combinations: 8-bit run-compressed 4,549, 8-bit coverage 2,250, 16-bit coverage 73, 16-bit run-compressed 60, the
rest uncompressed. `isodaten\sprites\blinki.spr` is 0×0.

### Map companions

`isodaten.idx` marks sprites that have companions drawn at the same place.

| File | Slot in the map entry | Meaning |
|---|---|---|
| `NAME.SPR` | +0x58 | the object |
| `NAME.L.SPR` | +0x5c | lit windows, drawn over the object once daylight falls to about 0xa0 (0x4edf30) |
| `NAME.S.SPR` | +0x60 | shadow, baked into the background picture (0x4f4ae0) |
| `NAME.M.SPR` | +0x64 | light glow, raises brightness (0x53bf00) |

In all 718 `.S` and 326 `.M` files the palette is the grey ramp `i,i,i`: the **palette index is the brightness**. Do not
treat them as pictures when replacing art.

## Animations (`.ani`)

Loader: 0x532c40.

| Offset | Type | Meaning |
|---|---|---|
| 0 | u32 | sequence count |
| 4 | u32 | frame count |
| 8 | u32 | equals the frame count in all files |
| 12 | u32 | 0xca420001 or 0xca420002; anything else is the old version 0 (`klingen`, `numbd`, `numbh`) |
| 16 | u32 | unknown |
| 20 | 28 bytes | same block as sprite offsets 5..32; size and position in it are not used |
| 48 | 0x98 × sequences | sequence records |
| … | u32 | size of the rest, including this field |
| … | s16[n] × 4 | widths (bytes for 16-bit), heights, x, y |
| … | u16[n] or u32[n] | data size per frame; u32 in version 2 |
| … | u8[n] | version 0 only; skipped (*unknown*) |
| … | bytes | frame data, encoded like a sprite with these flags and key |
| … | 768 bytes | palette when 8-bit |

Sequence record, versions 1 and 2: 16 segments of `s16 first, s16 last, s8 repeats, u8 ping-pong` (first = −1 ends the
list; first > last plays backwards), f64 step x, f64 step y at 0x60, 16 unknown bytes, name at 0x80 (16 bytes), u8 frames
per second at 0x90. The interval is `1000 / (fps × instance speed × set speed)` ms (0x533b90). Version 0 is converted at
0x533310: name first, six segments of four s32 `first, last, ping-pong, repeats`, the steps at 0x70, and frames per
**millisecond** as f64 at 0x80.

People have one sequence per direction and action; the step is the map distance per frame.

## Fonts (`.fnt`)

Loader 0x535180, drawing 0x5358d0. Six tables for the 224 characters 0x20..0xff, in this order: u8 width (2 × pixels), u8
height, u8 x, u8 y, s16 data size, u8 advance. Then u16 line height, s16 baseline (0 = y + height of `I`), and the glyphs.
Glyph data is row by row: level 1..15, or 0 followed by a run length. Text colour is applied when drawing.
`VEDANA11`/`VEDANA12` are misspelled in both the archive and the code.

## Pictures (`.tga`, `.pcx`)

0x535fc0 selects by extension: TGA 0x536350, PCX 0x536ab0, BMP 0x536160 (no BMP ships). TGA types 1–3 and 9–11, 8/15/16/24/32
bits, both vertical directions. The object keeps top-down rows: +4 width, +8 height, +0x0c size, +0x10 bits, +0x11 bytes
per pixel, +0x14 palette, +0x18 pixels, +0x1c file name. 16-bit pictures are converted to 565 when the display needs it.
City backgrounds are 4096 × 2048, 8-bit. `pictures\preview.pix` has no loader (*unknown* format).

## Maps

**`Isodaten.idx`** (0x4ea440): u32 count (2,467), then per sprite: u8 kind (0 = one of nine invisible markers such as
`EXIT.SPR`), char[50] name, u32 has `.L`, u32 has `.S`, u32 has `.M`, u32 animation count, and per animation 4 + 15 bytes of
parameters and char[50] name. In memory an entry is 0x48 bytes. Bytes after the NUL in fixed-size names are leftovers.

**`*.iso`** (0x4eb900):

| Offset | Meaning |
|---|---|
| 0x00 | u32 0x10 |
| 0x04 | u32; 0 = layers carry their sprite name |
| 0x08, 0x0c | tile size: 64 × 32 cities, 16 × 8 restaurants. The engine tests this 0x10 to tell them apart |
| 0x18, 0x1c | columns, rows (164 × 164; Paris 152 × 152; restaurants 260 or 280) |
| 0x20–0x37 | view position and extents, individual use not traced |
| 0x50 | char[30] background name |
| 0x74, 0x78 | record counts of two navigation graphs |
| 0x7c | graph records of 34 bytes: u8, u16 id, u8 type, u8, s32 cell, s32 x, s32 y, u16[8] neighbour ids (0xffff = none), u8 |

Cells follow row by row: u32 1 + u32 n skips n empty cells; any other value starts a cell of 30 bytes (s32 own number, u16,
5 × s32, 4 × u8) and two layers, ground and object: s32 sprite index and, if it is ≥ 0, char[50] name. Then u32 0, or 1 with
an extra list that no shipped map has. A cell is at x = (rows − row + column) × tile width / 2, y = (row + column) × tile
height / 2. Checked in all 25 maps: every own number equals its position, every layer name equals the index entry, every
neighbour id exists.

**`*.STY`** (0x4eb4f0): char[30] background, then pairs of s32 cell, s32 sprite until cell = −1. Applying a style replaces the
object layer of the listed cells and the background.

**`palette.db`**: u32 count (453), then palettes. Two identical copies ship; this executable opens neither.

## Other files

| File | Format |
|---|---|
| `language.ldf` | u32 count (2,361), NUL-terminated strings, addressed by index (0x5145a0) |
| `*.txt`, `*.ini` | text in a Western single-byte code page; `{f2}` and `{c0,0,0}` switch font and colour |
| `daten\size.tab` | 86 ingredients × 4 cut sizes × 8 variants × s16 width, height (0x4e4930) |
| `daten\ingredients.tab` | s16 x, y placement table, read by offset (0x511be0) |
| `daten\gamma.bin` | 170 × 170 test picture in the 3-byte map layer format, options screen (0x4a0680) |
| `sound.pak` | WAVE, 22,050 Hz: 1,390 IMA ADPCM (43 stereo, block 1024; the others mono, block 512), 99 PCM 16-bit mono |
| `movie.pak` | Bink `BIKi`: 97 portraits 100 × 100 at 12 fps, 11 clips 400 × 200 at 25 fps, one 400 × 268 at 29.97 fps |
| `texture.dat` | 40 bytes, *unknown*; the executable has no reference to the name |

## Sprites in memory

For matching a drawn sprite with replacement art.

### Sprite object, 0x50 bytes, vtable 0x55c82c

Created from a file by 0x53c7f0, empty by 0x53c710, destroyed by 0x53cf40.

| Offset | Type | Meaning |
|---|---|---|
| 0x04–0x1f | | header block of the file, see above |
| 0x20 | ptr | active palette object, 0 for 16-bit |
| 0x24 | ptr | palette list when there are several |
| 0x28 | ptr | u16[256] of the active palette (palette + 4) |
| 0x2c | ptr | pixel data as in the file; 0 until a lazy sprite is loaded |
| 0x30 | ptr | rotated or mirrored copy (0x53d840); when set it is drawn **instead** of +0x2c |
| 0x34, 0x35 | u8 | palette count, active palette |
| 0x36 | u8 | current orientation 0..7, 0xff = none |
| 0x37 | u8 | 1 = the copy at +0x30 has width and height exchanged |
| 0x38, 0x39 | u8 | lazy loading, data present |
| 0x3c, 0x40, 0x44, 0x48 | | file name, data offset 0x21, data size, container |

Palette object, 0x20c bytes: +0 pointer to the file's 768 B, G, R bytes; +4 u16[256] in display format; +0x206 s16 −1 when
owned by the sprite; +0x208 u8 1 when the table is 565.

What the engine changes after loading:
- 8-bit pixels and all coverage pixels (flag 0x10) stay exactly as in the file. 16-bit coverage pixels remain **RGB555**
  even on a 565 display; the blitter converts them.
- Opaque 16-bit pixels and their key are rewritten to 565 in place when the display object's +0x18 is 1 (0x53d4b0). For
  animations only the immediate load at 0x532c40 does this, not the lazy one, and their key stays RGB555.
- 0x48ce70 recolours sprites placed on the map by swapping channels. It rewrites only the u16 table; the 768 bytes stay
  original. Identify a sprite by the 768 bytes, and apply the tint separately.
- Map sprites are loaded lazily by 0x53cea0, on first draw or hit test.

### Animation set, 0x98 bytes, vtable 0x55c80c

| Offset | Meaning |
|---|---|
| 0x04–0x1f | header block; every draw overwrites +6..+0x0c with the current frame's size and position |
| 0x20, 0x24, 0x28, 0x2c | s16 arrays: width, height, x, y |
| 0x30 | u32 array: data sizes |
| 0x34, 0x35 | lazy loading, data present; 0x533400 loads |
| 0x48, 0x4c | instance capacity, instances of 0x48 bytes |
| 0x50 | sequence records |
| 0x64, 0x68 | sequence count, frame count |
| 0x78, 0x7c | palette object, its u16 table |
| 0x80 | pointer array: frame data, 0 = nothing to draw |
| 0x90 | f64 speed of the set |

Instance: +0 s32 sequence (−1 = free), +4 next frame time, +8 and +0x10 f64 position, +0x28 f64 speed, +0x32 s16 **frame**,
+0x34 s16 segment, +0x36 s16 repeat, +0x38 s8 direction, +0x3a u16 interval in ms, +0x3e u8 running.

### Where they are drawn

All are `thiscall` on the sprite or animation object and pop their arguments.

| Address | Arguments | Use |
|---|---|---|
| 0x53d570 | surface, x, y | sprite to a 16-bit surface; calls 0x53a780 |
| 0x5343d0 | surface, instance, f64 x, f64 y | animation to a 16-bit surface; calls 0x53a780 |
| 0x53a780 | surface, pixels, u16 table, x, y, width, height | the 16-bit blitter; −1 for width or height = from the header |
| 0x53d600 | layer, spans, x, y, brightness | sprite to the map layer, brightness −1 = daylight; calls 0x53b300 |
| 0x5344e0 | layer, spans, instance, f64 x, f64 y, mode, colour | animation to the map layer; calls 0x53b300, or 0x53b8f0 for special modes |
| 0x53d650 | layer, spans, x, y | glow: brightness = max(brightness, index); calls 0x53bf00 |
| 0x5346a0 | layer, spans, instance, f64 x, f64 y | the same for an animation, such as headlights (`*.M.ani`) |
| 0x53d690 | layer, x, y | shadow under people: brightness = min(brightness, index); calls 0x53b8f0 |
| 0x53d720 | x, y, mask | tests an ingredient against an 800-wide byte mask, draws nothing |

x, y is the canvas origin; the functions add the sprite's own position when flag 0x04 is set.

16-bit surface: +4, +8, +0x0c, +0x10 clip left, right, top, bottom; +0x18 u8 1 = 565; +0x20 pitch in pixels; +0x28 pixels
while locked.

Map layer (pointer at map object + 0x2f884, spans at 0x58072c): **3 bytes per pixel**, u16 colour and u8 brightness. 0x53c130
multiplies the two, with a 4 × 4 ordered dither on the brightness, when copying to the screen surface. Daylight is the
global at 0x585518, written per sprite; it is fixed at 0xf8 inside restaurants. So scaled city art has to follow this
order: colour and brightness first, glow and shadow on the brightness, multiplication last.

## Content hash

`content_hash(PixelView, Colors)` in `src/formats/sprite.h` identifies what is visible, independent of encoding, palette
order and display format. With `mix(x)`: `x *= 0x9e3779b97f4a7c15; x ^= x >> 32; x *= 0xd6e8feb86659fd93; x ^= x >> 32`,

    sum  = Σ mix(index << 32 | level << 16 | rgb555)      over pixels with level ≥ 1 (opaque = 15), index = y × width + x
    hash = mix(sum ^ mix(1 << 63 | width << 32 | height)) (0 becomes 1; 0 means malformed data)

Calling it on guest memory:
- `PixelView`: flags +4, depth +5, width (halved for 16-bit) and height from +6/+8, key +0x1c, data +0x2c with size +0x18.
  Animations: the arrays above, one view per frame.
- `Colors`: `bgr` = the 768 bytes at palette + 0. `pixels_are_565` only for 16-bit images without flag 0x10 on a 565 display.
- Hash once per object and frame, not per draw: about 670 Mpixel/s on the development machine, 22 µs for an average sprite.

The position inside the canvas is not part of the hash. 6,955 sprites have 6,644 distinct hashes and 36,713 frames have
22,829. Equal hashes are repeated art; all pairs among sprites and pictures have equal dimensions.

## Tool

    pc2-assets list <game-dir> [filter]
    pc2-assets info <game-dir> <name>
    pc2-assets extract|sprites-to-png|export <game-dir> <out-dir> [filter]

`export` writes `raw/<archive>/<name>`, `png/<archive>/<name>.png` and `index.json` (schema 1, one object per file). Images
have `w`, `h`, `frames`, `format`, `hash`; sprites add `x`, `y`, `canvas_w`, `canvas_h`; animations and fonts are packed into one
sheet with `frame_list` or `glyphs` giving size, position, sheet position and hash. PNG colours use the full 8-bit palette, a
little finer than the 5 bits the game shows. The output contains the game's own data: keep it private.
