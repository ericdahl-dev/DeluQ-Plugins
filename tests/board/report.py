#!/usr/bin/env python3
"""Compares all renders by the plugin (play_plugin.sh) with those by the board's build of DeluQ (play_board.sh) at two of its commits.

  report.py <plugin's folder> <origin's folder> <newer's folder> <expected.txt> [<file for the new figures>]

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
SIDES = ("origin", "newer")
ABOUT = """\
# What tests/board/report.py found, to compare later runs with. Two lines a sound: the plugin against DeluQ's own build for the board at
#   origin {origin}, where the plugin's engine/hosted came from
#   newer  {newer}
# sound, side, verdict, samples that differ, of them not by the cut bit, the first of those (frame), peak and RMS of the difference in dB
# against the sound's, the larger RMS of the board's difference from itself (itself.py), and the start of the SHA-256 of the board's samples.
# compare.py says what the cut bit is. "as-itself": different, by no more than the board differs from itself.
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
            if os.path.exists(os.path.join(folder, name + ".unsteady")):
                result.hint = "the board plays it otherwise each time; " + result.hint
            result.itself = itself.read(os.path.join(folder, name + ".itself"))
            lines.append((result, hashlib.sha256(board[: 2 * FRAMES].tobytes()).hexdigest()[:10]))
        except (compare.Broken, OSError) as error:
            lines.append((str(error), ""))
    return name, lines


def verdict(result):
    if isinstance(result, str):
        return "broken"
    if result.others:
        return "as-itself" if result.rms <= own(result) else "differs"
    return "cut-bit" if result.cut else "same"


def own(result):
    """The RMS of the board's difference from itself, in dB against the sound's."""
    return max((rms for _, _, rms in result.itself.values()), default=-math.inf)


def line(name, side, result, digest):
    """Of expected.txt."""
    words = [name, side, verdict(result)]
    if not isinstance(result, str):
        words += [str(result.differing), str(result.others), str(result.first_other), f"{result.peak:.1f}", f"{result.rms:.1f}", f"{own(result):.1f}", digest]
    return " ".join(words)


def cell(result):
    if isinstance(result, str):
        return f"**broken**: {result} | | | | |"
    itself_by = f"{own(result):.1f}" if own(result) > -math.inf else "same"
    if not result.differing:
        return f"same | | | | | {itself_by}"
    if not result.others:
        return f"cut bit | {result.differing / result.samples:.0%} | | {result.peak:.1f} | {result.rms:.1f} | {itself_by}"
    return (
        f"{'as the board from itself' if verdict(result) == 'as-itself' else '**differs**'} ({result.hint}) | {result.differing / result.samples:.0%} | {compare.at(result.first_other)} "
        f"| {result.peak:.1f} | {result.rms:.1f} | {itself_by}"
    )


def loudness(results):
    """How much a sound differs, for the order of the table: broken, then other differences by RMS, then the cut bit, then none."""
    order = []
    for result, _ in results:
        kind = ("same", "cut-bit", "as-itself", "differs", "broken").index(verdict(result))
        order.append((kind, result.rms if kind in (1, 2, 3) else 0))
    return max(order)


def table(title, results):
    print(f"### {title}\n")
    for index, side in enumerate(SIDES):
        kinds = [verdict(lines[index][0]) for lines in results.values()]
        broken = kinds.count("broken")
        print(
            f"- {side}: **{kinds.count('same')} the same, {kinds.count('cut-bit')} the same but for the cut bit, "
            f"{kinds.count('as-itself')} different by no more than the board from itself, {kinds.count('differs')} different**{f', {broken} BROKEN' if broken else ''}"
        )
    head = " | ".join(f"{side} | samples | first other (frame, s) | peak, dB | RMS, dB | the board from itself, RMS, dB" for side in SIDES)
    print(f"\n| Sound | {head} |\n|---|{'---|' * 6 * len(SIDES)}")
    for name, lines in sorted(results.items(), key=lambda item: loudness(item[1]), reverse=True):
        print(f"| {name} | {' | '.join(cell(result) for result, _ in lines)} |")
    print()


def main(arguments):
    if len(arguments) not in (4, 5):
        sys.exit(__doc__)
    plugin_folder, *board_folders = arguments[:3]
    expected = arguments[3]
    everything = sounds.all_sounds()
    jobs = [(sound.name, plugin_folder, board_folders) for sound in everything]
    if len(jobs) < 4:
        results = dict(map(judge, jobs))
    else:
        with multiprocessing.Pool() as pool:
            results = dict(pool.map(judge, jobs, chunksize=1))
    found = [line(name, side, *one) for name, lines in results.items() for side, one in zip(SIDES, lines)]
    if len(arguments) == 5:
        commits = {side: os.environ.get(side.upper(), "?") for side in SIDES}
        with open(arguments[4], "w", encoding="utf-8") as out:
            out.write(ABOUT.format(**commits) + "\n".join(found) + "\n")
    try:
        known = [text for text in read_log(expected).splitlines() if text and not text.startswith("#")]
    except OSError:
        known = []
    changed = sorted(set(known) ^ set(found))
    broken = any(verdict(result) == "broken" for lines in results.values() for result, _ in lines)
    print(f"{'**Broken renders, see below**' if broken else '**Not as in expected.txt**' if changed else 'All as in expected.txt'}\n")
    if changed:
        print("```")
        for text in changed[:60]:
            print(("now  " if text in found else "was  ") + text)
        print("```\n")
    groups = {}
    for sound in everything:
        groups.setdefault(sound.title, {})[sound.name] = results[sound.name]
    for title, some in groups.items():
        table(title, some)
    return compare.BROKEN if broken else 1 if changed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
