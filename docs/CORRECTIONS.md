# Corrections from deluge-vst

DeluQ Plugins is a product of its own. It was built on [deluge-vst](https://github.com/wargoth/deluge-vst) by wargoth and on the
corrections in [Skeyelab/deluge-vst](https://github.com/Skeyelab/deluge-vst), and still uses much of their code. Until January 1,
2027 it followed the second of them, file for file. It no longer does: the last commit merged from there is `bfa80f82`, and every
file here may be changed for DeluQ's sake.

A correction made there can still be good for DeluQ. It is taken over one at a time, by choice:

1. Read the change. Does DeluQ's plugin use the code, and has it the fault? Show the fault here with a test that fails, or bring the
   correction's own test along.
2. On a branch, `git cherry-pick -x <commit>`. It keeps the author and puts the source commit into the message. The repos share
   their history up to `bfa80f82`, so git finds the places. By hand, if it doesn't: `plugins/deluge_synth/SynthProcessor.*` there is
   `plugins/deluq/firmware13/Firmware13.*` here, and what in it talked to the host is `plugins/deluq/DeluqShell.*`; the synth's screens,
   `common/ui` and `common/param_group_panel.*` are in `plugins/deluq/deluge_screens`. DelugeFX isn't here any more.
3. If it has to be done by hand, name the source in the commit message: `From Skeyelab/deluge-vst <commit>, by <author>`.
4. If it must not be heard, `tests/sounds/compare.sh` shows that the six synths play the same bytes as before. If it is meant to be
   heard, it waits until it has been listened to, old against new. New expected sounds are never written just to make a check pass.
5. A change to the firmware's code in `engine/deluge` is also listed in [UPSTREAM_SYNC.md](../UPSTREAM_SYNC.md).

The plugin's ID, its parameters' numbers, its saved state and the form of its presets stay as they are, whatever a correction does
there.

A fault found here in code that deluge-vst has too is worth telling its maintainers.
