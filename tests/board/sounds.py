#!/usr/bin/env python3
"""The sounds that the plugin and the board's build of DeluQ both play, for tests/board/report.py to compare.

  sounds.py <folder>   writes for each sound <name>.preset and <name>.notes, for the plugin, and <name>.XML, a song, for the board
"""
import glob
import os
import sys
from dataclasses import dataclass

import make_song

HERE = os.path.dirname(os.path.abspath(__file__))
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


def all_sounds():
    return list(presets())


def main(arguments):
    if len(arguments) != 1:
        sys.exit(__doc__)
    os.makedirs(arguments[0], exist_ok=True)
    for sound in all_sounds():
        files = (
            ("preset", sound.preset),
            ("notes", read(sound.notes)),
            ("XML", make_song.song_of(sound.preset, make_song.read_notes(sound.notes))),
        )
        for ending, text in files:
            with open(os.path.join(arguments[0], f"{sound.name}.{ending}"), "w", encoding="utf-8") as out:
                out.write(text)


if __name__ == "__main__":
    main(sys.argv[1:])
