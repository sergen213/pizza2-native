# Rendering analysis of `fastfood2.exe`

Subject: GOG 1.004, image base 0x400000, sha256 `18cfd32e0ac5…9922fd`. Addresses are virtual addresses and were
checked against the instruction bytes unless a line says *hypothesis*.
Hookable drawing functions are in `draw-hooks.md`; resolution changes are in `widescreen-analysis.md`.

## 1. DirectDraw

### 1.1 Interfaces

- The only DDRAW import is `DirectDrawCreate` (IAT 0x55c020, jump thunk 0x54cb86). There is one call, 0x537f2f:
  `DirectDrawCreate(NULL, &ctx->dd, NULL)`.
- No `QueryInterface` is made on any DirectDraw object and no DirectDraw IID exists in the file (searched for the
  IDirectDraw 1/2/4/7 and IDirectDrawSurface 1/2/3/4/7 GUIDs). Everything is **version 1**: `IDirectDraw`,
  `IDirectDrawSurface`, `IDirectDrawClipper`, 0x6c-byte `DDSURFACEDESC`, 3-argument `SetDisplayMode`.
  (pc2fix's `types.h` labels the pointers `LPDIRECTDRAWSURFACE7`; that is wrong.)
- No palettes, colour keys, overlays, Z buffers, `GetDC`, `IsLost`, `EnumDisplayModes`, `WaitForVerticalBlank`.
  All colour keying and blending is done by guest CPU code.

### 1.2 Methods the native implementation needs

Offsets are vtable byte offsets. All methods are `__stdcall` with `this` as the first stack argument.

| Object | Offset | Method | Call sites | Arguments actually passed |
|---|---|---|---|---|
| IDirectDraw | 0x08 | Release | 0x538846 | – |
| | 0x10 | CreateClipper | 0x539fcc | flags 0, out, NULL. Windowed only |
| | 0x18 | CreateSurface | 0x5380bf, 0x5384e5, 0x538b6e | desc (1.3), out, NULL |
| | 0x2c | GetCaps | 0x48181a | driver `DDCAPS` with `dwSize` = 0x16c, HEL NULL. Only `+0x3c dwVidMemTotal` is read (MiB, rounded up, `GLE+0x2e20`). It must be >= 8 MiB and `GlobalMemoryStatus.dwTotalPhys` > 64 MiB (`GLE+0x2e1c`), otherwise 0x485ac0 removes the farthest city zoom |
| | 0x4c | RestoreDisplayMode | 0x53882a | leaving fullscreen |
| | 0x50 | SetCooperativeLevel | 0x537f66, 0x53847e, 0x5384a6, 0x53883b, 0x5391f0, 0x5398f6 | hwnd; 0x13 (EXCLUSIVE\|ALLOWREBOOT\|FULLSCREEN), 0x10 (EXCLUSIVE) or 8 (NORMAL) |
| | 0x54 | SetDisplayMode | 0x53805f, 0x538495, 0x53a132 | `[0x574734]`=800, `[0x574738]`=600, 16. At 0x538495: desktop size, 16 |
| IDirectDrawSurface | 0x08 | Release | 0x5387f4, 0x53880e, 0x526271 (and destructor 0x5235b0) | – |
| | 0x14 | Blt | 0x538eac, 0x53a0f3 | see 1.4 |
| | 0x1c | BltFast | 0x538eda | x, y, src, `&srcRect`, 0x10 (`DDBLTFAST_WAIT`). Fullscreen path |
| | 0x2c | Flip | 0x5398c8 | NULL, 1 (`DDFLIP_WAIT`) |
| | 0x30 | GetAttachedSurface | 0x538359 | `DDSCAPS` = 4 (BACKBUFFER), out |
| | 0x54 | GetPixelFormat | 0x537e4e | `DDPIXELFORMAT`, `dwSize` = 0x20 |
| | 0x58 | GetSurfaceDesc | 0x53a094 | desc, `dwSize` = 0x6c; reads `dwHeight` (+8) and `dwWidth` (+0xc) |
| | 0x64 | Lock | 0x539004, 0x5390f4 | rect NULL, desc zeroed with `dwSize` = 0x6c, 1 (`DDLOCK_WAIT`), 0 |
| | 0x6c | Restore | 0x5391ce, 0x539206 | – |
| | 0x70 | SetClipper | 0x539ff6 | clipper. Windowed only |
| | 0x80 | Unlock | 0x539189, 0x53924c, 0x53926b | NULL |
| IDirectDrawClipper | 0x08 | Release | 0x53a000 | directly after SetClipper, so SetClipper must AddRef |
| | 0x20 | SetHWnd | 0x539fe5 | 0, hwnd |

Unused slots should be present and log + return `DDERR_UNSUPPORTED`.

### 1.3 Surfaces and pixel format

| Mode | Surface | `DDSURFACEDESC` passed |
|---|---|---|
| Fullscreen (0x537f20) | primary flip chain | flags 0x21 (CAPS\|BACKBUFFERCOUNT), `+0x14 dwBackBufferCount` = 1, `+0x68 dwCaps` = 0x218 (PRIMARY\|FLIP\|COMPLEX) |
| | back buffer | from GetAttachedSurface |
| Windowed (0x53842d) | primary | flags 1, caps 0x200 |
| | off-screen frame (0x538af0, called at the window-manager constructor 0x523100 with extra caps 0x2800) | flags 7, `+8` height 600, `+0xc` width 800, caps 0x2840 (OFFSCREENPLAIN\|SYSTEMMEMORY\|3DDEVICE) |

`GetPixelFormat` on the primary decides everything (0x537e00): `dwRBitMask` (+0x10) == 0xf800 sets the 565 flag
`ctx+0x18` = 1, otherwise 0 (treated as 555, masks 1f/3e0/7c00). `dwRGBBitCount` (+0xc) goes to `ctx+0x24`; the three
masks are only taken over when it is 15 or 16. There is no 8, 24 or 32-bit path: every blitter writes 16-bit pixels.
Art is stored as 555 and converted once at load when the flag is set (0x539340: `(p & 0xffe0) << 1 | p & 0x1f`).
Return RGB565 (0xf800/0x07e0/0x001f): the converted art always has green bit 0 = 0, and the blitters support both.

`Lock` must fill `dwHeight` (+8), `dwWidth` (+0xc), `lPitch` (+0x10, bytes, the game halves it with `sar`) and
`lpSurface` (+0x24).

**Surface memory must stay valid after Unlock.** The game locks the frame surface, stores `lpSurface` in its drawing
context, unlocks immediately (0x523e56..0x523e70 fullscreen, 0x523ece..0x523f00 windowed) and only then draws the whole
frame through the stored pointer. Consequences: `Unlock` is not "drawing finished"; the pixels of a frame are complete
at `Flip` (fullscreen) or at the following `Blt` (windowed). Allocate fixed memory per surface.
A second, redundant `Unlock` can follow (0x539230 when `ctx+0x2c` is still 1); its result is ignored.

### 1.4 Blt and Flip use

| Use | Address | Call |
|---|---|---|
| Colour fill of a surface | 0x53a060 `(surface, colour)` stdcall, pops 8 | GetSurfaceDesc, then `Blt(&{0,0,w,h}, NULL, &{0,0,w,h}, 0x01000400 (WAIT\|COLORFILL), &fx)`; `DDBLTFX.dwSize` = 100, `dwFillColor` at +0x50 (raw 16-bit value). Source surface is NULL with a non-NULL source rect |
| Copy, windowed (`ctx+0x94` != 0) | 0x538eac | `Blt(&dst, src, &srcRect, 0x01000000 (WAIT), NULL)`; `dst` = source rect + client origin (`ctx+0x84`,`+0x88`) in **screen** coordinates; never stretched |
| Copy, fullscreen (`ctx+0x94` == 0) | 0x538eda | `BltFast(x, y, src, &rect{x,y,r,b}, DDBLTFAST_WAIT)`, always same position |

Both copies are in 0x538da0 `ctx->copy(x, y, w, h, toBack, srcSurface)` (thiscall, pops 0x18). `toBack` = 1 copies
primary → back buffer, 0 copies back buffer (or `srcSurface`) → primary. The rectangle is clipped to `ctx+0x1a/+0x1c`.

End of frame (0x5243c0):

- Fullscreen: `Flip(NULL, WAIT)`, then copy primary → back for the dirty rectangle (whole screen when the rectangle's
  left is -999). The next frame relies on the back buffer already holding the previous picture.
- Windowed: copy off-screen → primary for the dirty rectangle.
- Mouse move (window thread, 0x525cf0): when the sprite cursor is active, lock back buffer, restore/draw the cursor,
  unlock, copy back → primary for the cursor rectangle. **There is no Flip**, so a copy whose destination is the primary
  must also present.

A native `Flip` may therefore copy back → front and leave the back buffer unchanged (the copy that follows is then an
identity), or really swap the two memories. Either is correct because the pointer is fetched again every frame.
Everything above runs under the window manager's critical section (`*(wm+0x1c8)`), except the FPS overlay, which locks
and draws on the **primary** in fullscreen (0x404af0 → 0x538f90 / 0x539260).

### 1.5 Errors and lost surfaces

- `DDERR_SURFACELOST` 0x887601c2: Lock/Blt/Flip call 0x5391a0 (Restore primary, then back), sleep 1–10 ms and retry.
  Lock 0x538fa0 retries once, Lock 0x5390b0 and Blt 0x538da0 up to 200 times. Flip retries without a limit.
- `DDERR_NOEXCLUSIVEMODE` 0x887600e1: SetCooperativeLevel(hwnd, 0x13) again (Flip 0x5398e8, Restore 0x5391e2).
- `DDERR_WASSTILLDRAWING` 0x887601ae: Flip sleeps 1 ms and retries forever.
- The error `switch`es after CreateSurface etc. only translate the HRESULT to an internal number (0xc8–0x13d).
- A native implementation never needs to report any of these: keep surfaces, always return `DD_OK`.

### 1.6 What else has to be true before a frame is drawn

- `bIsFocus` (0x584504, zero at start) is written only by `WM_ACTIVATEAPP` (0x1c) in the window procedure 0x525270.
  While it is 0, the fullscreen lock 0x538fa0 fails and nothing is drawn. The host must deliver
  `WM_ACTIVATEAPP(wParam=1)`. For wParam 1 the game also calls SetDisplayMode (fullscreen only) and Restore
  (0x53a110) and marks the whole screen dirty (0x526e50).
- `bFreezeFrame` (0x5844fc) must stay 0. When set, Lock and copy fail and Flip runs a 30 s message loop and exits.
- `hHandle` (0x57c0d8) is the quit event; when it is signalled frames and Restore stop.
- Mode switch: `bFullScreen` (0x563860, initial value 1) is read by the window thread 0x4047b0. 1 creates a
  `WS_POPUP|WS_VISIBLE` window of `GetSystemMetrics(SM_CXSCREEN/SM_CYSCREEN)`, 0 creates an 800x600 *outer size*
  captioned window at `[0x573d38],[0x573d3c]`.
- Windowed mode also calls `GetDeviceCaps(hdc, HORZRES/VERTRES/BITSPIXEL)` on the desktop. If BITSPIXEL is not 16 it
  requests exclusive mode and a 16-bit desktop mode (0x538470..0x538495), so return 16 there.
- 0x526200 toggles fullscreen/windowed at run time by destroying and recreating all DirectDraw objects.

Recommended: leave `bFullScreen` = 1 and report `SM_CXSCREEN/SM_CYSCREEN` = 800x600. The path has no clipper, no
screen-to-client offsets and an unambiguous end-of-frame (`Flip`).

A third path, a DIB frame shown with `CreateDIBSection`+`BitBlt` (0x539980), exists but is dead: it needs argument 6 of
0x523100 to be non-zero and the only caller passes 0 (0x40681f).

### 1.7 Drawing context (`ctx`, 0x9c bytes, vtable 0x55c818)

`[0x57c5c8]` is the root context. 0x539ea0 makes child contexts that share the DirectDraw pointers; every off-screen
render target is one, retargeted with 0x539280. Blitters take their destination from this object.

| Offset | Type | Meaning |
|---|---|---|
| 0x04, 0x08, 0x0c, 0x10 | int | clip **left, right, top, bottom** (right/bottom exclusive). Set by 0x539660 (l, t, r, b), clamped to 0x64 |
| 0x14 | int | 1 = DirectDraw surface, 0 = plain memory |
| 0x18 | byte | 1 = 565, 0 = 555 |
| 0x1a, 0x1c | u16 | width, height |
| 0x20 | int | pitch in **pixels** |
| 0x24 | int | bits per pixel |
| 0x28 | ptr | pixels (address of 0,0) |
| 0x2c | int | back buffer considered locked |
| 0x30 | byte | context usable |
| 0x34, 0x38, 0x3c | u32 | blue, green, red mask |
| 0x40 | ptr | {IDirectDraw, primary, back, lock target "back", lock target "front"} |
| 0x44 | HWND | window |
| 0x48 | int | 1 = DirectDraw pointers belong to the parent |
| 0x4c | int | 0 fullscreen, 1 windowed, 2 external surfaces, 3 child |
| 0x50, 0x54 | ptr | child list, parent |
| 0x58, 0x5c, 0x60 | int | DIB zoom and offset (1, 0, 0) |
| 0x64 | RECT | full bounds |
| 0x74 | int | CPU has MMX (0x539f20: `cpuid` leaf 1, EDX bit 23) |
| 0x78, 0x7c | int | x, y origin added after Lock (0) |
| 0x84 | RECT | client area in screen coordinates |
| 0x94 | int | clipper attached |
| 0x98 | int | fullscreen flip chain exists |

Off-screen picture (`CreateMemoryForDDrawSurface` 0x537230, 0x1c bytes used, vtable 0x55c814): `+4` width, `+8` height,
`+0xc` bytes, `+0x10` bits (8 or 16), `+0x14` palette (16-bit entries from `+4`), `+0x18` pixels, no row padding.

## 2. Threads and frame flow

Global objects: window manager `wm` = `[0x57c5e0]`, game loop entity `GLE` = `[0x57c670]`, iso engine =
`[0x57c5cc]`, root context = `[0x57c5c8]`.

| Thread | Draws | Lock |
|---|---|---|
| Main, 0x404af0 | whole UI frame, scene construction, minimap, one-off bakes | `*(wm+0x1c8)` |
| Window thread, 0x4047b0 / window procedure 0x525270 | sprite cursor on mouse move (0x525cf0) | `*(wm+0x1c8)` |
| Callback timer, 0x485120 → 0x485140, period 0x53 = 83 ms (`push 0x53` at 0x481712, created at 0x48172a) | the whole iso view into memory | `GLE+0x240` |

The iso thread does **not** take the window manager lock. It composes into the canvas sprite of gadget 0x2a, marks the
rectangle dirty (0x526dc0) and sets `hEvent`. The main thread may read that sprite in the middle of a write; the
original can tear here. Drawing hooks therefore need a per-thread recorder, and the iso result must be published in one
step when 0x4ea400 returns.

### 2.1 Main loop

0x404af0: wait for `{hHandle, hEvent}` for at most 20 ms → scene change 0x485bb0 → tick 0x525a10 → 0x526100. That
function draws only if something is dirty: 0x5243c0 locks, calls 0x523fe0, and presents (section 1.4).

### 2.2 Compose order, 0x523fe0 `wm->draw(ctx)`

1. Remove the sprite cursor by copying back its save-under (0x51eb50).
2. Clip to the dirty rectangle. Background picture `wm+0x1c4` with 0x5374e0, or clear with 0x539550.
3. Every window of `wm+0x14[]` (count `wm+0x23c`) in array order = z order, if visible (`+0x4c`): 0x52f2e0.
4. Popup menu `wm+0x240` (0x5287a0), tooltip `wm+0x244` (0x52e850), sprite cursor `wm+0x8310` (0x51ebf0).

0x52f2e0 `window->draw(ctx)`: clip to the window's dirty rectangle (`+0x38`) or to its full rectangle if `+0xe0` is set;
background from the first that exists of composed sprite `+0x50`, skin `+0x94`, picture `+0x138`; then clip to the
content rectangle and call vtable slot +4 `(ctx, windowX, windowY)` of each visible gadget in `+0xec` order. A window
without any background captures what is below it once (0x537390) and draws that capture afterwards.

| Gadget | Draw function | Uses |
|---|---|---|
| Button | 0x51f2b0 | 0x53d570 |
| Canvas (type 7) | 0x521270 | 0x53d570 of the canvas sprite |
| Edit field | 0x522250 | text |
| Slider | 0x529370 | 0x53d570 (bar baked by 0x52a440) |
| Picture, ANI, Bink (type 6) | 0x52b390 | 0x53d570, 0x5343d0, 0x5374e0 |
| Text / rich text | 0x52be20 / 0x52cbf0 | 0x535740, 0x535800 |
| Text button | 0x52d750 | sprite + text |

### 2.3 Dirty rectangles

`wm+0x1a4` is a single RECT, extended by 0x526dc0; left = -999 means none. Only this rectangle is redrawn and, after the
Flip, copied from primary to back. Forcing the whole screen each frame is safe (0x526e50 does it) and is the simplest
model for a GPU mirror. `wm+0x238` = 1 requests a full clear and redraw.

There are no scrolling copies. Moving the map redraws the complete iso view. The text list and sliders redraw as well.

### 2.4 Cursor

The normal cursor is a Windows cursor: window message 0x400 leads to `SetCursor`. The software cursor
(0x51ebf0/0x51eb50, save-under with 0x53a270) is used only for the ingredient carried in the pizza editor (0x499c40,
0x49d970; rotated with 0x527a80). Mirror it as an overlay drawn at presentation; do not record the save-under copies.

### 2.5 Dead code

Never active in this executable (all writes store 0): screen transitions `wm+0x83ac` (0x51fa80, 0x51fb00, 0x51fda0,
0x520640), overlay sprite `wm+0x839c..0x83a8`, window callbacks `window+0x27c/+0x284`, the DIB path (1.6).

### 2.6 Object fields

| Object | Fields |
|---|---|
| wm | `+0xc` ctx, `+0x14` windows, `+0x1a4` dirty, `+0x1b4` fullscreen, `+0x1c4` background, `+0x1c8` lock, `+0x234/+0x238` redraw flags, `+0x23c` count, `+0x240` menu, `+0x244` tooltip, `+0x248/+0x24c` mouse, `+0x270/+0x274` width/height, `+0x8310` sprite cursor, `+0x83d0` frame dirty |
| Window (0x2c8) | `+4` id, `+8` RECT, `+0x18` content RECT, `+0x38` dirty, `+0x4c` visible, `+0x50` composed background, `+0x94` skin, `+0xdc` ctx, `+0xe0` full redraw, `+0xec` {gadget*, id}[], `+0xf0` count, `+0x138` picture |
| Gadget | `+4` id, `+0x20` visible, `+0x28` hit RECT, `+0x38/+0x3c` draw position, `+0x40` type. All relative to the window |
| Canvas | `+0x60` sprite, `+0x68` ctx |

## 3. Iso view (city and restaurant interior)

Both are drawn by 0x4ef9e0 into an off-screen buffer with **3 bytes per pixel: 16-bit colour, 8-bit light**
(`iso+0x2f87c` ctx, `+0x2f884` sprite). The pitch field of this one ctx is in bytes. 0x4ea400 → 0x53c130 multiplies
colour by light into the 16-bit canvas sprite of gadget 0x2a (`iso+0x2f880`); the UI then draws that sprite like any
other.

Zoom `[0x580a50]` (copy of `GLE+0x2da0`) is 0, 1 or 2 and zooms **out**: the buffer is `596<<z` x `551<<z` and compose
takes every 2^z-th pixel and row. Interior is always zoom 0 (0x488de0). Zoom 1 and 2 discard pixels, so a GPU mirror can
improve them by filtering.

Per frame, 0x485140: apply zoom change (0x4ea230 reallocates) → camera movement → ambient light 0x485820 → 0x4ef9e0 →
mark dirty. If `GLE+0x300` is set a picture replaces the view.

0x4ef9e0 `(hwnd, cellRect, flag, RECT*)`, order:

1. Re-bake changed city ground (0x4f4400, permanent change of the 8-bit ground picture).
2. 0x4ef4f0 collects the changed regions as spans `[0x58072c]`. `view+0xf4` != 0 (camera moved, light changed) means the
   whole view.
3. Ground: city `view+0x70` with 0x5376b0; interior (`view+0xc` == 0x10) `+0x74` and optional `+0x78` with 0x53d600;
   otherwise tiles through 0x4ee010.
4. Radius rings 0x4899d0 / 0x4f3510: written to the light byte only.
5. Cells back to front: objects 0x4ee010, night lights 0x4edf30, people 0x4ee840, symbols 0x4ee370 / 0x4ee6d0,
   placement ghost 0x4ede90.
6. City only: people again as a yellow outline where they are hidden (mode 1), then a reverse pass (mode 2) that fills
   the person's own colour.
7. Debug paths (0x4edc90), flying objects with numbers, compose 0x4ea400, clear spans.

The colour written by 0x53b300 also resets the light byte, to its light argument or the ambient light `[0x585518]`
(interior 0xf8, city from the clock). Light sprites raise it with max, man shadows lower it with min.

Side effect: 0x4ee010 advances animations and calls the random generator (range 1..10000) once per idle animated object
in the view. A wider view calls it more often. *Hypothesis: harmless; it matters only for bit-exact replays.*

Compose: `out = channel5 * ((light + dither) >> 3) / 32` through the 32x32 table `[0x584510]` (built in 0x53c130), 4x4
signed dither bytes at 0x574798. The dither is only needed for 16-bit output; leave it out on the GPU.

## 4. Screens

`GLE+0x290` is the current scene, `+0x2dc` the requested one; 0x485bb0 destroys and rebuilds all windows. `[0x56386c]`
is the outer state.

| Scene | Main window | Contents |
|---|---|---|
| outer 0x15 | main menu 0x476920 (caller 0x4052c0), `pe_startscreen.tga` | full 800x600 picture, sprite buttons |
| outer 0x16 / scene 0x16 | mission briefing 0x474df0 | full picture + text |
| 1, 2, 3 | city 0x430a80, `bg001.spr` | canvas 0x2a at (0,0) 596x551, sidebar, status bar. 1 normal, 2 and 3 other sidebar panels |
| 4 | restaurant interior 0x41a2b0 or 0x44d4a0, `bg001.spr` | same layout |
| 5 | pizza editor 0x4258c0, `bg002.tga` | editor area 597x551, sprite cursor, sidebar |
| 6 | statistics 0x443520, `bg003.tga` | full-window pages and graphs in canvases, sidebar |
| 7 | options 0x4275a0, `bg001.spr` | sidebar |
| 9, 0xa / 0xb | result points / result graph | full pictures |
| 0xc | video, `bg004` | Bink |
| 0x19 | free play set-up 0x4756e0 | full picture |
| 0x1d | leaves the game loop | – |

Sidebar elements are separate windows above the main window: panel at (0x231,0xda) 239x382 `submenue.spr`, tabs at
(0x237,0xf8) 39x303 `dummysprite.spr`, minimap 128x128 at (0x27b,0x21). The minimap window is created once (0x481751) and
is hidden and shown per scene; it is not hidden by the cases for scenes 5, 6 and 7.

Movies (0x4ce9d0): black 800x600 picture, video at (0,100); each Bink frame goes through 0x52bbc0 into a picture and then
the normal gadget path.
