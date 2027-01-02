#!/usr/bin/env python3
"""Holds the board's engine to one set of variables for each plugin (engine/board/stand_ins/per_plugin.h): what is left that all plugins in a
host share has to be in known_globals.txt, with why it may be.

  globals.py <library or object>...

Goes by the section a variable is in, which scripts/audit-globals.sh doesn't, so that an `inline static` variable counts and a constant
doesn't. Exit 1 if there is one more than known, or one known that is no more.
"""
import os
import re
import subprocess
import sys

KNOWN = os.path.join(os.path.dirname(os.path.abspath(__file__)), "known_globals.txt")
# Where a set's things are in it, written before main() and read after it; and the compiler's own pointers to what an exception needs
PLACE = re.compile(r"(guard variable for )?per_plugin::Place<.*>::offset$|DW\.ref\.")


def changing(lines):
    """The variables among `objdump --syms -C`'s lines that can be written, but for a thread's own."""
    names = set()
    for line in lines:
        before, tab, after = line.partition("\t")
        fields = before.split()
        if not tab or not any(field.endswith("O") for field in fields[1:-1]):  # an object, and no function or section
            continue
        section = fields[-1]
        if re.match(r"\.(data|bss)|\*COM\*", section) and not section.startswith(".data.rel.ro"):
            name = re.sub(r"^(\.hidden|\.protected) ", "", after.split(None, 1)[1].strip())
            if not PLACE.match(name):
                names.add(name)
    return names


def changing_on_mac(lines):
    """The same among `nm -m`'s lines on a Mac, after c++filt."""
    names = set()
    for line in lines:
        match = re.match(r"[0-9a-f]+ \((?:__DATA,__(?:data|bss|common)|common)\) .*?external (?:\[[^]]*\] )*(.*)", line)
        name = match and re.sub(r"^_(?!_)", "", match.group(1))
        if name and not PLACE.match(name) and not re.match(r"[lL]_|ltmp\d+$", name):
            names.add(name)
    return names


def known(text):
    return {line.split("  ")[0] for line in text.splitlines() if line and not line.startswith("#")}


def main(arguments):
    if not arguments:
        sys.exit(__doc__)
    found = set()
    for path in arguments:
        if sys.platform == "darwin":
            listed = subprocess.run(["nm", "-m", path], check=True, capture_output=True).stdout
            listed = subprocess.run(["c++filt"], input=listed, check=True, capture_output=True).stdout.decode().splitlines()
            here, any_symbol = changing_on_mac(listed), any("external" in line for line in listed)
        else:
            listed = subprocess.run(["objdump", "--syms", "-C", path], check=True, capture_output=True, text=True).stdout.splitlines()
            here, any_symbol = changing(listed), any("\t" in line for line in listed)
        if not any_symbol:
            sys.exit(f"{path}: no symbols")
        found |= here
    with open(KNOWN, encoding="utf-8") as file:
        expected = known(file.read())
    for name in sorted(found - expected):
        print(f"shared by all plugins, and not known: {name}")
    for name in sorted(expected - found):
        print(f"known, and not there: {name}")
    print(f"{len(found)} variables that all plugins share")
    return 1 if found != expected else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
