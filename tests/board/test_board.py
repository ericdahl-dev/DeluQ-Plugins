"""Tests of make_song.py and compare.py on small made files: python3 -m unittest discover -s tests/board"""
import contextlib
import io
import math
import os
import struct
import sys
import tempfile
import unittest
import unittest.mock
import wave
import xml.etree.ElementTree as ET

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import around  # noqa: E402
import compare  # noqa: E402
import ignored  # noqa: E402
import itself  # noqa: E402
import make_song  # noqa: E402
import report  # noqa: E402
import sounds  # noqa: E402

PRESET = os.path.join(HERE, "..", "..", "plugins", "deluq", "presets", "A02 ACID.XML")
LATENCY = 64


def as_float(value):
    return min(int(struct.unpack("f", struct.pack("f", value))[0]), 2**31 - 1)


def sound(frames=3000, level=0.5):
    """What an engine makes, times 16: the last 8 bits are 0."""
    return [
        (int(level * 2**23 * math.sin(i / 9)) << 8, int(level * 2**23 * math.sin(i / 7)) << 8) for i in range(frames)
    ]


class Files(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = folder.name

    def path(self, name):
        return os.path.join(self.folder, name)

    def plugin(self, frames, latency=LATENCY):
        """As trial_host writes it: the latency's silence first, each sample as a float holds it."""
        with open(self.path("plugin.raw"), "wb") as out:
            for left, right in [(0, 0)] * latency + list(frames):
                out.write(struct.pack("<ii", as_float(left), as_float(right)))
        return self.path("plugin.raw")

    def board(self, frames, channels=2):
        """As deluq-bounce writes it: the top 24 bits."""
        with wave.open(self.path("board.wav"), "wb") as out:
            out.setnchannels(channels)
            out.setsampwidth(3)
            out.setframerate(44100)
            out.writeframes(b"".join((v >> 8).to_bytes(3, "little", signed=True) for f in frames for v in f[:channels]))
        return self.path("board.wav")

    def run_compare(self, plugin, board, frames=3000):
        out = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
            status = compare.main([plugin, board, "--latency", str(LATENCY), "--frames", str(frames), "--name", "x"])
        return status, out.getvalue()


class Compare(Files):
    def test_the_same_sound_is_the_same(self):
        status, text = self.run_compare(self.plugin(sound()), self.board(sound()))
        self.assertEqual(status, compare.SAME, text)

    def test_a_difference_under_24_bits_is_one(self):
        good = sound(level=0.01)
        bad = list(good)
        bad[500] = (bad[500][0] + 16, bad[500][1])
        status, text = self.run_compare(self.plugin(bad), self.board(good))
        self.assertEqual(status, compare.DIFFERS, text)

    def test_one_sample_changed_by_the_last_bit_is_seen(self):
        for quiet_or_loud in (0.01, 0.9):
            good = sound(level=quiet_or_loud)
            bad = list(good)
            bad[1234] = (bad[1234][0], bad[1234][1] + 512)
            status, text = self.run_compare(self.plugin(bad), self.board(good))
            self.assertEqual(status, compare.DIFFERS, text)
            self.assertIn("1234", text)

    def test_the_bit_that_the_older_mix_cuts_is_told_from_any_other_difference(self):
        board = [(left | 256, right) for left, right in sound()]  # odd at 24 bits
        cut = [(left & ~511, right & ~511) for left, right in board]
        status, text = self.run_compare(self.plugin(cut), self.board(board))
        self.assertEqual(status, compare.LAST_BIT, text)
        higher = list(cut)
        higher[77] = (higher[77][0] + 512, higher[77][1])  # one step up where the cut goes down
        status, text = self.run_compare(self.plugin(higher), self.board(board))
        self.assertEqual(status, compare.DIFFERS, text)
        self.assertIn("1, from 77 ", text)

    def test_the_top_of_the_scale_is_the_same_in_24_bits_and_as_a_float(self):
        top = 2**31 - 1
        board, plugin = sound(), sound()
        board[50] = plugin[50] = (top, 0)  # 24 bits of it are 0x7FFFFF, and a float is 1
        status, text = self.run_compare(self.plugin(plugin), self.board(board))
        self.assertEqual(status, compare.SAME, text)
        for other in (top - 1023, top - 511):  # not at the top on one side: the next float down, and the next but one
            plugin[50] = (other, 0)
            status, text = self.run_compare(self.plugin(plugin), self.board(board))
            self.assertEqual(status, compare.DIFFERS if other < top - 511 else compare.LAST_BIT, text)
        board[50], plugin[50] = (top - 511, 0), (top, 0)
        status, text = self.run_compare(self.plugin(plugin), self.board(board))
        self.assertEqual(status, compare.DIFFERS, text)

    def test_a_shift_by_one_is_seen_and_named(self):
        good = sound()
        status, text = self.run_compare(self.plugin([(0, 0)] + good[:-1]), self.board(good))
        self.assertEqual(status, compare.DIFFERS, text)
        self.assertIn("1 later", text)

    def test_a_gain_is_seen_and_named(self):
        status, text = self.run_compare(self.plugin(sound(level=0.25)), self.board(sound()))
        self.assertEqual(status, compare.DIFFERS, text)
        self.assertIn("-6.02 dB", text)

    def test_a_mono_file_is_both_sides(self):
        mono = [(left, left) for left, _ in sound()]
        status, text = self.run_compare(self.plugin(mono), self.board(mono, channels=1))
        self.assertEqual(status, compare.SAME, text)

    def test_silence_and_short_files_are_errors(self):
        good, silent = sound(), [(0, 0)] * 3000
        for plugin, board in ((silent, silent), (good, silent), (silent, good), (good[:2999], good), (good, good[:2999])):
            status, text = self.run_compare(self.plugin(plugin), self.board(board))
            self.assertEqual(status, compare.BROKEN, text)

    def test_the_fault_check_takes_a_sound_that_ends_at_the_very_bottom(self):
        frames = sound()
        frames[-1] = (frames[-1][0], -(2**31))
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(compare.faults(compare.read_raw(self.plugin(frames)), LATENCY, len(frames)), compare.SAME)

    def test_the_fault_check_sees_its_faults(self):
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(compare.main([self.plugin(sound()), "--latency", "64", "--frames", "3000", "--faults"]), 0)


class Song(Files):
    def make(self, notes):
        with open(self.path("notes.txt"), "w", encoding="utf-8") as out:
            out.write(notes)
        make_song.main([PRESET, self.path("notes.txt"), self.path("SONG.XML")])
        return ET.parse(self.path("SONG.XML")).getroot()

    def test_the_song_has_the_preset_and_the_notes(self):
        song = self.make("0 48 36 80\n64 32 36 100\n112 64 48 127\n")
        # 44100 * 60 / (120 * 96) = 229.6875 samples a tick
        self.assertEqual(song.get("timePerTimerTick"), "229")
        self.assertEqual((int(song.get("timerTickFraction")) % 2**32) / 2**32, 0.6875)
        self.assertEqual(song.get("inputTickMagnitude"), "2")
        preset = ET.parse(PRESET).getroot()
        placed = song.find("instruments/sound")
        self.assertEqual(placed.get("hostedRecord"), preset.get("hostedRecord"))
        self.assertEqual(ET.tostring(placed.find("defaultParams")).split(), ET.tostring(preset.find("defaultParams")).split())
        clip = song.find("sessionClips/instrumentClip")
        self.assertEqual(clip.get("instrumentPresetName"), placed.get("presetName"))
        self.assertIsNone(clip.find("soundParams"))
        rows = {row.get("y"): row.get("noteData") for row in clip.iter("noteRow")}
        self.assertEqual(rows, {"36": "0x" + "00000000000000305014" + "00000040000000206414", "48": "0x" + "00000070000000407F14"})

    def test_notes_that_the_two_sides_would_put_on_other_samples_are_refused(self):
        for notes in ("1 16 36 80\n", "0 1 36 80\n", "0.5 16 36 80\n", "0 800 36 80\n", "0 32 36 80\n16 32 36 80\n", ""):
            with self.assertRaises(SystemExit, msg=notes):
                self.make(notes)


class Itself(Files):
    def test_the_same_sound_later_is_no_difference(self):
        late = sounds.LATER_SAMPLES
        frames = sound(late + 2000)
        os.rename(self.board(frames), self.path("A.wav"))
        os.rename(self.board([(0, 0)] * late + frames), self.path("A+later.wav"))
        other = list(frames)
        other[9] = (other[9][0] + 256, other[9][1])
        os.rename(self.board(other), self.path("A+window.wav"))
        itself.write(self.path("A.wav"))
        ways = itself.read(self.path("A.itself"))
        self.assertNotIn("again", ways)
        self.assertEqual(ways["later"][0], 0)
        self.assertEqual(ways["window"][0], 1)


class Around(unittest.TestCase):
    def test_an_arpeggiator_goes_into_the_clip(self):
        preset = around.changed(around.PLAIN, tags=around.arpeggiator(6))
        song = make_song.song_of(preset, [(0, 48, 60, 100)])
        instrument, clip = song.split("<sessionClips>")
        self.assertNotIn("<arpeggiator", instrument)
        self.assertIn('syncLevel="5"', clip)

    def test_every_sound_is_another(self):
        everything = sounds.all_sounds()
        self.assertEqual(len({one.name for one in everything}), len(everything))
        around_it = [one.preset for one in everything if one.title == "What is around a synth"]
        self.assertEqual(len(set(around_it)), len(around_it))


class DrumSettings(unittest.TestCase):
    def test_a_record_keeps_the_presets_own_values_and_ends_with_the_four(self):
        made = {one.name: one.preset for one in sounds.drum_settings()}
        for name, base, *values in sounds.DRUM_SETTINGS:
            old, new = (
                bytes.fromhex(ET.fromstring(text).get("hostedRecord"))
                for text in (sounds.read(os.path.join(sounds.PRESETS, f"{base}.XML")), made[f"drum-{name}"])
            )
            self.assertEqual((new[:5], len(new)), (b"DRUM\x03", 28), name)
            self.assertEqual(new[5 : len(old)], old[5:], name)
            self.assertEqual(list(new[24:]), values, name)
            self.assertNotEqual(tuple(values), sounds.DRUM_PLAIN, name)

    def test_each_of_the_four_is_changed_alone(self):
        alone = {
            tuple(value != plain for value, plain in zip(values, sounds.DRUM_PLAIN)) for _, _, *values in sounds.DRUM_SETTINGS
        }
        for one in range(4):
            self.assertIn(tuple(index == one for index in range(4)), alone)


class Ignored(unittest.TestCase):
    def test_finds_tags_with_what_they_are_inside_of(self):
        text = """
bool A::read(Reader& reader, char const* tagName) {
	reader.match('{');
	if (!strcmp(tagName, "one") || !strcmp(tagName, "other")) {
		while (*(tagName = reader.next())) {
			if (!strcmp(tagName, "in")) {
				reader.exitTag("in");
			}
		}
	}
	else if (int32_t e = someTagIndex(tagName); e >= 0) {
		if (!strcmp(tagName, "deep")) {
		}
	}
	else if (!strcmp(tagName, "last")) {
	}
	seen = seen || strcmp(tagName, "no") == 0;
}
"""
        self.assertEqual(
            ignored.tags(text),
            {"A::read/one", "A::read/other", "A::read/one|other/in", "A::read/<someTag>", "A::read/<someTag>/deep", "A::read/last"},
        )


class Report(Files):
    """Two sounds: one that is the same as on both boards, and one that isn't on the newer."""

    def setUp(self):
        super().setUp()
        for folder in ("p", "origin", "newer"):
            os.mkdir(self.path(folder))
        some = [sounds.Sound(name=name, title="t", preset="") for name in ("GOOD", "OTHER")]
        for patch in (
            unittest.mock.patch.object(sounds, "all_sounds", lambda: some),
            unittest.mock.patch.object(report, "FRAMES", 3000),
            unittest.mock.patch.object(report, "SIDES", ("origin", "newer")),
        ):
            patch.start()
            self.addCleanup(patch.stop)
        good = sound()
        other = list(good)
        other[40] = (other[40][0] + 1024, other[40][1])
        for name in ("GOOD", "OTHER"):
            os.rename(self.plugin(good), self.path(f"p/{name}.raw"))
            with open(self.path(f"p/{name}.log"), "w", encoding="utf-8") as out:
                out.write("instance 0: latency 64 samples, 1 s\n")
            os.rename(self.board(good), self.path(f"origin/{name}.wav"))
            os.rename(self.board(other if name == "OTHER" else good), self.path(f"newer/{name}.wav"))

    def report(self, *more):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            status = report.main([self.path("p"), self.path("origin"), self.path("newer"), self.path("expected.txt"), *more])
        return status, out.getvalue()

    def test_one_board_alone_can_be_compared(self):
        for name in ("GOOD", "OTHER"):
            with open(self.path(f"origin/{name}.itself"), "w", encoding="utf-8") as out:
                out.write("again 0 -inf -inf\n")
        with unittest.mock.patch.object(report, "SIDES", ("origin",)), contextlib.redirect_stdout(io.StringIO()) as out:
            arguments = [self.path("p"), self.path("origin"), self.path("expected.txt")]
            self.assertEqual(report.main([*arguments, self.path("new.txt")]), 1)
            os.rename(self.path("new.txt"), self.path("expected.txt"))
            self.assertEqual(report.main(arguments), 0)
            self.assertRaises(SystemExit, report.main, arguments[:2])
        self.assertIn("All as in expected.txt", out.getvalue())
        self.assertEqual([line.split()[:3] for line in report.read_log(self.path("expected.txt")).splitlines() if line[0] != "#"],
                         [["GOOD", "origin", "same"], ["OTHER", "origin", "same"]])

    def test_a_known_difference_passes_and_a_change_of_it_does_not(self):
        for side in ("origin", "newer"):
            for name in ("GOOD", "OTHER"):
                with open(self.path(f"{side}/{name}.itself"), "w", encoding="utf-8") as out:
                    out.write("again 0 -inf -inf\nlater 0 -inf -inf\nwindow 0 -inf -inf\n")
        status, text = self.report(self.path("new.txt"))
        self.assertEqual(status, 1, text)  # nothing is known yet
        os.rename(self.path("new.txt"), self.path("expected.txt"))
        status, text = self.report()
        self.assertEqual(status, 0, text)
        self.assertIn("origin: **2 the same**", text)
        self.assertIn("newer: **1 the same, 1 different**", text)
        self.assertLess(text.index("| OTHER |"), text.index("| GOOD |"))
        with open(self.path("newer/OTHER.itself"), "w", encoding="utf-8") as out:
            out.write("again 0 -inf -inf\nlater 9 -3.0 -6.0\n")
        status, text = self.report()
        self.assertEqual(status, 1, text)
        self.assertIn("now  OTHER newer as-itself", text)
        with open(self.path("newer/OTHER.itself"), "w", encoding="utf-8") as out:
            out.write("again 9 -3.0 -6.0\n")
        self.report(self.path("expected.txt"))
        with open(self.path("newer/OTHER.itself"), "w", encoding="utf-8") as out:
            out.write("again 8 -4.0 -7.0\n")  # the next time it has other figures, which is no change
        status, text = self.report()
        self.assertEqual(status, 0, text)
        self.assertIn("newer: **1 the same, 1 unsteady**", text)
        os.replace(self.path("newer/GOOD.itself"), self.path("newer/OTHER.itself"))
        os.rename(self.path("newer/GOOD.wav"), self.path("newer/OTHER.wav"))  # now the same, and one is missing
        status, text = self.report()
        self.assertEqual(status, compare.BROKEN, text)
        self.assertIn("newer: **1 the same, 1 BROKEN**", text)


if __name__ == "__main__":
    unittest.main()
