# Where the parts come from

Changes to files of others were made for DeluQ Plugins from December 29, 2026 on. The git history shows each one.

| Part | From | License | Changed |
| --- | --- | --- | --- |
| `common`, `plugins/deluq/firmware13`, `plugins/deluq/deluge_screens`, parts of the rest of `plugins`, `scripts`, `tests`, `engine/host_shim`, build files | [deluge-vst](https://github.com/wargoth/deluge-vst), wargoth, commit `1f3504f4`, by way of [Skeyelab/deluge-vst](https://github.com/Skeyelab/deluge-vst) (`docs/CORRECTIONS.md`) | GPL-3.0-or-later (`LICENSE`) | yes |
| `engine/deluge` | [DelugeFirmware](https://github.com/SynthstromAudible/DelugeFirmware) 1.3, Synthstrom Audible and contributors, by way of deluge-vst (`UPSTREAM_SYNC.md`) | GPL-3.0-or-later | yes, by deluge-vst and here |
| `engine/deluge/dsp/dx` | the DX7 code of music-synthesizer-for-android and Dexed, by way of the firmware | Apache-2.0 | see its files |
| `engine/deluge/dsp/reverb/mutable` | Emilie Gillet, by way of the firmware | MIT | see its files |
| `engine/hosted`, the wrappers, MINI and DRUM | [DeluQ](https://github.com/ericdahl-dev/DeluQ), commit `69470ff0` | GPL-3.0-or-later | two files |
| what the test builds DeluqBoardForTests and DelugeSynthBoardForTests fetch, and the lines of it in `engine/board/patches` and `engine/board/stand_ins` | [DeluQ](https://github.com/ericdahl-dev/DeluQ), commit in `engine/board/commit.txt`: the firmware's engine and the hosted synths | GPL-3.0-or-later, the hosted synths as below | yes: `engine/board/patches`, each says what and why |
| `engine/hosted/fm1-8p` | [fm1-8p](https://github.com/ericdahl-dev/fm1-8p) | GPL-3.0-or-later (`LICENSE` there) | see `PIN.md` there |
| `engine/hosted/bass303/open303`, `open303_hosted.*` | see `engine/hosted/bass303/PIN.md` | GPL-3.0-only (`LICENSE` in `open303`) | see there |
| `engine/hosted/rxl` | see `NOTICE.md` and `PIN.md` there | GPL-3.0-only (`LICENSE` there) | yes, see there |
| `engine/hosted/m24` | see `PIN.md` there | MIT for the models | see there |
| `engine/hosted/haze` | see `PIN.md` there | MIT for its sound (`plugins/deluq_fx/licenses/HAZE-MIT.txt`) | see there |
| `plugins/deluq/fonts/BarlowSemiCondensed-*.ttf` | [Barlow](https://github.com/jpt/barlow), The Barlow Project Authors | OFL-1.1 (`OFL-Barlow.txt` there) | no |
| `plugins/deluq/fonts/SairaSemiCondensed-SemiBold.ttf` | [Saira](https://github.com/Omnibus-Type/Saira), The Saira Project Authors | OFL-1.1 (`OFL-Saira.txt` there), "Saira" is a reserved name | no |
| `plugins/deluq/fonts/Jost-SemiBold.ttf` | [Jost](https://github.com/indestructible-type), The Jost Project Authors | OFL-1.1 (`OFL-Jost.txt` there) | yes: cut from the variable font at weight 600 |
| `plugins/deluq/fonts/ChakraPetch-SemiBold.ttf` | [Chakra Petch](https://github.com/m4rc1e/Chakra-Petch), The Chakra Petch Project Authors | OFL-1.1 (`OFL-ChakraPetch.txt` there) | no |

The licenses travel with each plugin, in `Contents/Resources/Licenses` of its bundle.

The build downloads JUCE (AGPL-3.0, or its commercial license), argon, simde, etl, Microsoft GSL and r8brain-free-src (MIT) and
Catch2 (BSL-1.0), at the versions in `CMakeLists.txt`.
