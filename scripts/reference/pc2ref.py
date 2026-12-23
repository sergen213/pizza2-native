#!/usr/bin/env python3
"""Drives the original game under Wine: starts it, replays a click path, takes pictures, reads guest memory.

Run through run.sh, which provides the private screen, the null sound device and the prefix.

    run.sh play <path>... [--trace CHANNELS] [--out DIR] [--seed N] [--native COMMAND]
    run.sh repl                 commands on stdin, one JSON step per line (for finding coordinates)

A path file is {"about": text, "steps": [[verb, args...], ...]}; the verbs are the methods of Player whose names begin
with do_. Coordinates are client pixels of the 800x600 screen. See docs/reference-baseline.md.
"""
import argparse
import ctypes
import json
import os
import pathlib
import re
import shlex
import shutil
import signal
import struct
import subprocess
import sys
import time

import numpy
from PIL import Image
from Xlib import X, XK, display
from Xlib.ext import xtest

HERE = pathlib.Path(__file__).resolve().parent
GAME = pathlib.Path(os.environ["PC2_REF_GAME"])
OUT = pathlib.Path(os.environ["PC2_REF_OUT"])
EXE = "fastfood2.exe"
SCREEN_STATE = 0x56386C     # requested screen, zero once it is open
CURRENT_SCREEN = 0x57C5B8   # last non-zero value of SCREEN_STATE
FILM = 0x57DF90             # the Bink window while a film plays (0x4CE9D0)
GAME_LOOP = 0x57C670        # GameLoopEntity*, null outside a game
GAME_RUNNING = 0x2D94       # byte in it, tested by the game loop 0x404AF0
WORLD_CLOCK = 0x94          # WorldClock* in it
SRAND_LOAD = 0x54F0DA       # srand: mov ecx,[esp+4]

BUTTONS = {"left": 1, "middle": 2, "right": 3}


