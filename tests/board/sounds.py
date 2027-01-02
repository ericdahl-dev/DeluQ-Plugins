#!/usr/bin/env python3
"""The sounds that the plugin and the board's build of DeluQ both play, for tests/board/report.py to compare.

  sounds.py <folder> [303 | deluge | deluge-gate | deluge-information]
                       writes for each sound <name>.preset and <name>.notes, for the plugin, and <name>.XML, a song, for the board,
                       and <name>+later.XML, the song with its notes later (itself.py)
                       303: only the sounds for the build with the board's own engine (same.py)
                       deluge: the Deluge's own synth in that build: those that have to be the same, and those for information; or only one
                       of the two. Where the tempo isn't 120 BPM, <name>.bpm says it, and there is no song with its notes later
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
    samples_per_tick: float = make_song.SAMPLES_PER_TICK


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


# DRUM's settings from the third version of its record, which ends with them: (name, preset, N SLOPE, EQ FREQ, EQ GAIN, N WIDTH).
# Where a sound doesn't use them they are 0, 64, 64 and 0. SNARE has a tone and noise; what else DRUM renders in loops of their own
# (a tone alone, noise alone, a vibrato, a click, a clap's bursts) has all four.
DRUM_PLAIN = (0, 64, 64, 0)
DRUM_SETTINGS = (
    ("slope-half", "D02 SNARE", 64, 64, 64, 0),
    ("slope-most", "D02 SNARE", 127, 64, 64, 0),
    ("slope-least", "D02 SNARE", 1, 64, 64, 0),
    ("eq-frequency", "D02 SNARE", 0, 100, 64, 0),  # not heard without a gain, but kept
    ("eq-boost", "D02 SNARE", 0, 64, 100, 0),
    ("eq-cut", "D02 SNARE", 0, 64, 20, 0),
    ("eq-lowest-most", "D02 SNARE", 0, 0, 127, 0),
    ("eq-highest-most", "D02 SNARE", 0, 127, 127, 0),
    ("eq-lowest-least", "D02 SNARE", 0, 0, 0, 0),
    ("width-half", "D02 SNARE", 0, 64, 64, 64),
    ("width-most", "D02 SNARE", 0, 64, 64, 127),
    ("all", "D02 SNARE", 70, 45, 95, 80),
    ("all-most", "D02 SNARE", 127, 127, 127, 127),
    ("all-tone", "D16 BLIP", 70, 45, 95, 80),
    ("all-noise", "D04 OPEN HAT", 70, 90, 30, 80),
    ("all-vibrato", "D08 METAL", 70, 45, 95, 80),
    ("all-click", "D17 CLICK KICK", 70, 20, 95, 80),
    ("all-clap", "D05 CLAP", 70, 80, 95, 80),
)


def with_drum_settings(preset, values):
    """A DRUM preset with these four, in a record of the third version."""
    def longer(found):
        record = bytes.fromhex(found.group(1))
        if record[:4] != b"DRUM" or record[4] not in (1, 2) or len(record) != 22 + record[4]:
            sys.exit("not a record of DRUM's first or second version")
        params = record[5:].ljust(19, b"\0")  # the first version ends before CLICK, which is 0 then
        return f'hostedRecord="{(b"DRUM" + bytes([3]) + params + bytes(values)).hex()}"'

    text, count = re.subn(r'\bhostedRecord="([0-9a-f]*)"', longer, preset)
    if count != 1:
        sys.exit("not a preset with one record")
    return text


def drum_settings():
    for name, base, *values in DRUM_SETTINGS:
        yield Sound(
            name=f"drum-{name}",
            title="DRUM's noise slope, EQ and noise width",
            preset=with_drum_settings(read(os.path.join(PRESETS, f"{base}.XML")), values),
        )


def all_sounds():
    return [*presets(), *without_rests(), *around_a_synth(), *drum_settings()]


def of_the_303():
    """Each preset of the 303, with four lines of notes: with rests, sliding, short, and uneven: off the beat, accented, sliding or not."""
    for preset in presets():
        if 'hostedEngine="303"' in preset.preset:
            for kind in ("", "-legato", "-short-rests", "-uneven"):
                yield Sound(f"{preset.name}{kind}", "The 303", preset.preset, os.path.join(HERE, f"notes{kind}.txt"))


# A Deluge voice's samples depend on where the renders are cut, and the two sides cut at the same places only if each note begins and ends
# at a multiple of 64 samples: the plugin cuts there, and deluq-bounce at each event as well.
EVEN = 256  # samples a tick, 107.67 BPM
DELUGE = (
    ("plain", {}),
    ("svf", {"sound": {"lpfMode": "SVF_Band"}, "params": around.LOW_PASS}),
    ("envelope", {"envelope1": around.ENVELOPE}),
)


def of_the_deluge():
    """What has to be the same: a plain saw, its filter and its envelope, and one that the plugin turned and saved (board_engine_test)."""
    yield Sound("deluge-saved", "The Deluge's own", read(os.path.join(HERE, "saved.preset")), samples_per_tick=EVEN)
    for name, changes in DELUGE:
        for kind in ("", "-legato"):
            notes = os.path.join(HERE, f"notes{kind}.txt")
            yield Sound(f"deluge-{name}{kind}", "The Deluge's own", around.changed(around.PLAIN, **changes), notes, EVEN)


def of_the_deluge_for_information():
    """The same with notes off the 64 samples, as a host has them, and the ladder, which mixes in noise."""
    for name, changes in DELUGE:
        yield Sound(f"deluge-{name}-uneven", "The Deluge's own", around.changed(around.PLAIN, **changes), os.path.join(HERE, "notes-uneven.txt"))
    yield Sound("deluge-24dB", "The Deluge's own", around.changed(around.PLAIN, params=around.LOW_PASS), samples_per_tick=EVEN)


SETS = {
    "303": of_the_303,
    "deluge": lambda: [*of_the_deluge(), *of_the_deluge_for_information()],
    "deluge-gate": of_the_deluge,
    "deluge-information": of_the_deluge_for_information,
}


def main(arguments):
    if len(arguments) not in (1, 2) or any(name not in SETS for name in arguments[1:]):
        sys.exit(__doc__)
    os.makedirs(arguments[0], exist_ok=True)
    for sound in SETS[arguments[1]]() if arguments[1:] else all_sounds():
        notes = make_song.read_notes(sound.notes, sound.samples_per_tick)
        files = [
            (".preset", sound.preset),
            (".notes", read(sound.notes)),
            (".XML", make_song.song_of(sound.preset, notes, sound.samples_per_tick)),
        ]
        if sound.samples_per_tick != make_song.SAMPLES_PER_TICK:
            files.append((".bpm", f"{44100 * 60 / (sound.samples_per_tick * 96)!r}\n"))
        elif not re.search(r'<lfo\d\b[^>]*syncLevel="[1-9]', sound.preset):  # a synced LFO is elsewhere by then
            files.append(("+later.XML", make_song.song_of(sound.preset, [(tick + LATER, *more) for tick, *more in notes])))
        for ending, text in files:
            with open(os.path.join(arguments[0], f"{sound.name}{ending}"), "w", encoding="utf-8") as out:
                out.write(text)


if __name__ == "__main__":
    main(sys.argv[1:])
