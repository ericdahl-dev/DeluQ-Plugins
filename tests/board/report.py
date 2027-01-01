#!/usr/bin/env python3
"""Compares all renders by the plugin (play_plugin.sh) with those by the board's build of DeluQ (play_board.sh) at the commit that
engine/hosted came from. SIDES may name more commits, each with a folder of its own, when DeluQ's synths have moved on.

  report.py <plugin's folder> <origin's folder> <expected.txt> [<file for the new figures>]

Prints a table in Markdown. What differs is no fault by itself: the figures of every sound are kept in expected.txt, and the exit status is
1 if a sound has others now, so that a change is seen. It is 3 if a render is silent, too short or missing, or if
faults put into the plugin's renders on purpose aren't seen (compare.py).
"""
import contextlib
import hashlib
import io
import math
import multiprocessing
import os
import re
import sys

import compare
import itself
import sounds

FRAMES = 220500  # two bars at 120 BPM and a second
SIDES = ("origin",)
KINDS = {
    "same": "the same",
    "cut-bit": "the same but for the cut bit",
    "as-itself": "different by no more than the board from itself",
    "unsteady": "unsteady",
    "differs": "different",
    "broken": "BROKEN",
}
ABOUT = """\
# What tests/board/report.py found, to compare later runs with. A line for each sound: the plugin against DeluQ's own build for the board at
#   origin {origin}, where the plugin's engine/hosted came from
# sound, side, verdict, samples that differ, of them not by the cut bit, the first of those (frame), peak and RMS of the difference in dB
# against the sound's, the largest RMS of the board's difference from itself (itself.py), and the start of the SHA-256 of the board's samples.
# compare.py says what the cut bit is. "as-itself": different, by no more than the board differs from itself. "unsteady": the board plays it
# otherwise each time, so there is nothing to hold its samples to. After a # are the RMS levels of the plugin's and the board's, in dBFS,
# and the RMS of their difference and of the board's from itself as above: for the reader, not compared.
"""


def read_log(path):
    with open(path, encoding="utf-8", errors="replace") as file:
        return file.read()


def judge(job):
    """One sound: a Result, a text if its render is broken, and for the board the hash."""
    name, plugin_folder, board_folders = job
    lines = []
    try:
        latency = int(re.search(r"latency (\d+) samples", read_log(os.path.join(plugin_folder, name + ".log"))).group(1))
        plugin = compare.read_raw(os.path.join(plugin_folder, name + ".raw"))
        quiet = io.StringIO()
        with contextlib.redirect_stdout(quiet):
            if compare.faults(plugin, latency, FRAMES) != compare.SAME:
                raise compare.Broken("a fault put in on purpose isn't seen: " + quiet.getvalue())
    except (compare.Broken, OSError, AttributeError) as error:
        return name, [(f"the plugin's: {error}", "")] * len(board_folders)
    for folder in board_folders:
        try:
            board = compare.read_wav(os.path.join(folder, name + ".wav"))
            result = compare.judge(plugin, board, latency, FRAMES)
            result.itself = itself.read(os.path.join(folder, name + ".itself"))
            result.levels = [level(words) for words in (plugin[2 * latency : 2 * (latency + FRAMES)], board[: 2 * FRAMES])]
            lines.append((result, hashlib.sha256(board[: 2 * FRAMES].tobytes()).hexdigest()[:10]))
        except (compare.Broken, OSError) as error:
            lines.append((str(error), ""))
    return name, lines


def level(words):
    """RMS in dBFS."""
    return compare.decibels(math.sqrt(sum(word * word for word in words) / len(words)) / 2**31)


def verdict(result):
    if isinstance(result, str):
        return "broken"
    if result.itself["again"][0]:
        return "unsteady"
    if result.others:
        return "as-itself" if result.rms <= own(result) else "differs"
    return "cut-bit" if result.cut else "same"


def own(result):
    """The RMS of the board's difference from itself, in dB against the sound's."""
    return max((rms for _, _, rms in result.itself.values()), default=-math.inf)


