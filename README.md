# DeluQ Plugins

DeluQ's six synths as an instrument plugin (VST3): FM1-8P, 303, MINI, DRUM, RXL and M24. With it a song made on
[DeluQ](https://github.com/ericdahl-dev/DeluQ) can go on in a DAW with its notes and its sounds. DeluQ is the open source Deluge
firmware's engine running headless on a small Linux board. Effects are to follow.

**Early work.** There is no release yet. CI builds it for Linux and for Macs with Apple silicon. Test builds have been played in
Ableton Live 12 on one Mac, and in no other DAW.

## What is here

- **DeluQ**, the plugin (`plugins/deluq`): DeluQ's six synths, FM1-8P, 303, MINI, DRUM, RXL and M24, with their presets. One synth
  at a time in each. A host sees eight parameters, Knob 1 to Knob 8, which are the synth's eight live controls as on DeluQ; the
  text of a value says what it is ("CUTOFF 442 Hz"). The synths themselves are in `engine/hosted`, whose README has the rules for
  the eight under "Numbers for a host". Its window has a face for each synth; it is drawn without a screen by the tests, and
  `DELUQ_PICTURES=<folder>` with `deluq_plugin_tests "[window]"` writes a picture of each state.

- What the synths play through: the engine of the Deluge firmware 1.3 (`engine/deluge`) and the code between it and the host
  (`common`, `plugins/deluge_synth`), a [JUCE](https://juce.com) plugin.

## Credits

That engine in a plugin is the work of [@wargoth](https://github.com/wargoth): DeluQ Plugins is built on
[deluge-vst](https://github.com/wargoth/deluge-vst), from its commit `1f3504f4`, and keeps its history. Many corrections come from
[Skeyelab/deluge-vst](https://github.com/Skeyelab/deluge-vst): notes start on their own sample, a synced arpeggiator steps on the
beat, the delay at 48 kHz is short, and more. deluge-vst and DeluQ Plugins are now separate projects. How a single correction is
taken over from there is in [docs/CORRECTIONS.md](docs/CORRECTIONS.md), and deluge-vst's own readme is kept in
[docs/deluge-vst-readme.md](docs/deluge-vst-readme.md).

## What is planned

1. A signed build for Macs with Apple silicon.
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
With `-DDELUQ_BUILD_ORIGINALS=ON` the first command makes deluge-vst's own two plugins as well, as long as their code is here.

## License

The work as a whole is under the GNU General Public License, version 3 only: some of its parts are. JUCE, which the build
downloads, is under the GNU Affero General Public License, version 3. There is no warranty. [NOTICE.md](NOTICE.md) names each
part, where it comes from, its license, and what was changed.

This project isn't connected with Synthstrom Audible, or with the makers of any other instrument or plugin named here.
