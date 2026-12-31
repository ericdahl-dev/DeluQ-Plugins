#!/bin/bash
# Compares two builds of DeluQ sample by sample, for a change that must not be heard, such as a merge from the shared code's repo:
# every preset that comes with it, with notes at uneven sample positions and blocks of uneven sizes, at 44.1, 48, 88.2 and 96 kHz;
# a synced arpeggiator with one preset of each synth; the latency that is reported; and sets saved by the first, read by the second.
# Both must be built by the same compiler: at rates other than 44.1 kHz the resampler's last bit depends on it.
#   tests/sounds/compare.sh <trial_host> <DeluQ.vst3 before> <DeluQ.vst3 after>    exit 1 if anything differs or is silent
set -euo pipefail
host=$1; before=$2; after=$3
here=$(cd "$(dirname "$0")" && pwd)
presets=$here/../../plugins/deluq/presets
out=$(mktemp -d)
trap 'rm -r "$out"' EXIT
blocks=512,64,700,1,333,100,1024,17
failed=0 same=0

# play <plugin> <rate> <seconds> <preset> <output>
play() { "$host" synth "$1" "$2" "$blocks" "$3" one "$4" "$here/uneven-notes.txt" "$5" 2>"$5.log" || { cat "$5.log"; exit 1; }; }
latency() { grep -o 'latency [0-9]* samples' "$1.log"; }
# judge <what>: before.raw against after.raw
judge() {
	if [ "$(LC_ALL=C tr -d '\0' <"$out/before.raw" | wc -c)" -lt 1000 ]; then echo "SILENT   $1"; failed=1; fi
	if ! cmp -s "$out/before.raw" "$out/after.raw"; then
		echo "DIFFERS  $1: $(cmp "$out/before.raw" "$out/after.raw" 2>&1 || true)"; failed=1
	else same=$((same + 1)); fi
}

for rate in 44100 48000 88200 96000; do
	for preset in "$presets"/*.XML; do
		play "$before" $rate 5 "$preset" "$out/before.raw"
		play "$after" $rate 5 "$preset" "$out/after.raw"
		judge "$(basename "$preset" .XML), $rate Hz"
	done
	echo "$rate Hz: $(latency "$out/before.raw") before, $(latency "$out/after.raw") after"
	[ "$(latency "$out/before.raw")" = "$(latency "$out/after.raw")" ] || failed=1
	for name in 'T17 SOUNDTRACK' 'A02 ACID' 'A01 FAT BASS' 'D02 SNARE' 'R01 KICK' 'M10 SOFT KEYS'; do
		sed -e 's|<defaultParams|<arpeggiator arpMode="arp" noteMode="up" syncLevel="7" numOctaves="2" />\n\t&\n\t\tarpeggiatorGate="0x00000000"|' \
			"$presets/$name.XML" >"$out/arp.XML"
		grep -q arpeggiatorGate "$out/arp.XML"
		play "$before" $rate 5 "$presets/$name.XML" "$out/plain.raw"
		for bpm in 97 120 173.3; do
			PT_BPM=$bpm play "$before" $rate 5 "$out/arp.XML" "$out/before.raw"
			PT_BPM=$bpm play "$after" $rate 5 "$out/arp.XML" "$out/after.raw"
			if cmp -s "$out/plain.raw" "$out/before.raw"; then echo "NO ARP   $name"; failed=1; fi
			judge "$name with an arpeggiator, $rate Hz, $bpm BPM"
		done
	done
done
for preset in "$presets"/*.XML; do
	name=$(basename "$preset" .XML)
	PT_SAVE=$out/saved play "$before" 44100 5 "$preset" "$out/before.raw"
	play "$after" 44100 5 "$out/saved" "$out/after.raw"
	judge "$name from a set saved before"
	PT_SAVE=$out/saved-after play "$after" 44100 5 "$preset" "$out/after.raw"
	cmp "$out/saved" "$out/saved-after" || { echo "DIFFERS  what a set saves with $name"; failed=1; }
done
echo "$same renders the same"
exit $failed
