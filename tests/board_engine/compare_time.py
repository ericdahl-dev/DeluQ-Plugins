#!/usr/bin/env python3
"""Runs two builds of engine_time in turns on this machine and prints a table in Markdown. Times on a PC, not on the board.

  compare_time.py <engine_time of firmware 1.3> <engine_time of the board's engine> [<runs>]
"""
import collections
import statistics
import subprocess
import sys


def main(arguments):
    if len(arguments) not in (2, 3):
        sys.exit(__doc__)
    programs, runs = arguments[:2], int((arguments[2:] or ["11"])[0])
    times = collections.defaultdict(list)
    for run in range(runs):
        for which in (0, 1) if run % 2 else (1, 0):  # each goes first as often as the other
            for line in subprocess.run([programs[which]], check=True, capture_output=True, text=True).stdout.splitlines():
                name, *values = line.split()
                times[name, which].append([float(value) for value in values])
    print(f"Microseconds for a block of 64 frames (which lasts 1451), {runs} runs of each in turns, 29000 blocks a run\n")
    print("| Preset | Firmware 1.3: median block (least to most of the runs) | The board's engine | Board's / 1.3 | 999 of 1000 blocks within | The longest of all |")
    print("|---|---|---|---|---|---|")
    for name in sorted({name for name, _ in times}):
        both = times[name, 0], times[name, 1]
        medians = [[run[0] for run in some] for some in both]
        shown = [f"{statistics.median(some):.2f} ({min(some):.2f} to {max(some):.2f})" for some in medians]
        within = [f"{statistics.median(run[2] for run in some):.1f}" for some in both]
        longest = [f"{max(run[3] for run in some):.0f}" for some in both]
        ratio = statistics.median(medians[1]) / statistics.median(medians[0])
        print(f"| {name} | {' | '.join(shown)} | {ratio:.2f} | {' / '.join(within)} | {' / '.join(longest)} |")


if __name__ == "__main__":
    main(sys.argv[1:])
