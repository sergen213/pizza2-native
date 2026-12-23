# Input analysis

Target: GOG 1.004 `fastfood2.exe`. "Emulated" = original code run in Unicorn; "inferred" = read from the code only.

## 1. Path of an event

1. Window thread: `GetMessageA` → WndProc 0x525270 → 0x5252E0.
2. 0x525CF0 stores it in a ring of 1024 entries in the menu object (pointer at 0x57C5E0).
3. Main thread: `ProcessGameTick` 0x525A10 takes **one** entry per call and passes it to 0x525FD0.
4. Mouse 0x524990, wheel 0x524860, keys 0x5247F0. Controls answer through a second ring of 1024 callbacks
   (+0x32BC, 20 bytes each; 0x525BC0 writes, 0x525AF0 empties it completely in the same tick).
5. Unhandled events reach the game callback 0x4058D0 (keys 0xE, move 0x12, left 0xF/0x10, right 0x14/0x15, quit 0x17).

Event ring entry, 12 bytes from +0x2B4: message, wParam, lParam. Read index +0x32B4, write index +0x32B8, capacity
1023, new entries are dropped when full. No lock: one writer and one reader.

## 2. Messages handled

| Message | Handling | Returns |
|---|---|---|
| 0x02 DESTROY | quit event, `PostQuitMessage(0)`, clears GWL_USERDATA | 0 |
| 0x03 MOVE, 0x7E DISPLAYCHANGE | unless iconic, `ClientToScreen(0,0)` → surface offset (0x53A020) | 0 |
| 0x0F PAINT | `GetUpdateRect`, `BeginPaint`, copies the rectangle, `EndPaint` | 0 |
| 0x10 CLOSE | `DestroyWindow` | 0 |
| 0x14 ERASEBKGND | nothing | 1 |
| 0x1C ACTIVATEAPP | wParam → 0x584504; with 1 also `SetDisplayMode` and full redraw | 0 |
| 0x100 KEYDOWN | table 0x573CC8 (section 4); others go to `DefWindowProcA`. Repeats are not filtered | 0 |
| 0x102 CHAR | wParam unchanged | 0 |
| 0x104 SYSKEYDOWN | only wParam 0x58 (Alt+X) and 0x73 (Alt+F4): quit | 0 |
| 0x112 SYSCOMMAND | 0x4200, 0x4210, 0x4300, 0x4310 (developer menu entries), others default | 0 |
| 0x200 MOUSEMOVE | event, may be merged | 0 |
| 0x201 LBUTTONDOWN | `SetCapture`, event, may be merged | 0 |
| 0x202 LBUTTONUP | `ReleaseCapture`, event | 0 |
| 0x204 / 0x205 RBUTTON | event (down may be merged), no capture | 0 |
| 0x20A MOUSEWHEEL | event | 1 |
| 0x400 | `SetClassLongA(GCL_HCURSOR, lParam)`, `SetCursor(lParam)`, sets `mousesetevent` | 0 |

Everything else, including KEYUP, middle button and DBLCLK, goes to `DefWindowProcA`. The window class has no
CS_DBLCLKS, so double-click messages must never be sent.

Mouse lParam: x = low word, y = high word, **unsigned** (0x526094, 0x52609A). Send only 0..799 and 0..599.
wParam of button-down is used once: bit 4 (Shift) with the right button opens a developer "save dialog" file box when
the window mode is not full screen (0x524AC8..0x524AEB). `GetSaveFileNameA` must return 0.

Wheel: lParam is in **screen** coordinates (`ScreenToClient`, 0x5248A7). Only the sign of the high word of wParam is
used, so send one message per notch. Ignored while a control is held.

## 3. Lost, moved and late clicks

**Merging (confirmed, emulated).** For moves and button-down events 0x525CF0 looks for a queued entry with the same
message, starting after the read position, and overwrites its coordinates instead of adding a new one
(0x525E9D..0x525ECD). A button-up is dropped when no button-down was added since the last one (+0x8350 left, +0x834C
right). While the main thread is busy:

