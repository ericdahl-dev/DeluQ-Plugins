# Where the parts come from

Changes to files of others were made for DeluQ Plugins from December 29, 2026 on. The git history shows each one.

| Part | From | License | Changed |
| --- | --- | --- | --- |
| `common`, `plugins`, `scripts`, `tests`, `engine/host_shim`, build files | [deluge-vst](https://github.com/wargoth/deluge-vst), wargoth, commit `1f3504f4`, by way of [Skeyelab/deluge-vst](https://github.com/Skeyelab/deluge-vst) (`docs/SHARED-CODE.md`) | GPL-3.0-or-later (`LICENSE`) | yes |
| `engine/deluge` | [DelugeFirmware](https://github.com/SynthstromAudible/DelugeFirmware) 1.3, Synthstrom Audible and contributors, by way of deluge-vst (`UPSTREAM_SYNC.md`) | GPL-3.0-or-later | yes, by deluge-vst and here |
| `engine/deluge/dsp/dx` | the DX7 code of music-synthesizer-for-android and Dexed, by way of the firmware | Apache-2.0 | see its files |
| `engine/deluge/dsp/reverb/mutable` | Emilie Gillet, by way of the firmware | MIT | see its files |
| `engine/hosted`, the wrappers, MINI and DRUM | [DeluQ](https://github.com/ericdahl-dev/DeluQ), commit `9acc0708` | GPL-3.0-or-later | two files |
| `engine/hosted/fm1-8p` | [fm1-8p](https://github.com/ericdahl-dev/fm1-8p) | GPL-3.0-or-later (`LICENSE` there) | see `PIN.md` there |
| `engine/hosted/bass303/open303`, `open303_hosted.*` | see `engine/hosted/bass303/PIN.md` | GPL-3.0-only (`LICENSE` in `open303`) | see there |
| `engine/hosted/rxl` | see `NOTICE.md` and `PIN.md` there | GPL-3.0-only (`LICENSE` there) | yes, see there |
| `engine/hosted/m24` | see `PIN.md` there | MIT for the models | see there |
| `engine/hosted/haze` | see `PIN.md` there | MIT for its sound | see there |

The build downloads JUCE (AGPL-3.0, or its commercial license), argon, simde, etl, Microsoft GSL and r8brain-free-src (MIT) and
Catch2 (BSL-1.0), at the versions in `CMakeLists.txt`.
