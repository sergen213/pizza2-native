#!/usr/bin/env python3
"""Lists the addresses of the original program that the bridge still uses, and whether a native function stands behind each.

    remaining-calls.py [--functions INDEX] [--ledger FILE] [--branch NAME=DIRECTORY]... [--output FILE.md] [--missing]
    remaining-calls.py --program fastfood2.exe

--functions  Ghidra's list of functions: tells functions from places inside of one (return addresses, patches)
--ledger     states of all functions: finds native ones without an entry in a table
--branch     another checkout whose native functions count as "native on a branch"
--missing    print only the functions that are native nowhere, one line each
--program    look for values instead: what native code reads from the program although src/port/without_program.cpp has no first value for it

An address counts as native when a table of replacements in src/port names it: an address, a name in quotes, the first bytes.
"""
import argparse, collections, json, pathlib, re

ROOT = pathlib.Path(__file__).resolve().parent.parent
PARTS = ("src/port", "src/game", "src/mirror", "src/app")
CODE = range(0x401000, 0x55C000)
LIBRARY = 0x54CB80                      # from here on: the C and C++ library
WINDOW = re.compile(r"\{Window::(\w+), 0x([0-9a-f]{6}), 0x([0-9a-f]{6})\}")      # port/windows.cpp: what builds a window and what handles its events
EVENTS = re.compile(r"\bevents<[\w:]+>\(Window::(\w+),")
HEX = re.compile(r"\b0x([0-9a-fA-F]{6})u?\b")
NAMED = re.compile(r"\b(k[A-Z]\w*)\s*=\s*0x([0-9a-fA-F]{6})\b")
DEFINES = re.compile(r'\s*,\s*"([^"]*)"\s*,\s*(?:\{0x|k[A-Z]|\w+\{0x)')
FUNCTION = re.compile(r"^(?:    )?(?:static |constexpr |template <.*?> )*[\w:<>*&, ]+?[ *&](\w+)\([^;]*(?:\{|$)")


def code_of(path):
    """The text without comments, with every line kept at its place."""
    text = path.read_text(errors="replace")
    keep = lambda m: m.group(0) if m.group(0)[0] in "\"'" else re.sub(r"[^\n]", " ", m.group(0))
    return re.sub(r'"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])\'|//[^\n]*|/\*.*?\*/', keep, text, flags=re.S)


def scan(root):
    """-> {address: name of the native function}, {address: [(file, line, the function around it)]}"""
    native, uses = {}, collections.defaultdict(list)
    files = [p for part in PARTS for p in sorted((root / part).glob("*")) if p.suffix in (".cpp", ".h")]
    texts = {p: code_of(p) for p in files}
    shared = {}
    for p, text in texts.items():
        if p.suffix == ".h":
            shared.update({m[1]: int(m[2], 16) for m in NAMED.finditer(text)})
    windows = {m[1]: (int(m[2], 16), int(m[3], 16)) for text in texts.values() for m in WINDOW.finditer(text)}
    native.update({builder: f"build window {name}" for name, (builder, _) in windows.items()})
    native.update({windows[m[1]][1]: f"events of window {m[1]}" for text in texts.values() for m in EVENTS.finditer(text)})
    for p, text in texts.items():
        names = {m[1]: int(m[2], 16) for m in NAMED.finditer(text)}
        starts = [m.start(2) - 2 for m in NAMED.finditer(text)]
        found = [(m.start(), m.end(), int(m[1], 16)) for m in HEX.finditer(text) if m.start() not in starts]
        for name, address in {**shared, **names}.items():
            if address in CODE:
                found += [(m.start(), m.end(), address) for m in re.finditer(r"\b" + name + r"\b(?!\s*=)", text)]
        builders = {m.start(2) - 2 for m in WINDOW.finditer(text)}
        lines = text.split("\n")
        for begin, end, address in sorted(found):
            if address not in CODE or begin in builders:
                continue
            definition = DEFINES.match(text, end)
            if definition and "hook(" not in text[max(0, begin - 6):begin] and "redirect_call(" not in text[max(0, begin - 16):begin]:
                native[address] = definition[1]
                continue
            line = text.count("\n", 0, begin)
            around = next((m[1] for i in range(line, max(-1, line - 60), -1) if (m := FUNCTION.match(lines[i])) and m[1] not in ("if", "for", "while", "switch", "return")), "")
            uses[address].append((str(p.relative_to(root)), line + 1, around))
    return native, uses


