# DeluQ Plugins

DeluQ's sounds as two plugins (VST3): **DeluQ**, an instrument with its six synths, FM1-8P, 303, MINI, DRUM, RXL and M24, and
**DeluQ FX**, an effect with its reverb and HAZE. With them a song made on [DeluQ](https://github.com/ericdahl-dev/DeluQ) can go on in
a DAW with its notes and its sounds. DeluQ is the open source Deluge firmware's engine running headless on a small Linux board.

**Early work.** There is no release yet. CI builds it for Linux and for Macs with Apple silicon. Test builds of DeluQ have been
played in Ableton Live 12 on one Mac, and in no other DAW.

## What is here

- **DeluQ**, the plugin (`plugins/deluq`): DeluQ's six synths, FM1-8P, 303, MINI, DRUM, RXL and M24, with their presets. One synth
  at a time in each. A host sees eight parameters, Knob 1 to Knob 8, which are the synth's eight live controls as on DeluQ; the
  text of a value says what it is ("CUTOFF 442 Hz"). The synths themselves are in `engine/hosted`, whose README has the rules for
  the eight under "Numbers for a host". Its window has a face for each synth; it is drawn without a screen by the tests, and
  `DELUQ_PICTURES=<folder>` with `deluq_plugin_tests "[window]"` writes a picture of each state.
- **DeluQ FX**, the effect (`plugins/deluq_fx`): the song's reverb and HAZE, DeluQ's texture effect, for return tracks. More
  [below](#deluq-fx).
- What talks to the host and the window, a [JUCE](https://juce.com) plugin, are DeluQ's own (`plugins/deluq/Deluq*`). They reach what
  makes the sound through one file, `DeluqEngine.h`, and CI fails if anything goes past it (`tests/interface/check.py`).
- Behind that file: `plugins/deluq/firmware13`, which drives the engine of the Deluge firmware 1.3 (`engine/deluge`) with the six synths in
  it, and `common`, the code between that engine and a host.
- A second build of DeluQ, for tests alone, with the board's own engine behind that file (`plugins/deluq/board`, `engine/board`):
  `cmake --preset linux-board-engine`. It fetches DeluQ at the commit in `engine/board/commit.txt` and plays the 303 to the same
  samples as the board's build, which CI checks. It can't write a preset, and isn't to be installed.
- The screens of the Deluge's own synths (`plugins/deluq/deluge_screens`). They are built and tested, but aren't in the plugin yet.
  `tests/interface/screens.txt` lists where they still go past the one file.

## Credits

That engine in a plugin is the work of [@wargoth](https://github.com/wargoth): DeluQ Plugins is built on
[deluge-vst](https://github.com/wargoth/deluge-vst), from its commit `1f3504f4`, and keeps its history. Many corrections come from
[Skeyelab/deluge-vst](https://github.com/Skeyelab/deluge-vst): notes start on their own sample, a synced arpeggiator steps on the
beat, the delay at 48 kHz is short, and more. deluge-vst and DeluQ Plugins are now separate projects. How a single correction is
taken over from there is in [docs/CORRECTIONS.md](docs/CORRECTIONS.md), and deluge-vst's own readme is kept in
[docs/deluge-vst-readme.md](docs/deluge-vst-readme.md). Its two plugins, DelugeSynth and DelugeFX, aren't built here any more. The screens
above and most of `firmware13` and `common` are its code.

## What is planned

1. A signed build for Macs with Apple silicon.
2. Full editing in the window, synth by synth. It has the eight knobs now.
3. A window of its own for DeluQ FX, which shows a plain list of its values now.
4. The Deluge's own synths in DeluQ, with their screens, beside its six. There is no date.

Today DeluQ plays its six synths and refuses a preset for one of the Deluge's own. For those there is
[deluge-vst](https://github.com/wargoth/deluge-vst), which this installs beside.

## DeluQ FX

It goes on a return track, one for the reverb and one for HAZE: the first parameter, Effect, says which it is. Only what the effect
gives back comes out, never what was sent. It is stereo in and stereo out, with no mono form. It has been tested by CI, not yet heard in a DAW.

- **Levels:** a send of 0 dB in the DAW is a send of 50 on DeluQ. Between them a DeluQ send of x is 40 log10(x / 50) dB. The reverb adds
  left and right and takes the 18.06 dB off that the engine does; HAZE is stereo and as loud as in the song.
- **How near it is** (tests, at 44.1 kHz): what the reverb differs by from the engine's return is 90 dB or more under it, in each model. HAZE is the
  engine's own code: it differs by 110 dB under with the same whole numbers put in, 66 dB under without, since a last bit changes what its 16-bit
  memory keeps.
- **Reverb:** 1 CLASSIC, 2 PLATE and 3 DIGITAL are the three models in the order of the Deluge's menu. Room, Damping, Width, High-pass and Low-pass
  are as in the song. The first model has no filters. The song's pan of the reverb and its ducking aren't in it: the return track's
  own pan can do the first.
- **HAZE:** GRANULAR and DELAY with the eight values each that DeluQ has, and Spread. They begin as in a new song. Echo Time and Loop follow the DAW's
  tempo. Freeze holds the last second; it isn't saved with the set, as on DeluQ. A frozen echo always repeats the newest part: AT FREEZE's
  steps back aren't in it.
- **In a set** it holds a text with the song file's own `<reverb>` and `<deluqHaze>` elements in it, `<deluqFx version="1" effect="0">`
  around them. The version refuses nothing: a released name keeps its meaning and something new gets a new name. What makes a set can copy the two from the song. effect is 0 for the reverb and 1 for HAZE.
- **IDs, which don't change:** manufacturer `Dluq`, plugin `Dlqf`, bundle `dev.ericdahl.deluq.fx`, VST3 class
  `ABCDEF019182FAEB446C7571446C7166`. (DeluQ: `Dluq`, `Dlq1`, `dev.ericdahl.deluq.plugin`, `ABCDEF019182FAEB446C7571446C7131`.) The parameters' numbers are in `DeluqFxParameters.cpp`. Tests hold them all.

## Build and test on Linux

```sh
cmake --preset linux-release
cmake --build --preset linux-release
ctest --preset linux-release --output-on-failure
```

`tests/sounds/check.sh build/linux-release` plays presets through the built plugin and compares every sample with what is
expected on all machines (on Linux under `xvfb-run -a`).

After a change that must not be heard, `tests/sounds/compare.sh` compares two builds over every preset, at four sample rates. CI does
it for a pull request that touches the engine, `common` or the processor (compare sounds).

## License

The work as a whole is under the GNU General Public License, version 3 only: some of its parts are. JUCE, which the build
downloads, is under the GNU Affero General Public License, version 3. There is no warranty. [NOTICE.md](NOTICE.md) names each
part, where it comes from, its license, and what was changed.

This project isn't connected with Synthstrom Audible, or with the makers of any other instrument or plugin named here.
