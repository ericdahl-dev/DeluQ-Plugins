#!/usr/bin/env python3
"""Holds the build with the board's own engine (plugins/deluq/board) to the board's samples: all 24 bits of each, and no difference is known.

  same.py <plugin's folder> <board's folder> <folder with the sounds> [<more sounds' folder>]

Every sound of the first folder (<name>.preset) has to be the same; exit 1 if one isn't. Those of the second are only reported: what is
around a synth and the other synths, for how far the build is. Prints a table in Markdown.
"""
import glob
import multiprocessing
import os
import re
import sys

import compare
import itself
import report


def judge(job):
    name, plugin_folder, board_folder = job
    try:
        latency = int(re.search(r"latency (\d+) samples", report.read_log(os.path.join(plugin_folder, name + ".log"))).group(1))
        plugin = compare.read_raw(os.path.join(plugin_folder, name + ".raw"))
        board = compare.read_wav(os.path.join(board_folder, name + ".wav"))
        result = compare.judge(plugin, board, latency, report.FRAMES)
        result.itself = itself.read(os.path.join(board_folder, name + ".itself"))
        return name, result
    except (compare.Broken, OSError, AttributeError) as error:
        return name, str(error)


def main(arguments):
    if len(arguments) not in (3, 4):
        sys.exit(__doc__)
    plugin_folder, board_folder, *folders = arguments
    status = 0
    for folder, title in zip(folders, ("Has to be the same", "For information")):
        names = sorted(os.path.basename(path)[: -len(".preset")] for path in glob.glob(os.path.join(folder, "*.preset")))
        if not names:
            sys.exit(f"{folder}: no sounds")
        with multiprocessing.Pool() as pool:
            results = pool.map(judge, [(name, plugin_folder, board_folder) for name in names], chunksize=1)
        same = [name for name, result in results if not isinstance(result, str) and not result.differing]
        print(f"### {title}: {len(same)} of {len(names)} are the board's samples, to the last of 24 bits\n\n{compare.HEADER}")
        for name, result in results:
            if isinstance(result, str):
                print(f"| {name} | **broken**: {result} | | | | | | | |")
            elif name not in same or folder == folders[0]:
                steady = "" if not result.itself["again"][0] else " (the board plays it otherwise each time)"
                print(compare.row(name + steady, result))
        print()
        if folder == folders[0] and len(same) < len(names):
            status = 1
    return status


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
