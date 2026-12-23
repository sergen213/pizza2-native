"""Resumable queue of GPT Image 2 edits through the Codex CLI. One directory per job under .local/art/jobs."""
import hashlib
import json
import re
import shutil
import subprocess
import threading
import time
from concurrent.futures import ThreadPoolExecutor

import cv2

from .assets import ART

JOBS = ART / "jobs"
LIMITED = re.compile(r"rate.?limit|too many requests|\b429\b|usage limit|quota|overloaded|try again later", re.I)

HEAD = ("Use the built-in image generation tool exactly once (GPT Image 2){}. "
        "Do not inspect anything else, do not write scripts, do not post-process the result. ")
TAIL = ("\n\nSave the result as out.png in the current directory (copy the generated file unchanged). "
        "Reply with only the output path or the exact error.")


class Throttle:
    """Shared worker limit: halves on a rate-limit reply, recovers by one per five successes."""

    def __init__(self, workers):
        self.limit = self.top = workers
        self.active = self.good = 0
        self.until = 0.0
        self.cv = threading.Condition()

    def enter(self):
        with self.cv:
            while self.active >= self.limit or time.time() < self.until:
                self.cv.wait(timeout=max(1.0, self.until - time.time()))
            self.active += 1

    def leave(self, limited):
        with self.cv:
            self.active -= 1
            if limited:
                self.limit, self.good = max(1, self.limit // 2), 0
                self.until = time.time() + 120
            else:
                self.good += 1
                if self.good % 5 == 0:
                    self.limit = min(self.top, self.limit + 1)
            self.cv.notify_all()


def key(image, prompt):
    data = b"" if image is None else cv2.imencode(".png", image)[1].tobytes()
    return hashlib.sha1(data + prompt.encode()).hexdigest()[:12]


def run(name, image, prompt, throttle, attempts=3, timeout=420):
    """Edit one BGR image, or create one from the prompt alone when it is None; returns the output path or None. A finished job is never run again."""
    d = JOBS / f"{name}-{key(image, prompt)}"
    out = d / "out.png"
    if out.exists() and cv2.imread(str(out)) is not None:
        return out
    d.mkdir(parents=True, exist_ok=True)
    if image is not None:
        cv2.imwrite(str(d / "in.png"), image)
    attach = [] if image is None else ["-i", "in.png"]
    text = HEAD.format("" if image is None else ", editing the attached image") + prompt + TAIL
    (d / "prompt.txt").write_text(prompt)
    for n in range(attempts * 4):
        throttle.enter()
        limited, t = False, time.time()
        try:
            p = subprocess.run(["codex", "exec", "--skip-git-repo-check", "--ephemeral", "-s", "workspace-write",
                                "-c", "model_reasoning_effort=low", *attach, "-o", "last.txt", text],
                               cwd=d, stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=timeout)
            log = p.stdout + p.stderr
        except subprocess.TimeoutExpired as e:
            log = f"timeout after {timeout}s\n{e.stdout or ''}"
        ok = out.exists() and cv2.imread(str(out)) is not None
        last = (d / "last.txt").read_text() if (d / "last.txt").exists() else ""
        limited = not ok and bool(LIMITED.search(last + log[-3000:]))
        throttle.leave(limited)
        (d / "log.txt").write_text(log)
        (d / "run.json").write_text(json.dumps({"ok": ok, "try": n, "seconds": round(time.time() - t, 1), "limited": limited, "last": last[-400:]}))
        print(f"[{time.strftime('%H:%M:%S')}] {name}: {'ok' if ok else 'limited' if limited else 'failed ' + last[-160:]!r} {time.time() - t:.0f}s limit={throttle.limit}", flush=True)
        if ok:
            return out
        out.unlink(missing_ok=True)
        if not limited and n + 1 >= attempts:
            break
    return None


def run_all(jobs, workers=6):
    """jobs: iterable of (name, image, prompt); yields results in order."""
    throttle = Throttle(workers)
    with ThreadPoolExecutor(workers) as pool:
        yield from pool.map(lambda j: run(*j, throttle), jobs)


def forget(name):
    for d in JOBS.glob(name + "-*"):
        shutil.rmtree(d)