def line(name, side, result, digest):
    """Of expected.txt."""
    words = [name, side, verdict(result)]
    if words[-1] == "unsteady":
        words += ["#", *(f"{one:.1f}" for one in (*result.levels, result.rms, own(result)))]
    elif not isinstance(result, str):
        words += [str(result.differing), str(result.others), str(result.first_other), f"{result.peak:.1f}", f"{result.rms:.1f}", f"{own(result):.1f}", digest]
    return " ".join(words)


def cell(result):
    if isinstance(result, str):
        return f"**broken**: {result} | | | |"
    spread = ", ".join(f"{way} {rms:.1f}" for way, (_, _, rms) in result.itself.items() if rms > -math.inf) or "none"
    kind = verdict(result)
    if kind == "same":
        return f"same | | | | {spread}"
    if kind == "cut-bit":
        return f"cut bit | | {result.peak:.1f} | {result.rms:.1f} | {spread}"
    words = {
        "as-itself": f"within the board's own ({result.hint})",
        "unsteady": "unsteady, {} the board's own, level {:.1f} against {:.1f} dBFS".format(
            "within" if result.rms <= own(result) else "**beyond**", *result.levels
        ),
        "differs": f"**differs** ({result.hint})",
    }
    return f"{words[kind]} | {compare.at(result.first_other) if result.others else ''} | {result.peak:.1f} | {result.rms:.1f} | {spread}"


def loudness(results):
    """How much a sound differs, for the order of the table: broken, then other differences by RMS, then the cut bit, then none."""
    order = []
    for result, _ in results:
        kind = list(KINDS).index(verdict(result))
        order.append((kind, 0 if isinstance(result, str) else result.rms))
    return max(order)


def table(title, results):
    print(f"### {title}\n")
    for index, side in enumerate(SIDES):
        kinds = [verdict(lines[index][0]) for lines in results.values()]
        print(f"- {side}: **{', '.join(f'{kinds.count(kind)} {words}' for kind, words in KINDS.items() if kind in kinds)}**")
    head = " | ".join(f"{side} | first other (frame, s) | peak, dB | RMS, dB | the board from itself, RMS, dB" for side in SIDES)
    print(f"\n| Sound | {head} |\n|---|{'---|' * 5 * len(SIDES)}")
    for name, lines in sorted(results.items(), key=lambda item: loudness(item[1]), reverse=True):
        print(f"| {name} | {' | '.join(cell(result) for result, _ in lines)} |")
    print()


def main(arguments):
    if len(arguments) - len(SIDES) not in (2, 3):
        sys.exit(__doc__)
    plugin_folder, *board_folders, expected = arguments[: len(SIDES) + 2]
    new_figures = arguments[len(SIDES) + 2 :]
    everything = sounds.all_sounds()
    jobs = [(sound.name, plugin_folder, board_folders) for sound in everything]
    if len(jobs) < 4:
        results = dict(map(judge, jobs))
    else:
        with multiprocessing.Pool() as pool:
            results = dict(pool.map(judge, jobs, chunksize=1))
    found = [line(name, side, *one) for name, lines in results.items() for side, one in zip(SIDES, lines)]
    if new_figures:
        commits = {side: os.environ.get(side.upper(), "?") for side in SIDES}
        with open(new_figures[0], "w", encoding="utf-8") as out:
            out.write(ABOUT.format(**commits) + "\n".join(found) + "\n")
    try:
        known = [text for text in read_log(expected).splitlines() if text and not text.startswith("#")]
    except OSError:
        known = []
    was, now = ({text.split(" #")[0] for text in some} for some in (known, found))
    changed = sorted(was ^ now)
    broken = any(verdict(result) == "broken" for lines in results.values() for result, _ in lines)
    print(f"{'**Broken renders, see below**' if broken else '**Not as in expected.txt**' if changed else 'All as in expected.txt'}\n")
    if changed:
        print("```")
        for text in changed[:60]:
            print(("now  " if text in now else "was  ") + text)
        print("```\n")
    groups = {}
    for sound in everything:
        groups.setdefault(sound.title, {})[sound.name] = results[sound.name]
    for title, some in groups.items():
        table(title, some)
    return compare.BROKEN if broken else 1 if changed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
