#!/usr/bin/env python3
"""How far the board differs from itself: what it makes of a sound when nothing that is heard as another sound has changed.

  itself.py <folder with the board's renders>   writes <name>.itself for each <name>.wav, and removes the renders it is made from

Three ways, each against <name>.wav:
  again   the same once more. A sound that differs here is unsteady: it draws lots (getNoise(), which the firmware seeds from a clock)
  later   the same notes half a beat (48 ticks, 11025 samples) later in the song, compared from there on
  window  with other lengths of render. deluq-bounce starts anew after each event of the song, with 64 frames a render; the board that is
          played ends its renders where the sound card's periods end, wherever the events are, and this is made to do so too (build_board.sh)
A line for each: the way, how many samples differ, and the peak and RMS of the difference in dB against the sound's. What the
plugin differs by is judged against the largest of the RMS figures (report.py). They are samples of what can happen, not the most.
"""
import glob
import math
import multiprocessing
import os
import sys

import compare
import sounds


def difference(one, other):
    """(samples that differ, peak in dB, RMS in dB), against `one`."""
    length = min(len(one), len(other))
    one, other = one[:length], other[:length]
    if one == other:
        return 0, -math.inf, -math.inf
    offs = [a - b for a, b in zip(one, other)]
    power = sum(sample * sample for sample in one)
    return (
        sum(off != 0 for off in offs),
        compare.decibels(max(map(abs, offs)) / max(map(abs, one))),
        compare.decibels(math.sqrt(sum(off * off for off in offs) / power)),
    )


def read(path):
    """The .itself file of a sound: {way: (samples, peak, rms)}."""
    with open(path, encoding="utf-8") as lines:
        return {way: (int(samples), float(peak), float(rms)) for way, samples, peak, rms in map(str.split, lines)}


def write(path):
    name = path[: -len(".wav")]
    one = compare.read_wav(path)
    with open(name + ".itself", "w", encoding="utf-8") as out:
        for way, late in (("again", 0), ("later", sounds.LATER_SAMPLES), ("window", 0)):
            if os.path.exists(f"{name}+{way}.wav"):
                other = compare.read_wav(f"{name}+{way}.wav")[2 * late :]
                out.write("{} {} {:.1f} {:.1f}\n".format(way, *difference(one, other)))


def main(arguments):
    if len(arguments) != 1:
        sys.exit(__doc__)
    renders = [path for path in sorted(glob.glob(os.path.join(arguments[0], "*.wav"))) if "+" not in os.path.basename(path)]
    with multiprocessing.Pool() as pool:
        pool.map(write, renders, chunksize=1)
    for path in glob.glob(os.path.join(arguments[0], "*+*")):
        os.remove(path)


if __name__ == "__main__":
    main(sys.argv[1:])
