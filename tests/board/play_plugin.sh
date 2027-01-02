#!/bin/bash
# Plays presets through the built DeluQ.vst3 from outside, as a host does, at the board's own rate.
#   play_plugin.sh <trial_host> <DeluQ.vst3> <DelugeSynthForTests.vst3> <folder with sounds: <name>.preset and <name>.notes> <folder for the renders>
# DeluQ has no Deluge synths yet: it refuses such a preset without a word to the host, and plays on what it had. Those go through a plugin
# made for tests (../deluge_synth), which has the same shell and engine.
# A sound becomes <name>.raw and <name>.log. Each is played twice; exit 1 if the size of the host's blocks changes one.
set -euo pipefail
host=$1 plugin=$2 sounds=$4 out=$5
if [ "${6:-}" ]; then
	name=$6
	grep -q hostedEngine "$sounds/$name.preset" || plugin=$3
	raw=$out/$name
	if [ -e "$sounds/$name.bpm" ]; then PT_BPM=$(cat "$sounds/$name.bpm"); export PT_BPM; fi
	# Two bars at 120 BPM and a second, as play_board.sh, and a little more for the latency
	"$host" synth "$plugin" 44100 512 5.1 one "$sounds/$name.preset" "$sounds/$name.notes" "$raw.raw" 2>"$raw.log"
	"$host" synth "$plugin" 44100 64,700,1,333 5.1 one "$sounds/$name.preset" "$sounds/$name.notes" "$raw.uneven" 2>>"$raw.log"
	# Each ends with a whole block, so one is a little longer
	bytes=$(wc -c "$raw.raw" "$raw.uneven" | awk '{ print $1 }' | sort -n | head -1)
	cmp <(head -c "$bytes" "$raw.raw") <(head -c "$bytes" "$raw.uneven") || { echo "The host's blocks change $name" >&2; exit 1; }
	rm "$raw.uneven"
	exit 0
fi
mkdir -p "$out"
find "$sounds" -name '*.preset' -exec basename {} .preset \; | sort | xargs -P "$(nproc)" -I {} "$0" "$@" {}
# A preset that is refused leaves the plugin's first sound, which would be compared as if it were this one
for two in "A02_ACID acid-volume" "plain-plain plain-volume"; do
	read -r one other <<<"$two"
	if cmp -s "$out/$one.raw" "$out/$other.raw"; then
		echo "$other sounds as $one does: was it refused?" >&2
		exit 1
	fi
done
echo "$(find "$out" -name '*.raw' | wc -l) sounds played"