class Player:
    def __init__(self, out, trace=None, seed=None, native=None):
        self.out = out
        self.seed = seed
        self.native = native
        self.out.mkdir(parents=True, exist_ok=True)
        self.trace = trace
        self.display = display.Display()
        self.root = self.display.screen().root
        self.pid = None
        self.wine = None
        self.memory = None
        self.log = []
        self.started = time.monotonic()
        # Wine's processes detach from us; adopt them so that ptrace_scope=1 still lets us read their memory.
        ctypes.CDLL(None).prctl(36, 1, 0, 0, 0)

    def note(self, **fields):
        fields = {"t": round(time.monotonic() - self.started, 3), **fields}
        self.log.append(fields)
        print(json.dumps(fields), flush=True)

    # process -------------------------------------------------------------------------------------------------------
    def command(self):
        return shlex.split(self.native) if self.native else ["wine", self.executable()]

    def executable(self):
        """The original, or a copy whose srand() always uses our seed (4 bytes differ) so that runs can be compared."""
        if self.seed is None:
            return EXE
        image = bytearray((GAME / EXE).read_bytes())
        offset = SRAND_LOAD - 0x400000     # .text: raw offset equals the relative address in this file
        if image[offset:offset + 4] != bytes.fromhex("8b4c2404"):
            raise SystemExit("unexpected executable, cannot fix the seed")
        image[offset:offset + 4] = bytes([0x6A, self.seed & 0x7F, 0x59, 0x90])     # push seed; pop ecx; nop
        name = "seeded-" + EXE
        (GAME / name).write_bytes(image)
        return name

    def start(self):
        environment = dict(os.environ)
        environment["WINEDEBUG"] = self.trace or "-all"
        errors = open(self.out / "wine.log", "wb") if self.trace else subprocess.DEVNULL
        self.started = time.monotonic()
        self.wine = subprocess.Popen(self.command(), cwd=GAME, env=environment,
                                     stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=errors)
        for _ in range(600):
            self.pid = self.find_game()
            if self.pid:
                break
            time.sleep(0.05)
        else:
            raise SystemExit("the game did not start")
        self.memory = os.open(f"/proc/{self.pid}/mem", os.O_RDONLY)
        self.note(event="process", pid=self.pid)

    def find_game(self):
        """Our process that has the guest image mapped at its preferred address (Wine and the native host alike)."""
        marker = os.environ["PC2_HEADLESS_ID"].encode()
        for entry in pathlib.Path("/proc").iterdir():
            if not entry.name.isdigit():
                continue
            try:
                command = (entry / "cmdline").read_bytes().split(b"\0")[0]
                if not self.native and not command.lower().endswith(EXE.encode()):
                    continue
                if b"PC2_HEADLESS_ID=" + marker not in (entry / "environ").read_bytes():
                    continue
                if "\n00400000-" in "\n" + (entry / "maps").read_text():
                    return int(entry.name)
            except OSError:
                continue
        return None

    def alive(self):
        return self.pid and pathlib.Path(f"/proc/{self.pid}").exists() and \
            pathlib.Path(f"/proc/{self.pid}/stat").read_text().rsplit(")", 1)[1].split()[0] != "Z"

    def stop(self):
        if self.memory is not None:
            os.close(self.memory)
            self.memory = None
        if self.alive():
            if self.native:
                os.kill(self.pid, signal.SIGTERM)
            else:
                subprocess.run(["wineserver", "-k"], check=False)
        try:
            self.wine.wait(10)
        except subprocess.TimeoutExpired:
            self.wine.kill()
        self.pid = None

    def peek(self, address, size=4):
        return os.pread(self.memory, size, address)

    def u32(self, address):
        return struct.unpack("<I", self.peek(address))[0]

    # picture -------------------------------------------------------------------------------------------------------
    def grab(self):
        geometry = self.root.get_geometry()
        image = self.root.get_image(0, 0, geometry.width, geometry.height, X.ZPixmap, 0xFFFFFFFF)
        pixels = numpy.frombuffer(image.data, numpy.uint8).reshape(geometry.height, geometry.width, 4)
        return pixels[:, :, 2::-1]

    # input ---------------------------------------------------------------------------------------------------------
    def move(self, x, y):
        xtest.fake_input(self.display, X.MotionNotify, x=int(x), y=int(y))
        self.display.sync()

    def button(self, name, press):
        xtest.fake_input(self.display, X.ButtonPress if press else X.ButtonRelease, BUTTONS[name])
        self.display.sync()

    def key(self, name, press):
        code = self.display.keysym_to_keycode(XK.string_to_keysym(name))
        if not code:
            raise ValueError(f"unknown key {name}")
        xtest.fake_input(self.display, X.KeyPress if press else X.KeyRelease, code)
        self.display.sync()

    # steps ---------------------------------------------------------------------------------------------------------
    def do_wait(self, seconds):
        time.sleep(seconds)

    def do_move(self, x, y):
        self.move(x, y)

    def do_click(self, x, y, button="left", settle=0.15, hold=0.12):
        """The game samples the pointer once per frame, so the move, the press and the release are spread out."""
        self.move(x, y)
        time.sleep(settle)
        self.button(button, True)
        time.sleep(hold)
        self.button(button, False)
        time.sleep(settle)

    def do_doubleclick(self, x, y):
        self.do_click(x, y, hold=0.05)
        self.do_click(x, y, hold=0.05, settle=0.05)

    def do_drag(self, x0, y0, x1, y1, button="left", seconds=0.6):
        self.move(x0, y0)
        time.sleep(0.15)
        self.button(button, True)
        steps = max(2, int(seconds / 0.03))
        for step in range(1, steps + 1):
            self.move(x0 + (x1 - x0) * step / steps, y0 + (y1 - y0) * step / steps)
            time.sleep(0.03)
        self.button(button, False)
        time.sleep(0.15)

    def do_down(self, button="left"):
        self.button(button, True)

    def do_up(self, button="left"):
        self.button(button, False)

    def do_key(self, name, hold=0.08):
        self.key(name, True)
        time.sleep(hold)
        self.key(name, False)
        time.sleep(0.1)

    def do_chord(self, modifier, name):
        self.key(modifier, True)
        time.sleep(0.04)
        self.do_key(name)
        self.key(modifier, False)
        time.sleep(0.04)

    def do_type(self, text):
        for letter in text:
            shifted = letter.isupper()
            if shifted:
                self.key("Shift_L", True)
            self.do_key({" ": "space", "-": "minus", ".": "period"}.get(letter, letter.lower()), hold=0.05)
            if shifted:
                self.key("Shift_L", False)

    def do_shot(self, name):
        Image.fromarray(self.grab()).save(self.out / f"{name}.png")
        self.note(event="shot", name=name, screen=self.u32(CURRENT_SCREEN) if self.alive() else None)

    def do_burst(self, name, count, interval=0.05, timeout=10):
        """Saves the next pictures that differ from the one before, for screens that are visible only briefly."""
        end = time.monotonic() + timeout
        last, number = None, 0
        while number < count and time.monotonic() < end:
            picture = self.grab()
            if last is None or not numpy.array_equal(picture, last):
                Image.fromarray(picture).save(self.out / f"{name}-{number:02d}.png")
                self.note(event="shot", name=f"{name}-{number:02d}")
                last, number = picture, number + 1
            time.sleep(interval)

    def do_wait_screen(self, state, timeout=120):
        """Waits until the main loop (0x4052C0) has opened the given menu screen."""
        self.wait_for(lambda: self.u32(CURRENT_SCREEN) == state and self.u32(SCREEN_STATE) == 0, timeout,
                      f"screen {state:#x}")
        self.note(event="screen", screen=state)

    def do_wait_films(self, timeout=60):
        """Presses Escape until neither start film is left. Escape does nothing on the loading picture."""
        end = time.monotonic() + timeout
        while self.u32(CURRENT_SCREEN) == 0 and time.monotonic() < end:
            if self.u32(FILM):
                self.do_key("Escape")
            time.sleep(0.2)

    def do_wait_game(self, timeout=180):
        """Waits until a city is loaded and its loop runs."""
        self.wait_for(lambda: self.clock() is not None, timeout, "game")
        self.note(event="game", clock=self.clock())

    def do_wait_clock(self, season, quarter, timeout=240):
        """Waits for a quarter (0..3) and a quarter of an hour (0..95) of the current year or later."""
        def reached():
            clock = self.clock()
            return clock is not None and (clock["season"], clock["quarter"]) >= (season, quarter)
        self.wait_for(reached, timeout, f"clock {season}/{quarter}")

    def wait_for(self, condition, timeout, what):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            if condition():
                return
            time.sleep(0.02)
        raise TimeoutError(f"{what} was not reached")

    def clock(self):
        """(year, season, quarter of an hour, five-minute step) of the world clock 0x4DD300, or None."""
        game = self.u32(GAME_LOOP)
        if not game or not self.peek(game + GAME_RUNNING, 1)[0]:
            return None
        data = self.peek(self.u32(game + WORLD_CLOCK), 0x28)
        return {"year": struct.unpack_from("<H", data, 4)[0], "season": data[0x18], "quarter": data[0x19],
                "step": struct.unpack_from("<I", data, 0x10)[0], "period_ms": struct.unpack_from("<I", data, 0x14)[0],
                "running": struct.unpack_from("<I", data, 0x1C)[0]}

    def do_clock(self):
        self.note(event="clock", clock=self.clock())

    def do_wait_stable(self, seconds=0.5, timeout=30):
        """Waits until the picture has not changed for the given time."""
        end = time.monotonic() + timeout
        last, since = None, time.monotonic()
        while time.monotonic() < end:
            picture = self.grab().tobytes()
            if picture != last:
                last, since = picture, time.monotonic()
            elif time.monotonic() - since >= seconds:
                return
            time.sleep(0.05)
        self.note(event="not-stable", seconds=seconds)

    def do_wait_pixel(self, x, y, rgb, timeout=60, tolerance=8):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            if numpy.abs(self.grab()[y, x].astype(int) - rgb).max() <= tolerance:
                return
            time.sleep(0.05)
        raise TimeoutError(f"pixel {x},{y} never became {rgb}")

    def do_peek(self, name, address, size=4):
        address = int(address, 0) if isinstance(address, str) else address
        self.note(event="peek", name=name, address=hex(address), value=self.peek(address, size).hex())

    def usage(self):
        ticks = os.sysconf("SC_CLK_TCK")
        threads = {}
        for task in pathlib.Path(f"/proc/{self.pid}/task").iterdir():
            try:
                fields = (task / "stat").read_text().rsplit(")", 1)[1].split()
            except OSError:
                continue
            threads[int(task.name)] = (int(fields[11]) + int(fields[12])) / ticks
        status = pathlib.Path(f"/proc/{self.pid}/status").read_text()
        return threads, int(status.split("VmRSS:")[1].split()[0]) // 1024

    def do_measure(self, name, seconds):
        """CPU, memory, world clock and, with --trace +timestamp,+fps, presentation rate over the next seconds."""
        log = self.out / "wine.log"
        offset = log.stat().st_size if self.trace else 0
        first_clock, (first, _) = self.clock(), self.usage()
        start = time.monotonic()
        time.sleep(seconds)
        elapsed = time.monotonic() - start
        last_clock, (last, memory) = self.clock(), self.usage()
        used = {task: time_ - first.get(task, 0) for task, time_ in last.items()}
        result = {"seconds": round(elapsed, 2), "threads": len(last), "rss_mib": memory,
                  "cpu_percent": round(100 * sum(used.values()) / elapsed, 1),
                  "busiest_threads_percent": sorted((round(100 * t / elapsed, 1) for t in used.values()), reverse=True)[:4]}
        if first_clock and last_clock:
            steps = [((c["year"] * 4 + c["season"]) * 96 + c["quarter"]) * 3 + c["step"] % 3
                     for c in (first_clock, last_clock)]
            result["game_minutes"] = 5 * (steps[1] - steps[0])
            result["game_minutes_per_second"] = round(result["game_minutes"] / elapsed, 3)
        if self.trace and "fps" in self.trace:
            with open(log, "rb") as file:
                file.seek(offset)
                rates = [float(rate) for rate in re.findall(rb"ddraw_surface_update_frontbuffer .*approx ([0-9.]+)fps", file.read())]
            result["fps"] = [min(rates), round(sum(rates) / len(rates), 1), max(rates)] if rates else None
        self.note(event="measure", name=name, **result)

    def do_latency(self, name, x0, y0, x1, y1, repeat=10):
        """Time from moving the pointer from (x0,y0) to (x1,y1) until the picture around the target changes."""
        times = []
        for _ in range(repeat):
            self.move(x0, y0)
            time.sleep(0.5)
            before = self.region(x1, y1)
            start = time.monotonic()
            self.move(x1, y1)
            while time.monotonic() - start < 1:
                if self.region(x1, y1) != before:
                    times.append(round(1000 * (time.monotonic() - start), 1))
                    break
        self.note(event="latency", name=name, milliseconds=sorted(times), missed=repeat - len(times))

    def region(self, x, y):
        return self.root.get_image(max(0, x - 60), max(0, y - 16), 60, 16, X.ZPixmap, 0xFFFFFFFF).data

    def do_note(self, text):
        self.note(event="note", text=text)

    def do_save_copy(self, source, target):
        """Keeps a file the game wrote, relative to its folder, under .local/saves-reference."""
        folder = OUT.parent.parent / "saves-reference"
        folder.mkdir(exist_ok=True)
        shutil.copy2(GAME / source, folder / target)
        self.note(event="save", source=source, target=target, size=(folder / target).stat().st_size)

    def do_put_save(self, source, slot=0):
        """Offers a save from a folder below .local to the game as save\\games\\save_<slot>.piz; before the list is opened."""
        folder = GAME / "Save" / "Games"
        folder.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(OUT.parent.parent / source, folder / f"save_{slot:03d}.piz")
        self.note(event="put-save", source=source, slot=slot)

    def do_include(self, name):
        self.play(json.loads((HERE / "paths" / f"{name}.json").read_text())["steps"])

    def do_wait_exit(self, timeout=20):
        end = time.monotonic() + timeout
        while self.alive() and time.monotonic() < end:
            time.sleep(0.02)
        self.note(event="exit", alive=bool(self.alive()))

    def play(self, steps):
        for step in steps:
            getattr(self, "do_" + step[0])(*step[1:])


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("mode", choices=["play", "repl"])
    parser.add_argument("paths", nargs="*")
    parser.add_argument("--trace", help="WINEDEBUG channels; the log goes to <out>/wine.log")
    parser.add_argument("--out", type=pathlib.Path)
    parser.add_argument("--native", metavar="COMMAND",
                        help="drive this command instead of Wine (it must map the guest at 0x400000)")
    parser.add_argument("--seed", type=int, help="0..127: fixed random seed instead of the start time")
    options = parser.parse_args()
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(1))

    if options.mode == "repl":
        player = Player(options.out or OUT / "repl", options.trace, options.seed, options.native)
        player.start()
        for line in sys.stdin:
            line = line.strip()
            if line == "quit":
                break
            if line:
                try:
                    player.play([json.loads(line)])
                    print("ok", flush=True)
                except Exception as error:  # an interactive session goes on after a typing error
                    print("error", repr(error), flush=True)
        player.stop()
        return 0

    for name in options.paths:
        path = pathlib.Path(name)
        path = path if path.exists() else HERE / "paths" / f"{name}.json"
        script = json.loads(path.read_text())
        player = Player(options.out or OUT / path.stem, options.trace, options.seed, options.native)
        player.start()
        try:
            player.play(script["steps"])
        finally:
            if player.alive():
                player.do_shot("last")
            player.stop()
            (player.out / "run.json").write_text(json.dumps(player.log, indent=1))
    return 0


sys.exit(main())
