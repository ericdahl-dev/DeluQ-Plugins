#!/usr/bin/env python3
"""DeluQ's shell and windows reach the engine only through plugins/deluq/DeluqEngine.h.

Follows every #include "..." from the files of plugins/deluq, as the compiler would, and fails if one ends in the engine, in the code
that drives it (plugins/deluq/firmware13 and plugins/deluq/board) or names one of their namespaces. The interface itself is held to the same.

The Deluge's synth screens (plugins/deluq/deluge_screens) aren't there yet: screens.txt lists each place where they still reach the
engine, and this fails if a place is added or has gone without the list. `check.py --write` writes the list anew.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SHELL = "plugins/deluq"
DRIVERS = (SHELL + "/firmware13/", SHELL + "/board/")
SCREENS = SHELL + "/deluge_screens"
INTERFACE = SHELL + "/DeluqEngine.h"
LIST = "tests/interface/screens.txt"
# As the targets have them (engine/CMakeLists.txt, common/CMakeLists.txt, plugins/deluq/CMakeLists.txt), the including file's folder first
FOLDERS = ["", SHELL, "common", "engine/host_shim", "engine/deluge", "engine"]
INCLUDE = re.compile(r'^\s*#\s*include\s*"([^"]+)"', re.M)
NAMES = re.compile(r"\b(?:deluge|hosted)::|\bParamManager\w*|\bnamespace\s+(?:deluge|hosted)\b")
MADE = {"DeluqFonts.h", "DeluqPresets.h"}  # by juce_add_binary_data
# What a screen asks of the thing that drives the engine
CALL = re.compile(r"\bprocessor_?\.([A-Za-z]\w*)\(")


def sources(root, folder, deep):
    found = (root / folder).glob("**/*" if deep else "*")
    return sorted(p for p in found if p.suffix in (".h", ".cpp", ".hpp", ".mm"))


def without_comments(text):
    text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group().count("\n"), text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def resolve(root, name, by):
    for folder in [by.parent] + [root / f for f in FOLDERS]:
        if (folder / name).is_file():
            return (folder / name).resolve()
    return None


def is_engine(root, path):
    its = path.relative_to(root.resolve()).as_posix()
    return its.startswith("engine/") or its.startswith(DRIVERS)


def faults(root=ROOT):
    """Each way from a file of the shell into the engine, and each name of the engine's in one."""
    found = []
    if not (root / INTERFACE).is_file():
        found.append(f"{INTERFACE} isn't there")
    for start in sources(root, SHELL, False):
        way = {start.resolve(): [start.relative_to(root).as_posix()]}
        todo = [start.resolve()]
        while todo:
            at = todo.pop()
            for name in INCLUDE.findall(without_comments(at.read_text(errors="replace"))):
                to = resolve(root, name, at)
                if to is None:
                    if name not in MADE:
                        found.append(f"{' > '.join(way[at])}: where is {name}?")
                elif to not in way:
                    way[to] = way[at] + [to.relative_to(root.resolve()).as_posix()]
                    if is_engine(root, to):
                        found.append(" > ".join(way[to]))
                    else:
                        todo.append(to)
        for number, line in enumerate(without_comments(start.read_text()).splitlines(), 1):
            for name in NAMES.findall(line):
                found.append(f"{start.relative_to(root).as_posix()}:{number}: names {name}")
    return found


def places(root=ROOT):
    """Where the screens reach the engine: each header of it that one includes, and each thing one asks of its driver."""
    found = []
    for path in sources(root, SCREENS, True):
        its = path.relative_to(root / SCREENS).as_posix()
        text = without_comments(path.read_text())
        for name in INCLUDE.findall(text):
            to = resolve(root, name, path)
            # common/ stands between the host and the engine, and speaks the engine's types
            if to is not None and (is_engine(root, to) or to.relative_to(root.resolve()).parts[0] == "common"):
                found.append(f"{its} includes {name}")
        calls = CALL.findall(text)
        found += [f"{its} calls {name} x{calls.count(name)}" for name in sorted(set(calls))]
    return found


def main():
    now = places()
    if "--write" in sys.argv:
        (ROOT / LIST).write_text("\n".join(now) + "\n")
        return 0
    wrong = faults()
    for line in wrong:
        print(line)
    print(f"{len(wrong)} ways from the shell into the engine past {INTERFACE}")
    known = (ROOT / LIST).read_text().splitlines() if (ROOT / LIST).is_file() else []
    for line in sorted(set(now) ^ set(known)):
        print(("new:  " if line in now else "gone: ") + line)
    calls = sum(int(line.rsplit("x", 1)[1]) for line in now if " calls " in line)
    print(f"The Deluge's screens: {sum(' includes ' in line for line in now)} includes and {calls} calls into the engine")
    return 1 if wrong or now != known else 0


if __name__ == "__main__":
    sys.exit(main())
