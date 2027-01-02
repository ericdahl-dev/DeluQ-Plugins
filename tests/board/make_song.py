#!/usr/bin/env python3
"""Writes a DeluQ song with one track that plays a preset of the plugin, for deluq-bounce.

  make_song.py <preset.XML> <notes.txt> <SONG.XML>

Notes are lines of "tick length note velocity", 96 ticks a beat at 120 BPM, as tests/trial_host reads them.

The preset goes into the song as it is, with its defaultParams, and the clip has no soundParams of its own. The firmware then
keeps what it read from the preset and the clip takes it over (Song::readFromFile(), Clip::solicitParamManager()). So both
sides read the preset with the same function, Sound::readFromFile(), and a setting that the preset leaves out gets its
value there in the same way. A preset with an arpeggiator can't be given like this: a song keeps that in the clip.
"""
import re
import sys

import around

SAMPLES_PER_TICK = 44100 * 60 / (120 * 96)  # 229.6875
BAR = 4 * 96
BARS = 2  # what is played; the clip is twice as long, so that its loop doesn't begin again


def read_notes(path, samples_per_tick=SAMPLES_PER_TICK):
    notes = []
    with open(path, encoding="utf-8") as lines:
        for line in lines:
            if not line.strip():
                continue
            try:
                tick, length, note, velocity = (int(word) for word in line.split())
            except ValueError:
                sys.exit(f"{path}: not four whole numbers: {line.strip()}")
            for at in (tick, tick + length):
                # The firmware cuts a tick's time down to a whole sample (playback_handler.cpp, scheduledSwungTickTime);
                # trial_host rounds it. They agree where the fraction is under a half.
                if at * samples_per_tick % 1 >= 0.5:
                    sys.exit(f"{path}: tick {at} isn't on the same sample on both sides")
            if tick < 0 or length <= 0 or tick + length >= BARS * BAR:
                sys.exit(f"{path}: outside of the {BARS} bars: {line.strip()}")
            if not 0 <= note <= 127 or not 1 <= velocity <= 127:
                sys.exit(f"{path}: not a note: {line.strip()}")
            notes.append((tick, length, note, velocity))
    if not notes:
        sys.exit(f"{path}: no notes")
    return sorted(notes)


def note_rows(notes):
    rows = {}
    for tick, length, note, velocity in notes:
        row = rows.setdefault(note, [])
        if row and row[-1][0] + row[-1][1] > tick:
            sys.exit(f"note {note} at tick {tick} begins before the last one of its row has ended")
        row.append((tick, length, velocity))
    # Each note: place, length, velocity, and 0x14, which is a probability of 100% (note_row.cpp, "noteData")
    return "\n".join(
        f'\t\t\t\t<noteRow y="{note}" noteData="0x{"".join(f"{t:08X}{n:08X}{v:02X}14" for t, n, v in row)}" />'
        for note, row in sorted(rows.items())
    )


def song_of(preset, notes, samples_per_tick=SAMPLES_PER_TICK):
    """The song's text, from the preset's and read_notes()'."""
    found = re.search(r"<sound\b(.*?)>(.*)</sound>", preset, re.S)
    if not found:
        sys.exit("not a synth preset")
    attributes, inside = found.groups()
    # An arpeggiator is a preset's, but in a song it is the clip's
    arpeggiators = "".join(re.findall(r"<arpeggiator\b[^>]*/>", inside))
    inside = re.sub(r"\s*<arpeggiator\b[^>]*/>", "", inside)
    if "<arpeggiator" in inside:
        sys.exit("the preset's arpeggiator isn't a tag without others in it")
    versions = re.findall(r'\b(?:firmwareVersion|earliestCompatibleFirmware)="[^"]*"', attributes)
    for version in versions:  # the song's own, which count for all that is in it
        attributes = attributes.replace(version, "")
    fraction = int(samples_per_tick % 1 * 2**32)
    fraction -= 2**32 if fraction >= 2**31 else 0
    return f"""<?xml version="1.0" encoding="UTF-8"?>
<song
	{" ".join(versions)}
	previewNumPads="144"
	arrangementAutoScrollOn="0"
	xScroll="0"
	xZoom="24"
	yScrollSongView="-7"
	yScrollArrangementView="-7"
	xScrollArrangementView="0"
	xZoomArrangementView="192"
	timePerTimerTick="{int(samples_per_tick)}"
	timerTickFraction="{fraction}"
	rootNote="0"
	inputTickMagnitude="2"
	swingAmount="0"
	swingInterval="7"
	affectEntire="0">
	<modeNotes>
		{"".join(f"<modeNote>{note}</modeNote>" for note in (0, 2, 4, 5, 7, 9, 11))}
	</modeNotes>
	<instruments>
		<sound presetName="BOARD" presetFolder="SYNTHS" {" ".join(attributes.split())}>{inside}</sound>
	</instruments>
	<sections>
		<section id="0" numRepeats="0" colour="0" />
	</sections>
	<sessionClips>
		<instrumentClip
			inKeyMode="1"
			yScroll="35"
			instrumentPresetName="BOARD"
			instrumentPresetFolder="SYNTHS"
			isPlaying="1"
			isSoloing="0"
			isArmedForRecording="0"
			length="{2 * BARS * BAR}"
			section="0">
			{around.for_a_clip(arpeggiators)}
			<noteRows>
{note_rows(notes)}
			</noteRows>
		</instrumentClip>
	</sessionClips>
</song>
"""


def main(arguments):
    if len(arguments) != 3:
        sys.exit(__doc__)
    with open(arguments[0], encoding="utf-8") as preset:
        song = song_of(preset.read(), read_notes(arguments[1]))
    with open(arguments[2], "w", encoding="utf-8") as out:
        out.write(song)


if __name__ == "__main__":
    main(sys.argv[1:])
