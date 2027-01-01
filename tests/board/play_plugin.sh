#!/bin/bash
# Plays presets through the built DeluQ.vst3 from outside, as a host does, at the board's own rate.
#   play_plugin.sh <trial_host> <DeluQ.vst3> <folder with sounds: <name>.preset and <name>.notes> <folder for the renders>
# A sound becomes <name>.raw and <name>.log. Each is played twice; exit 1 if the size of the host's blocks changes one.
set -euo pipefail
host=$1 plugin=$2 sounds=$3 out=$4
if [ "${5:-}" ]; then
	name=$5
	raw=$out/$name
	case $name in *-neverrests) export PROOF_NEVER_RESTS=1 ;; esac
	# Two bars at 120 BPM and a second, as play_board.sh, and a little more for the latency
	"$host" synth "$plugin" 44100 512 5.1 one "$sounds/$name.preset" "$sounds/$name.notes" "$raw.raw" 2>"$raw.log"
	"$host" synth "$plugin" 44100 64,700,1,333 5.1 one "$sounds/$name.preset" "$sounds/$name.notes" "$raw.uneven" 2>>"$raw.log"
	# Each ends with a whole block, so one is a little longer
	bytes=$(wc -c "$raw.raw" "$raw.uneven" | awk '{ print $1 }' | sort -n | head -1)
	cmp -n "$bytes" "$raw.raw" "$raw.uneven" || { echo "The host's blocks change $name" >&2; exit 1; }
	rm "$raw.uneven"
	exit 0
fi
mkdir -p "$out"
find "$sounds" -name '*.preset' -exec basename {} .preset \; | sort | xargs -P "$(nproc)" -I {} "$0" "$@" {}
echo "$(find "$out" -name '*.raw' | wc -l) sounds played"
