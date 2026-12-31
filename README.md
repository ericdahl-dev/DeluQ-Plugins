# DeluQ Plugins

An instrument plugin (VST3), and later effects, with the sounds of [DeluQ](https://github.com/ericdahl-dev/DeluQ), so that a song
made on DeluQ can go on in a DAW with its notes and its sounds. DeluQ is the open source Deluge firmware's engine running
headless on a small Linux board.

**Early work.** There is no release yet. CI builds it for Linux and for Macs with Apple silicon, but it hasn't been loaded in a
DAW. Names, parameters and saved state will change.

## What is here

- A fork of [deluge-vst](https://github.com/wargoth/deluge-vst) by wargoth, from its commit `1f3504f4`, with its history. It holds
  the engine of the Deluge firmware 1.3 in a [JUCE](https://juce.com) plugin. Its own readme is in
  [docs/deluge-vst-readme.md](docs/deluge-vst-readme.md), with how to build and test.
- The corrections of [Skeyelab/deluge-vst](https://github.com/Skeyelab/deluge-vst), where the code that both repos use is kept: notes
  start on their own sample, a synced arpeggiator steps on the beat, the reverb returns at the firmware's level, and more. How
  they are taken over is in [docs/SHARED-CODE.md](docs/SHARED-CODE.md).
- **DeluQ**, the plugin (`plugins/deluq`): DeluQ's six synths, FM1-8P, 303, MINI, DRUM, RXL and M24, with their presets. One synth
  at a time in each. A host sees eight parameters, Knob 1 to Knob 8, which are the synth's eight live controls as on DeluQ; the
  text of a value says what it is ("CUTOFF 442 Hz"). The synths themselves are in `engine/hosted`, whose README has the rules for
  the eight under "Numbers for a host". Its window has a face for each synth; it is drawn without a screen by the tests, and
  `DELUQ_PICTURES=<folder>` with `deluq_plugin_tests "[window]"` writes a picture of each state.

## What is planned

1. A build for Macs with Apple silicon that is known to work in a DAW, and a signed one.
2. Full editing in the window, synth by synth. It has the eight knobs now.
3. The song's reverb and HAZE as effects for return tracks.

The Deluge's own synths aren't in DeluQ. For those there is [deluge-vst](https://github.com/wargoth/deluge-vst), which this
installs beside.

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
With `-DDELUQ_BUILD_ORIGINALS=ON` the first command makes deluge-vst's own two plugins as well.

## License

The work as a whole is under the GNU General Public License, version 3 only: some of its parts are. JUCE, which the build
downloads, is under the GNU Affero General Public License, version 3. There is no warranty. [NOTICE.md](NOTICE.md) names each
part, where it comes from, its license, and what was changed.

This project isn't connected with Synthstrom Audible, or with the makers of any other instrument or plugin named here.
