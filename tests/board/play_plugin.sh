#!/bin/bash
# Plays a preset through the built DeluQ.vst3 from outside, as a host does, at the board's own rate.
#   play_plugin.sh <trial_host> <DeluQ.vst3> <preset.XML> <notes.txt> <folder>
# Writes <folder>/plugin.raw and <folder>/latency.txt (samples); exit 1 if the size of the host's blocks changes the sound.
set -euo pipefail
host=$1; plugin=$2; preset=$3; notes=$4; out=$5
mkdir -p "$out"
# Two bars at 120 BPM and a second, as play_board.sh, and a little more for the latency
"$host" synth "$plugin" 44100 512 5.1 one "$preset" "$notes" "$out/plugin.raw" 2>"$out/plugin.log"
"$host" synth "$plugin" 44100 64,700,1,333 5.1 one "$preset" "$notes" "$out/uneven.raw" 2>>"$out/plugin.log"
cat "$out/plugin.log"
# Each ends with a whole block, so one is a little longer
bytes=$(wc -c "$out/plugin.raw" "$out/uneven.raw" | awk '{ print $1 }' | sort -n | head -1)
cmp -n "$bytes" "$out/plugin.raw" "$out/uneven.raw" || { echo "The host's blocks change the sound" >&2; exit 1; }
rm "$out/uneven.raw"
grep -o 'latency [0-9]* samples' "$out/plugin.log" | head -1 | cut -d' ' -f2 >"$out/latency.txt"
[ -s "$out/latency.txt" ]
