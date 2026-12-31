# The code DeluQ shares with deluge-vst

DeluQ is built on [deluge-vst](https://github.com/wargoth/deluge-vst). What both use is kept in
[Skeyelab/deluge-vst](https://github.com/Skeyelab/deluge-vst), called the fork below: `common`, `engine` without `engine/hosted`,
`plugins/deluge_synth`, `plugins/deluge_fx`, their tests and `UPSTREAM_SYNC.md`. Here those files are the fork's to the byte, except
for DeluQ's hooks.

## Rules, agreed with the fork

1. Code goes one way: wargoth/deluge-vst, then the fork, then DeluQ-Plugins.
2. It is taken over by a true merge (a merge commit), never squashed and never copied by hand. A squashed merge loses the common
   history, and the next one brings every conflict back.
3. A fault in shared code is cured in the fork, with its test, and comes here by the next merge.
4. What only DeluQ needs stays here: in `engine/hosted`, `plugins/deluq`, `plugins/deluq_space` and `tests/deluq.cmake`, and where that can't be, in a small
   hook that names DeluQ in the shared file.
5. The engine stays at the firmware's `release/1.3`. Single corrections from later firmware are listed in `UPSTREAM_SYNC.md`.
6. Plugin IDs, parameter numbers, saved state, the form of presets and the reported latency don't change in either repo without
   telling the other.

## The check

`scripts/shared-code.sh` lists shared files that differ from the fork's commit, which it names, and aren't on its list of files with
hooks, and changes in those that don't name DeluQ. CI runs it.

## The next merge

1. Agree on the fork's commit, fetch it and merge it with `git merge --no-ff` on a branch.
2. Where both sides changed the same place, the fork's form wins, and DeluQ's hook is put back into it.
3. Put the new commit into `scripts/shared-code.sh`, and the fork's `README.md` into `docs/deluge-vst-readme.md`.
4. Build DeluQ before and after with the same compiler and compare them: `tests/sounds/compare.sh`. DeluQ's six synths must be the
   same to the byte. If they aren't, find out why and say so; don't write new expected sounds to make the check pass.
5. Merge the pull request with a merge commit.
