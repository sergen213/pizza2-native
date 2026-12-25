"""Drives widescreen_driver: the user's own game, running natively without a window. No game data is stored here."""
import os, shutil, struct, subprocess, tempfile, time

WM, GLE, SCREEN, SCREEN_STATE, FILM = 0x57C5E0, 0x57C670, 0x57C5B8, 0x56386C, 0x57DF90
CITY, INTERIOR, PAGES = (1, 2, 3), 4, (5, 6, 7)


class Crashed(Exception):
    pass


def s32(v):
    return v - (1 << 32) if v >> 31 else v


class Game:
    """width 0 runs at 800 without the widescreen module."""

    def __init__(self, driver, game_dir, width, log=None, without_program=False):
        self.dir = tempfile.mkdtemp(prefix="pc2-widescreen-")
        self.width, self.dx = width or 800, max(width - 800, 0)
        self.logfile = log or os.path.join(self.dir, "log.txt")
        env = dict(os.environ, SDL_AUDIO_DRIVER="dummy")
        if without_program: env["PC2_WITHOUT_PROGRAM"] = "1"
        self.p = subprocess.Popen([driver, game_dir, self.dir, str(width)], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                  stderr=open(self.logfile, "w"), text=True, env=env)

    def ask(self, line):
        try:
            self.p.stdin.write(line + "\n")
            self.p.stdin.flush()
            reply = self.p.stdout.readline().strip()
        except BrokenPipeError:
            reply = ""
        if not reply:
            raise Crashed(f"{line}: the driver has gone, see {self.logfile}")
        return reply

    def close(self):
        try:
            self.p.stdin.close()
            self.p.wait(20)
        except Exception:
            self.p.kill()
        shutil.rmtree(self.dir, ignore_errors=True)

    # ---- memory
    def peek(self, at, n=1):
        r = self.ask(f"peek {at:x} {n}")
        if r == "fault":
            raise IndexError(hex(at))
        return [int(v, 16) for v in r.split()]

    def u32(self, at): return self.peek(at)[0]
    def i32(self, at): return s32(self.peek(at)[0])
    def poke(self, at, v): self.ask(f"poke {at:x} {v & 0xffffffff:x}")

    def call(self, function, this, *args):
        """Runs a thiscall function of the game on its main thread."""
        return int(self.ask(f"call {function:x} {this:x} " + " ".join(f"{a & 0xffffffff:x}" for a in args)), 16)

    @property
    def gle(self): return self.u32(GLE)

    @property
    def scene(self):
        g = self.gle
        return self.i32(g + 0x290) if g and self.u32(g + 0x2D94) & 0xFF else 0

    @property
    def view(self): return self.u32(self.gle + 0x2FC)

    def state(self):
        v = [int(x) for x in self.ask("state").split()]
        s = dict(zip(("exited", "crashed", "x", "w", "wide", "stored", "changed", "mx", "my"), v))
        if s["crashed"] or s["exited"]:
            raise Crashed(f"the game ended, see {self.logfile}")
        return s

    def windows(self):
        """Visible windows bottom to top: (id, rect, [(gadget id, type, visible, rect on the screen)])."""
        wm = self.u32(WM)
        out = []
        for w in self.peek(wm + 0x14, self.u32(wm + 0x23C)):
            if not w:
                continue
            head = self.peek(w, 0x3D)
            if not head[0x4C // 4]:
                continue
            r, c = [s32(v) for v in head[2:6]], [s32(v) for v in head[6:10]]
            entries, count = head[0xEC // 4], head[0xF0 // 4]
            gadgets = []
            for g in self.peek(entries, count * 2)[::2] if count else []:
                if g:
                    f = self.peek(g, 17)
                    q = [s32(v) for v in f[10:14]]
                    gadgets.append((s32(f[1]), f[16], bool(f[8]), [q[0] + c[0], q[1] + c[1], q[2] + c[0], q[3] + c[1]]))
            out.append((head[1], r, gadgets))
        return out

    # ---- input
    def x(self, x):
        """Column of the original 800x600 layout to the column in the running game."""
        if not self.state()["wide"]: return x
        return x + self.dx if x >= 534 else x + self.dx // 2 if self.scene in PAGES else x

    def click(self, x, y, button="left", wait=0.5):
        self.ask(f"click {x} {y} {button}")
        self.wait(wait)

    def ui(self, x, y, button="left", wait=0.8): self.click(self.x(x), y, button, wait)
    def move(self, x, y, wait=0.1): self.ask(f"move {x} {y}"); self.wait(wait)

    def drag(self, x0, y0, x1, y1, button="left", ms=300):
        self.move(x0, y0)
        self.ask(f"down {x0} {y0} {button}")
        self.wait(0.1)
        n = max(ms // 16, 1)
        for i in range(1, n + 1):
            self.ask(f"move {x0 + (x1 - x0) * i // n} {y0 + (y1 - y0) * i // n}")
            time.sleep(0.016)
        self.wait(0.1)
        self.ask(f"up {x1} {y1} {button}")
        self.wait(0.2)

    def key(self, name, wait=0.3): self.ask(f"key {name}"); self.wait(wait)
    def shot(self, path): return self.ask(f"shot {path}") == "ok"

    def wait(self, seconds):
        time.sleep(seconds)
        self.state()

    def until(self, condition, timeout, what):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            if condition():
                return
            self.wait(0.05)
        raise TimeoutError(what)

    # ---- the map
    def camera(self):
        """Visible part of the map in map coordinates, the zoom, and the limits set by its picture."""
        v = self.view
        z, w, h = self.i32(0x580A50), self.i32(0x571950), self.i32(0x571954)
        x, y = self.i32(v + 0xE8), self.i32(v + 0xEC)
        left, top, right, bottom = [s32(q) for q in self.peek(v + 0x2C, 4)]
        mr, ml, mb, mt = [s32(q) for q in self.peek(v + 0x10168, 4)]
        return dict(x=x, y=y, w=w, h=h, zoom=z, min_x=left + ml, max_x=right - mr, min_y=top - mt, max_y=bottom + mb,
                    art_right=self.i32(v + 0x10160))

    def unpainted(self):
        """Marks the buffer of the map view, waits for a complete redraw, returns (pixels left, l, t, r, b) and its size."""
        iso = self.u32(0x57C5CC)
        sprite, w, h = self.u32(iso + 0x2F884), self.i32(0x571950), self.i32(0x571954)
        data, stride = self.u32(sprite + 0x2C), self.u32(sprite + 6) & 0xFFFF
        for _ in range(3):  # a redraw may be running while the buffer is being marked
            self.ask(f"fill {data:x} {stride * h} a7")
            self.poke(self.view + 0xF4, 1)
            self.wait(0.35)
            left = [int(v) for v in self.ask(f"marked {data:x} {w} {h} {stride} a7").split()]
            if not left[0]:
                break
        return left, w, h

    # ---- places
    def menu(self):
        while self.u32(SCREEN) == 0:
            if self.u32(FILM):
                self.key("Escape")
            self.wait(0.2)
        self.until(lambda: self.u32(SCREEN) == 0x15 and self.u32(SCREEN_STATE) == 0, 120, "main menu")
        self.wait(1)

    def campaign(self):
        self.click(698, 27, wait=0.8)
        self.click(698, 571, wait=1)
        self.click(698, 571, wait=0)
        self.city()

    def free_game(self, city=0):
        self.click(698, 68, wait=0.8)
        self.click(698, 571, wait=1)
        for _ in range(city):
            self.click(788, 45, wait=0.4)
        self.click(698, 571, wait=0)
        self.city()

    def city(self):
        self.until(lambda: self.scene == 1 and self.view and not self.u32(self.gle + 0x2DC), 240, "city")
        self.wait(1.5)
