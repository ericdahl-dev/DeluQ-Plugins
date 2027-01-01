#!/usr/bin/env python3
"""Compares a render by the plugin with one by the board's build of DeluQ, sample by sample.

  compare.py <plugin.raw> <board.wav> --latency <samples> --frames <count> [--name <what>]
  compare.py <plugin.raw> --latency <samples> --frames <count> --faults
      puts faults into that render on purpose and fails if one of them isn't seen

Exit status: 0 the same, 1 the same but for the bit named below, 2 they differ, 3 a render is broken (silent, too short, or not in
the form expected).

Nothing is scaled or moved to fit. These are the two differences between the files that the code accounts for:
- Time: the plugin's sound comes later by the latency that it reports (--latency, from trial_host).
- Words: deluq-bounce writes 24 bits and cuts off the rest (track_wav.cpp, in24Bits()), and trial_host writes 32. Nothing is lost by
  that here: both engines end a sound with its volume, which leaves at least 4 bits at 0, and times 16 that is 8. The plugin gives
  a host floats, which hold 24 bits. So no rounding is done: a board's sample is its 24 bits with 8 zeros after them, and a
  plugin's sample with anything else in those 8 counts as a difference.
There is no gain between them: both are the track's sound times 16 (kDelugeSynthOutputScale in common/denormal_guard.h,
kGainDoublings in DeluQ's track_tap.cpp).

One more difference is known and counted apart. The last thing done to a sound is its volume. The engine in the plugin takes the top 32
bits of the product and moves them up by 5 (ModControllableAudio::processReverbSendAndVolume()); DeluQ's keeps one bit more and
moves them up by 4 (mixSound() in dsp/sound_output.h). Times 16, that bit is the last one of the 24. So where the board's sample is odd
the plugin's is one lower, and where it is even they are the same. Anything else is a difference.
"""
import argparse
import array
import math
import sys
import wave
from dataclasses import dataclass

SAME, LAST_BIT, DIFFERS, BROKEN = 0, 1, 2, 3
RATE = 44100
QUIETEST = 2**23 // 1000  # -60 dBFS: a render whose peak is under this is silent
FURTHEST = 128  # samples to look for a shift in, each way


class Broken(Exception):
    pass


