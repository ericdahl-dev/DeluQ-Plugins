#!/usr/bin/env python3
"""What the board's reader and writer of a preset know and the plugin's reader doesn't, so that the plugin ignores it without a word.

  ignored.py <checkout of DeluQ> <ignored.txt> [<file for the new list>]

It reads the C++ of both: each strcmp() with a tag's name, with the tags it is inside of, and the words that a setting's value can be.
Exit status 1 if the list isn't the one in ignored.txt. A setting that both read and only one acts on is not found like this; the
comparison of the sounds (report.py) is for those.
"""
import os
import re
import sys
import xml.etree.ElementTree as ElementTree

import sounds

ENGINE = os.path.join(sounds.HERE, "..", "..", "engine")
# The preset's reader and writer, and what they call: under deluge/src/deluge in DeluQ, engine/deluge here
READERS = (
    "processing/sound/sound.cpp",
    "model/mod_controllable/mod_controllable_audio.cpp",
    "modulation/arpeggiator.cpp",
    "modulation/patch/patch_cable_set.cpp",
)
# The functions that turn words into values, and where the board has them
WORDS = {
    "util/functions.cpp": (
        "stringToOscType", "stringToLFOType", "stringToSynthMode", "stringToPolyphonyMode", "stringToFXType", "stringToArpMode",
        "stringToArpNoteMode", "stringToArpOctaveMode", "stringToArpMpeModSource", "sourceToString",
    ),
    "modulation/envelope.cpp": ("stringToEnvelopeMode", "stringToEnvelopeFollow"),
    "modulation/params/param.cpp": ("paramNameForFile",),
}  # fmt: skip
FILTERS = "model/mod_controllable/filters/filter_config.cpp"
HOSTED = ("hosted_slot.cpp", "hosted_slot.h")
ABOUT = """\
# What DeluQ's reader and writer of a preset know and the plugin's reader doesn't: the plugin ignores it without a word.
# Found by tests/board/ignored.py in DeluQ {commit}.
#   tag    a tag or attribute that only the board reads: the function, and the tags it is inside of
#   value  a word for a setting that only the board knows
#   write  a tag or attribute that the board writes and the plugin reads nowhere
"""


def read(path):
    """A C++ file without its comments."""
    try:
        text = sounds.read(path)
    except FileNotFoundError:
        return ""
    return re.sub(r'("(?:\\.|[^"\\\n])*")|//[^\n]*|/\*.*?\*/', lambda found: found.group(1) or " ", text, flags=re.S)


def functions(text):
    """(name, body) of each function that begins at the start of a line or in a namespace, with everything it holds."""
    for found in re.finditer(r"^[A-Za-z_][^;{}()\n]*?\b([\w:]+)\([^;{}]*\)[^;{}()]*\{", text, re.M):
        depth, at = 1, found.end()
        for token in re.finditer(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])+\'|[{}]', text[at:]):
            depth += {"{": 1, "}": -1}.get(token.group(), 0)
            if depth == 0:
                yield found.group(1), text[at : at + token.start()]
                break


def tags(text):
    """Each tag's name that is read, as function/outer tag/.../name."""
    found = set()
    for function, body in functions(text):
        inside = []  # (names, depth of the block that is for them)
        waiting, depth, round_ones = [], 0, 0
        tokens = re.finditer(
            r'strn?cmp\(tagName, "(?P<name>\w+)"|(?P<index>\w+)Index\w*\((?=tagName\))|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])+\'|(?P<mark>[{}();])', body
        )
        for token in tokens:
            if name := token["name"] or (token["index"] and f"<{token['index']}>"):
                waiting.append(name)
                round_ones += 1
            elif token["mark"] in ("(", ")"):
                round_ones += 1 if token["mark"] == "(" else -1
            elif token["mark"] == "{":
                depth += 1
                if waiting:
                    outer = "/".join("|".join(names) for names, _ in inside)
                    found.update("/".join(filter(None, (function, outer, name))) for name in waiting)
                    inside.append((waiting, depth))
                    waiting = []
            elif token["mark"] == "}":
                if inside and inside[-1][1] == depth:
                    inside.pop()
                depth -= 1
            elif token["mark"] and not round_ones:  # not the one in "if (int32_t e = ...; e >= 0)"
                waiting = []
    for array in re.findall(r"std::array<char const\*[^;{]*?(k\w*Tags)\s*=\s*\{(.*?)\};", text, re.S):
        found.update(f"{array[0]}/{name}" for name in re.findall(r'"(\w+)"', array[1]))
    return found


