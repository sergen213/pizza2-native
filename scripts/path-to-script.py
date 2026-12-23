#!/usr/bin/env python3
"""Converts a reference click path (scripts/reference/paths/*.json) to the script format of the native build."""
import json
import pathlib
import sys


def lines(path):
    for step in json.loads(path.read_text())["steps"]:
        op, args = step[0], step[1:]
        if op == "include":
            yield from lines(path.with_name(args[0] + ".json"))
        elif op == "wait":
            yield f"wait {round(args[0] * 1000)}"
        elif op == "shot":
            yield f"shot {args[0]}.png"
        elif op == "type":
            yield f"text {args[0]}"
        elif op == "save_copy":
            yield "copy " + args[0].replace("/", "\\") + " " + args[1]
        elif op in ("burst", "measure", "latency", "peek"):
            yield f"# {op} is specific to the reference driver"
        elif op == "drag":
            x0, y0, x1, y1, *button = args
            yield f"drag {x0} {y0} {x1} {y1} 400 {button[0] if button else 'left'}"
        else:
            yield " ".join([op, *map(str, args)])


if __name__ == "__main__":
    for source in sys.argv[1:]:
        print("\n".join(lines(pathlib.Path(source))))
    print("quit")
