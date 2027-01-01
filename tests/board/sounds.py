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


# These go wholly silent in the rests of notes.txt, and then differ. In both programs a sound that is silent is rendered no more until its
# next note, and its engine stands still: the FM1-8P's LFOs and control ticks, and what was left in the MINI's filter. Each stops at the end
# of a render, and the two don't render the same lengths: the plugin's go by 64 samples from where the host began, and deluq-bounce's start
# anew at each event of the song. So the plugin stops up to 63 samples earlier or later, and the next note starts with the LFO elsewhere
# by as much. The MINI lets go of its filter's state only if a render goes on past the end of the sound.
RESTING_FM = ("T09 ORGAN 1", "T10 ORGAN 2", "T15 E_ BASS", "T16 SYNTH BASS", "T23 RES LEAD", "T24 SQUARELEAD", "T25 SYNC LEAD")
RESTING_MINI = ("A02 SUB BASS",)
NO_RESTS = (
    ("legato", RESTING_FM + RESTING_MINI),  # each note lasts a tick or two into the next
    ("short-rests", RESTING_FM),  # of 6 ticks, 1378 samples: the FM1-8P is rendered for 2048 more after its last voice has ended
)


def without_rests():
    """The presets that differ after a rest, with notes that give them none. What is the same here differs by its rests only."""
    for kind, names in NO_RESTS:
        for name in names:
            yield Sound(
                name=f"{name.replace(' ', '_')}-{kind}",
                title="Presets that differ after a rest, without one",
                preset=read(os.path.join(PRESETS, f"{name}.XML")),
                notes=os.path.join(HERE, f"notes-{kind}.txt"),
            )


def around_a_synth():
    acid = read(os.path.join(PRESETS, "A02 ACID.XML"))
    for name, text in around.sounds_around(acid):
        yield Sound(name=name, title="What is around a synth", preset=text)


def all_sounds():
    return [*presets(), *without_rests(), *around_a_synth()]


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