def written(text):
    """Each name that is written."""
    return set(re.findall(r'\bwrite\w+\((?:writer, |currentSong, |song, )*"(\w+)"', text))


def words(text, names):
    found = set()
    for function, body in functions(text):
        name = function.split("::")[-1]
        if name in names:
            found.update(f"{name}/{word}" for word in re.findall(r'(?:strcmp\(\w+, |return |\? |: )"([^"]+)"', body))
    return found


def hosted_names(text):
    return set(re.findall(r'"(hosted[A-Z]\w*)"', text))


def compare(deluq):
    """The lines of the list."""
    board = os.path.join(deluq, "deluge", "src", "deluge")
    plugin = os.path.join(ENGINE, "deluge")
    of_board, of_plugin, writes = set(), set(), set()
    for path in READERS:
        ours, theirs = read(os.path.join(plugin, path)), read(os.path.join(board, path))
        of_board |= tags(theirs)
        of_plugin |= tags(ours)
        writes |= written(theirs)
    for path in HOSTED:
        of_board |= {f"hosted/{name}" for name in hosted_names(read(os.path.join(deluq, "deluge", "hosted", path)))}
        of_plugin |= {f"hosted/{name}" for name in hosted_names(read(os.path.join(ENGINE, "hosted", path)))}
    if len(of_board) < 200 or len(of_plugin) < 200:
        sys.exit(f"only {len(of_board)} and {len(of_plugin)} tags found: the readers look otherwise than this program knows")
    values_board, values_plugin = set(), set()
    for path, names in WORDS.items():
        values_board |= words(read(os.path.join(board, path)), names)
        values_plugin |= words(read(os.path.join(plugin, path)), names)
    for folder, values in ((board, values_board), (plugin, values_plugin)):
        text = read(os.path.join(folder, FILTERS))
        values |= {f"{kind}/{word}" for kind, word in re.findall(r'\{(Filter\w+)::\w+, "([^"]+)"\}', text)}
    flat = {path.split("/")[-1] for path in of_plugin}
    return (
        [f"tag {path}" for path in sorted(of_board - of_plugin)]
        + [f"value {path}" for path in sorted(values_board - values_plugin)]
        + [f"write {name}" for name in sorted(writes - flat)]
    )


def users(lines):
    """{line: names of DeluQ's presets with that name or value in them}."""
    used = {}
    for sound in sounds.presets():
        names, values = set(), set()  # a name also with the tag it is in: inner/outer
        for tag in ElementTree.fromstring(sound.preset.encode()).iter():
            inside = {*tag.attrib, *(child.tag for child in tag)}
            names |= inside | {f"{tag.tag}/{name}" for name in inside}
            values |= set(tag.attrib.values())
        for line in lines:
            kind, path = line.split(" ", 1)
            *function, name = path.split("/")
            outer = function[-1].split("|") if kind == "tag" and len(function) > 1 else []
            if name in values if kind == "value" else any(f"{one}/{name}" in names for one in outer) if outer else name in names:
                used.setdefault(line, []).append(sound.name)
    return used


def main(arguments):
    if len(arguments) not in (2, 3):
        sys.exit(__doc__)
    found = compare(arguments[0])
    if len(arguments) == 3:
        with open(arguments[2], "w", encoding="utf-8") as out:
            out.write(ABOUT.format(commit=os.environ.get("ORIGIN", "?")) + "\n".join(found) + "\n")
    known = [line for line in read_lines(arguments[1]) if not line.startswith("#")]
    used = users(found)
    print(f"### Settings that the plugin ignores without a word\n\n{len(found)}, in tests/board/ignored.txt. ", end="")
    print("None is in a preset that comes with DeluQ." if not used else "In presets that come with DeluQ:\n")
    for line, names in used.items():
        print(f"- `{line}`: {', '.join(names)}")
    for line in sorted(set(known) ^ set(found)):
        print(f"- **{'new' if line in found else 'gone'}**: `{line}`")
    print()
    return 0 if set(known) == set(found) else 1


def read_lines(path):
    try:
        return sounds.read(path).splitlines()
    except FileNotFoundError:
        return []


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
