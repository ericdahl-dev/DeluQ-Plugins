# DeluQ Plugins

Instrument and effect plugins (VST3) with the sounds of [DeluQ](https://github.com/ericdahl-dev/DeluQ), so that a song
made on DeluQ can go on in a DAW with its notes and its sounds. DeluQ is the open source Deluge firmware's engine running
headless on a small Linux board.

**Early work.** There is nothing to install yet. It builds and passes on Linux only. No build for the Mac has been made,
and it hasn't been loaded in a DAW. Names, parameters and saved state will change.

## What is here

- A fork of [deluge-vst](https://github.com/wargoth/deluge-vst) by Valentin Mayamsin, from its commit `1f3504f4`, with its
  history. It holds the engine of the Deluge firmware 1.3 in a [JUCE](https://juce.com) plugin. Its own readme is in
  [docs/deluge-vst-readme.md](docs/deluge-vst-readme.md), with how to build and test.
- DeluQ's six synths, in `engine/hosted`: FM1-8P, 303, MINI, DRUM, RXL and M24.
- Corrections: notes start on their own sample, a synced arpeggiator steps on the beat, and the reverb returns at the
  firmware's level.

## What is planned

1. A build for Macs with Apple silicon.
2. DeluQ's synths with their presets and eight knobs, one synth at a time in each plugin.
3. The song's reverb as an effect for a return track.
4. The Deluge's own synths with DeluQ's version of the engine. Until then, a preset made with a newer firmware than 1.3 can
   sound wrong.

## Build and test on Linux

```sh
cmake --preset linux-release
cmake --build --preset linux-release
ctest --preset linux-release --output-on-failure
```

One test, "sync level labels, file value 7 timing", fails: it expects the arpeggiator's timing from before the correction.

## License

The work as a whole is under the GNU General Public License, version 3 only: some of its parts are. JUCE, which the build
downloads, is under the GNU Affero General Public License, version 3. There is no warranty. [NOTICE.md](NOTICE.md) names each
part, where it comes from, its license, and what was changed.

This project isn't connected with Synthstrom Audible, or with the makers of any other instrument or plugin named here.