def read_raw(path):
    """Interleaved 32-bit words."""
    words = array.array("i")
    with open(path, "rb") as file:
        data = file.read()
    words.frombytes(data[: len(data) // 8 * 8])
    return words


def read_wav(path):
    """Interleaved 24-bit words, both sides of them also where the file has one."""
    try:
        with wave.open(path, "rb") as file:
            form = (file.getframerate(), file.getsampwidth())
            channels = file.getnchannels()
            data = file.readframes(file.getnframes())
    except (wave.Error, EOFError) as error:
        raise Broken(f"{path}: {error}") from error
    if form != (RATE, 3) or channels not in (1, 2):
        raise Broken(f"{path}: {form[0]} Hz, {8 * form[1]} bits, {channels} channels")
    words = array.array("i", (int.from_bytes(data[i : i + 3], "little", signed=True) for i in range(0, len(data), 3)))
    return words if channels == 2 else array.array("i", (w for word in words for w in (word, word)))


def write_wav(path, words):
    with wave.open(path, "wb") as file:
        file.setnchannels(2)
        file.setsampwidth(3)
        file.setframerate(RATE)
        file.writeframes(b"".join(word.to_bytes(3, "little", signed=True) for word in words))


def decibels(ratio):
    return 20 * math.log10(ratio) if ratio > 0 else -math.inf


@dataclass
class Result:
    samples: int = 0
    differing: int = 0  # all of them
    cut: int = 0  # of them, those that are one lower by the bit that the plugin's engine cuts
    first: int = -1  # frame
    first_other: int = -1  # of those that the cut bit doesn't explain
    peak: float = -math.inf  # of the difference, against the board's peak, dB
    rms: float = -math.inf  # the same of their RMS
    sound_peak: float = -math.inf  # the board's, dBFS
    hint: str = ""

    @property
    def others(self):
        return self.differing - self.cut


def judge(plugin, board, latency, frames):
    plugin = plugin[2 * latency : 2 * (latency + frames)]
    board = board[: 2 * frames]
    for name, words, full in (("the plugin's", plugin, 2**31), ("the board's", board, 2**23)):
        if len(words) < 2 * frames:
            raise Broken(f"{name} render is too short: {len(words) // 2} of {frames} frames")
        if max(map(abs, words)) * 2**23 < QUIETEST * full:
            raise Broken(f"{name} render is silent")
    result = Result(samples=2 * frames)
    loudest = max(map(abs, board))
    power = sum(word * word for word in board)
    worst = total = 0
    for i, (word, other) in enumerate(zip(plugin, board)):
        off = word - 256 * other
        if off == 0:
            continue
        if result.differing == 0:
            result.first = i // 2
        result.differing += 1
        worst = max(worst, abs(off))
        total += off * off
        if off == -256 and other & 1:
            result.cut += 1
        elif result.first_other < 0:
            result.first_other = i // 2
    result.sound_peak = decibels(loudest / 2**23)
    if result.differing:
        result.peak = decibels(worst / loudest / 256)
        result.rms = decibels(math.sqrt(total / power) / 256)
    if result.others:
        result.hint = nearest(plugin, board, frames)
    return result


def nearest(plugin, board, frames):
    """The shift and the gain that would bring them closest, over the loudest stretch. It only helps to find the cause."""
    left, other = plugin[0::2], board[0::2]
    length = min(4096, frames - 2 * FURTHEST)
    if length < 256:
        return ""
    starts = range(FURTHEST, frames - FURTHEST - length + 1, length // 2)
    start = max(starts, key=lambda at: sum(word * word for word in other[at : at + length]))
    there = other[start : start + length]
    power = sum(word * word for word in there)
    best = None
    for shift in sorted(range(-FURTHEST, FURTHEST + 1), key=abs):
        here = left[start + shift : start + shift + length]
        own = sum(word * word for word in here)
        if own == 0 or power == 0:
            continue
        both = sum(x * y for x, y in zip(here, there))
        alike = both / math.sqrt(own) / math.sqrt(power)
        if best is None or alike > best[0] + 1e-12:
            best = (alike, shift, both / power / 256)
    if best is None or best[0] <= 0:
        return "no likeness found"
    alike, shift, gain = best
    place = "no shift" if shift == 0 else f"the plugin {abs(shift)} {'later' if shift > 0 else 'earlier'}"
    rest = decibels(math.sqrt(max(0.0, 1 - alike * alike)))
    return f"{place}, {decibels(gain):+.2f} dB; then {rest:.0f} dB remain"


HEADER = (
    "| Compared | Result | Samples that differ | First (frame, s) | Peak of difference | RMS of difference | By the cut bit | Otherwise "
    "| Sound's peak |\n|---|---|---|---|---|---|---|---|---|"
)


def at(frame):
    return f"{frame} ({frame / RATE:.4f})"


def row(name, result):
    verdict, first, peak, rms = "same", "", "", ""
    others = "0"
    if result.differing:
        verdict = "same but for the cut bit"
        first, peak, rms = at(result.first), f"{result.peak:.1f} dB", f"{result.rms:.1f} dB"
    if result.others:
        verdict = f"**differs** (nearest: {result.hint})"
        others = f"{result.others}, from {at(result.first_other)}"
    return (
        f"| {name} | {verdict} | {result.differing} of {result.samples} | {first} | {peak} | {rms} | {result.cut} | {others} "
        f"| {result.sound_peak:.1f} dBFS |"
    )


def faults(plugin, latency, frames):
    """The render against itself, as the board would have written it: the same. And with a fault in it: not."""
    board = array.array("i", (word >> 8 for word in plugin[2 * latency : 2 * (latency + frames)]))
    loudest = max(range(len(board)), key=lambda i: abs(board[i]))
    changed = array.array("i", board)
    changed[loudest] += 2 if changed[loudest] < 0 else -2
    last = max(i for i, word in enumerate(board) if word)
    small = array.array("i", board)
    small[last] += 1 if small[last] & 1 else -1  # not the cut bit, whichever way it goes
    cases = (
        ("no fault", board, False),
        ("the loudest sample changed by two steps of 24 bits", changed, True),
        ("the last sample that sounds changed by one step", small, True),
        ("the board's one sample later", array.array("i", [0, 0]) + board[:-2], True),
        ("the board's one sample earlier", board[2:] + array.array("i", [0, 0]), True),
    )
    status = SAME
    for name, words, wanted in cases:
        seen = judge(plugin, words, latency, frames).others > 0
        print(f"fault check, {name}: {'seen' if seen else 'not seen'}{'' if seen == wanted else ', WRONG'}")
        status = status if seen == wanted else BROKEN
    silence = array.array("i", bytes(4 * len(board)))
    for name, words in (("silence", silence), ("a render too short by a frame", board[:-2])):
        try:
            judge(plugin, words, latency, frames)
            print(f"fault check, {name}: not seen, WRONG")
            status = BROKEN
        except Broken:
            print(f"fault check, {name}: seen")
    return status


def main(arguments):
    parser = argparse.ArgumentParser()
    parser.add_argument("plugin")
    parser.add_argument("board", nargs="?")
    parser.add_argument("--latency", type=int, required=True)
    parser.add_argument("--frames", type=int, required=True)
    parser.add_argument("--name", default="the plugin against the board")
    parser.add_argument("--faults", action="store_true")
    options = parser.parse_args(arguments)
    if options.faults == (options.board is not None):
        parser.error("the board's render, or --faults")
    try:
        plugin = read_raw(options.plugin)
        if options.faults:
            return faults(plugin, options.latency, options.frames)
        result = judge(plugin, read_wav(options.board), options.latency, options.frames)
    except (Broken, OSError) as error:
        print(f"| {options.name} | **BROKEN**: {error} | | | | | | | |")
        return BROKEN
    print(row(options.name, result))
    return DIFFERS if result.others else LAST_BIT if result.cut else SAME


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