| Sent | Left in the ring |
|---|---|
| move, down 2, up 3, down 4, up 5 | move, down **4**, up 3 — the second click is lost |
| move, down at A, up, move, down at B, up | move, down at **B**, up at A, move — the click on A lands on B, the other is lost |

It needs one unread entry in front, normally a mouse move. The same happens with the right button.

**One event per tick (confirmed).** Move, down and up need three ticks: up to 60 ms in a game (20 ms wait), 30 ms in
menus, plus drawing time. Every typed character costs a tick; this explains the "laggy text input" reported on
[PCGamingWiki](https://www.pcgamingwiki.com/wiki/Fast_Food_Tycoon_2) when each tick includes a slow DirectDraw copy
(inferred).

**Window thread blocked (confirmed in code).** While a sprite cursor is active a mouse move takes the menu lock +0x1C8 and draws from the
window thread (0x525D44). The main thread holds this lock during composition and presentation (0x526100, 0x5243C0).
A slow present therefore stalls the message queue.

**Shared coordinates.** Callbacks carry a pointer to one static point (0x584220). Two mouse events must not be
processed before the callbacks of the first have run, so a plain "empty the ring" loop inside step 3 is wrong.

### Fixes (`src/game/input.cpp`, `src/game/timing.cpp`)

| Fix | How |
|---|---|
| Merge only moves | 0x525E95: `8B 44 24 24 33 D2 3B C2 75 30` → `33 D2 81 FD 00 02 00 00 75 30` (`xor edx,edx; cmp ebp,0x200; jne 0x525ECF`) |
| No waiting while input is queued | the waits of the main loop (0x404E51), main menu (0x40537F) and modal dialogs (0x406E50, 0x498867, 0x49EE69, 0x526CA1) return at once when +0x32B4 ≠ +0x32B8. `DispatchMessageA` sets an event that ends them |

Several events per tick were not added: with the second fix an event waits for one pass of the loop only, and the
shared coordinate makes it risky.

Live, native build, posted from another thread:

| Test | Original waits and merging | Fixed |
|---|---|---|
| Button press until handled, 200 presses | median 16.6 ms, 95 % 31.2, max 33.7 | median 0.03 ms, 95 % 1.1, max 3.1 |
| 100 complete clicks at different places without a pause | 1 press arrived, its release at another place | 100 of 100, in order and in place |
| Press during 1000 moves per second | median 40.6 ms, max 58.9 | median 0.02 ms, max 1.6 |

At 1000 Hz 4887 of 5000 moves reached the game; the others were merged. CPU use 15 % of a core.

## 4. Keyboard

`WM_KEYDOWN` codes put into the event (table 0x573CC8, VK → code):

| VK | Code | VK | Code |
|---|---|---|---|
| Backspace | 300 | Insert, Delete | 311, 312 |
| Home, End | 302, 308 | F1..F12 | 313..324 |
| Up, Down, Left, Right | 303, 309, 305, 307 | Pause | 401 |
| PgUp, PgDn | 304, 310 | Help (0x2F) | 400 |
| Numpad 5 | 306 | | |

`WM_CHAR` values share the number space (Backspace also arrives as char 8). Characters must be Windows-1252; Ctrl+letter
is 1..26. Both messages are needed: text fields use characters, navigation uses the codes.

A focused control gets the key first, then window hotkeys, then the game (0x4058D0):

| Key | Action |
|---|---|
| F1..F5 | switch to view 1, 4, 5, 6, 7 (0x405FA5..0x406052) |
| Left or Right arrow | the same action: select and centre the current branch, or the first one, in views 1 to 3 (0x405F24) |
| Space | drop the object being placed (0x405DCF) |
| Pause | pause dialog (0x4060C3) |
| Ctrl+B | building list (0x405DF5) |
| Ctrl+F | text dialog (0x405E00), purpose not checked |
| Ctrl+P | screenshot `pizza_shot%d.tga` in the working directory, then beep (0x405CCE) |
| Ctrl+Q | save again to the slot used last in this session, else open the save page (0x405EDB) |
| Ctrl+S, T, O, L, P in a row | cheat mode 0x57C5B4 |
| cheat mode only | F7 sound on/off, F9 fast clock, Pause without dialog, Enter, Ctrl+K, g, m |

Lists take Up, Down, PgUp, PgDn and Enter (0x4C67F0) and move the cursor with `SetCursorPos` (0x4C67E0).

In the furniture view (view 5) releasing the right button turns the selected piece: index + 1, modulo 8 (callback 0x15
in 0x4058D0 → 0x527A80).

`GetAsyncKeyState` is used once: VK_CONTROL when the right button starts scrolling (0x48961D). Return the state at the
time of the press, not of the call.

## 5. Scrolling

**There is no edge scrolling and no arrow-key scrolling.** The camera setter 0x48B8A0 is called only from the minimap
(0x481CCE), right-button scrolling and zoom (0x4852BC, 0x485395, 0x4853FB), "go to object" (0x4D240D) and follow mode
(0x5080D9).

Right button on the map (0x4894D0):

* Press: remembers the position, hides the cursor (message 0x400 with 0), moves the cursor to the middle of the view
  (`SetCursorPos`, 0x527E20) and removes queued moves.
* Every move: adds the delta to 0x57C660/0x57C664, asks for an immediate redraw and **recentres the cursor again**.
* Redraw without Ctrl (mode 1): camera += delta × zoom, then the sums are cleared. Option 0x57BA08 inverts it.
* Redraw with Ctrl (mode 2): the sums are not cleared and act as a speed: camera += sum × zoom × seconds.
* Release: cursor restored to the press position. Less than 3 px of movement within 200 ms opens the building list.

Deltas are computed against +0x248/+0x24C, which 0x527E20 sets to the recentred position.

**The original loses distance (live).** Moves that happen between a move and its recentring are measured from the wrong
place, and the sums are changed on the main thread while the timer thread reads and clears them. With a pointer that
obeys `SetCursorPos`, 400 px of mouse movement scrolled the map by 212 to 279 px, at every redraw period.

The native build does not move the pointer during a drag:

* The host locks the pointer and lets its position run on, also past the edges of the screen.
* 0x525FD0 is hooked: during a drag each event is presented as a step from the middle of the view, so it always hits the
  map. At most 250 px per event; the rest follows with the next one.
* The calls of 0x527E20 at the start (0x489616) and on each move (0x489740) do nothing. The call at the release
  (0x489531) still puts the pointer back to where the drag began.
* Adding (0x4896A3) and reading (0x4853C3, 0x4853C9, 0x4853DF, 0x4853EB) are atomic, and the clearing at 0x485400 is gone.

Live: 400 px gives exactly 400 px, at 83, 16 and 8 ms, with moves every 8 ms and every 1 ms. Ctrl glide with 50 px
offset: 51 px in one second.

Edge or keyboard scrolling can be added by calling 0x48B8A0 (this = game 0x57C670, map = game+0x2FC, new x, new y) on
the timer thread while holding the iso lock game+0x240. Current position: map+0x24, map+0x28. Scale by elapsed time.

## 6. Cursors

* Normal pointer: the **system** arrow or hourglass, set through message 0x400. The host has to show one.
* Sprite cursor (object +0x8310, enabled by 0x527A10): furniture placement and similar. Drawn into the surface with a
  saved background, by the window thread on moves and by the main thread on redraws.
* Dragged sprite (+0x839C, active when +0x83A8): drawn once per composition at the last processed mouse position, so it
  lags behind the pointer by the event delay of section 3.
* Movies hide the pointer (0x4CE950).

## 7. Double click

Only text fields detect it: two presses less than 300 ms apart on an active field (0x5224AA..0x5224C3, `cmp eax, 0x12C`).
The time is taken when the event is **processed**, not when it happened, so a busy main thread changes the result. The
timer is global: a press on any text field counts. No other control has a double-click action in this path.

## 8. Not verified

* Real hardware: all live numbers come from posted events, without SDL and the compositor.
* Exact purpose of Ctrl+F and of the developer system-menu commands.
