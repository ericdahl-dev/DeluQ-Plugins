#!/usr/bin/env python3
"""The sounds that the plugin and the board's build of DeluQ both play, for tests/board/report.py to compare.

  sounds.py <folder>   writes for each sound <name>.preset and <name>.notes, for the plugin, and <name>.XML, a song, for the board,
                       and <name>+later.XML, the song with its notes later (itself.py)
"""
import glob
import os
import re
import sys
from dataclasses import dataclass

import around
import make_song

HERE = os.path.dirname(os.path.abspath(__file__))
LATER = 48  # ticks: on the steps of each arpeggiator here
LATER_SAMPLES = int(LATER * make_song.SAMPLES_PER_TICK)  # a whole number, and no multiple of 4, which the board's renders are cut to
PRESETS = os.path.join(HERE, "..", "..", "plugins", "deluq", "presets")


@dataclass
class Sound:
    name: str  # of its files: no blanks
    title: str  # of the table it is in
    preset: str
    notes: str = os.path.join(HERE, "notes.txt")


def read(path):
    with open(path, encoding="utf-8") as file:
        return file.read()


def presets():
    """Every preset that comes with DeluQ."""
    for path in sorted(glob.glob(os.path.join(PRESETS, "*.XML"))):
        text = read(path)
        yield Sound(
            name=os.path.basename(path)[: -len(".XML")].replace(" ", "_"),
            title="The presets that come with DeluQ",
            preset=text,
        )


def around_a_synth():
    acid = read(os.path.join(PRESETS, "A02 ACID.XML"))
    for name, text in around.sounds_around(acid):
        yield Sound(name=name, title="What is around a synth", preset=text)


def all_sounds():
    return [*presets(), *around_a_synth()]


def main(arguments):
    if len(arguments) != 1:
        sys.exit(__doc__)
    os.makedirs(arguments[0], exist_ok=True)
    for sound in all_sounds():
        notes = make_song.read_notes(sound.notes)
        files = [
            (".preset", sound.preset),
            (".notes", read(sound.notes)),
            (".XML", make_song.song_of(sound.preset, notes)),
        ]
        if not re.search(r'<lfo\d\b[^>]*syncLevel="[1-9]', sound.preset):  # a synced LFO is elsewhere by then
            files.append(("+later.XML", make_song.song_of(sound.preset, [(tick + LATER, *more) for tick, *more in notes])))
        for ending, text in files:
            with open(os.path.join(arguments[0], f"{sound.name}{ending}"), "w", encoding="utf-8") as out:
                out.write(text)


if __name__ == "__main__":
    main(sys.argv[1:])