def unlisted_values(program):
    """Addresses with a value in the program's file, and pointers to phrases, which only the original's own code needs."""
    file, listed, found = program.read_bytes(), set(), []
    for m in re.finditer(r"\{0x([0-9a-f]{6}), ", code_of(ROOT / "src/port/without_program.cpp")):
        listed.add(int(m[1], 16))
    for p in (p for part in PARTS for p in sorted((ROOT / part).glob("*")) if p.name not in ("without_program.cpp", "texts.cpp") and p.suffix in (".cpp", ".h")):
        for number, line in enumerate(code_of(p).split("\n"), 1):
            for address in (int(m[1], 16) for m in HEX.finditer(line)):
                is_value = 0x55C000 <= address < 0x578000 and any(file[address - 0x400000:address - 0x400000 + 4]) and address not in listed
                if is_value or 0x580AD4 <= address < 0x584168:
                    found.append(f"{address:#x} {p.relative_to(ROOT)}:{number}")
    return found


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--functions", type=pathlib.Path)
    a.add_argument("--ledger", type=pathlib.Path)
    a.add_argument("--branch", action="append", default=[])
    a.add_argument("--output", type=pathlib.Path)
    a.add_argument("--missing", action="store_true")
    a.add_argument("--program", type=pathlib.Path)
    o = a.parse_args()
    if o.program:
        found = unlisted_values(o.program)
        raise SystemExit("\n".join(found) if found else 0)
    ledger = {int(k, 16): v for k, v in json.loads(o.ledger.read_text()).items()} if o.ledger else {}
    native, uses = scan(ROOT)
    branches = {}
    for b in o.branch:
        name, directory = b.split("=", 1)
        for address, what in scan(pathlib.Path(directory))[0].items():
            branches.setdefault(address, []).append((name, what))
    known = {}
    if o.functions:
        for line in o.functions.read_text().splitlines():
            f = line.split()
            known[int(f[0], 16)] = next((int(x[5:]) for x in f if x.startswith("size=")), 0)
    groups = collections.OrderedDict((k, []) for k in ("native here", "native here without an entry in a table", "native on a branch", "not native", "library of the original", "place inside of a function"))
    for address in sorted(uses):
        if address in native:
            groups["native here"].append((address, native[address]))
        elif address in branches:
            groups["native on a branch"].append((address, ", ".join(f"{b}: {what}" for b, what in branches[address])))
        elif address in ledger:
            groups["native here without an entry in a table"].append((address, ledger[address]))
        elif known and address not in known:
            groups["place inside of a function"].append((address, ""))
        elif address >= LIBRARY:
            groups["library of the original"].append((address, f"{known.get(address, 0)} bytes"))
        else:
            groups["not native"].append((address, f"{known.get(address, 0)} bytes"))
    where = lambda address: ", ".join(dict.fromkeys(f"{pathlib.Path(f).parent.name}/{pathlib.Path(f).name}:{line}" + (f" {around}" if around else "") for f, line, around in uses[address]))
    if o.missing:
        for address, what in groups["not native"]:
            print(f"{address:#x} {what} {where(address)}")
        return
    out = ["# Addresses of the original that native code still uses", "", "Made by `scripts/remaining-calls.py`. A use is a call, a hook, a patch or a number that is handed on.", "",
           "| Group | Addresses |", "|---|---|"] + [f"| {g} | {len(rows)} |" for g, rows in groups.items()]
    for g, rows in groups.items():
        out += ["", f"## {g[0].upper()}{g[1:]}", "", "| Address | What | Used by |", "|---|---|---|"] + [f"| {address:#x} | {what} | {where(address)} |" for address, what in rows]
    text = "\n".join(out) + "\n"
    if o.output:
        o.output.write_text(text)
        print("\n".join(out[4:6 + len(groups)]))
    else:
        print(text)


if __name__ == "__main__":
    main()
