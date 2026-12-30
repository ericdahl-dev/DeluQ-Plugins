#!/bin/bash
# Plays each preset in tests/sounds/presets through the built plugin, from outside as a DAW does, and compares every sample with
# tests/sounds/expected.txt. All machines must give the same bytes.
#   tests/sounds/check.sh <build folder>        compares; exit 1 if any sound differs or is silent
#   tests/sounds/check.sh <build folder> write  prints the lines of a new expected.txt instead
set -euo pipefail
build=$1; mode=${2:-check}
here=$(cd "$(dirname "$0")" && pwd)
plugin=$(find "$build/plugins/deluge_synth" -name 'DelugeSynth.vst3' -type d | head -1)
out=$(mktemp -d)
trap 'rm -r "$out"' EXIT
sum() { if command -v sha256sum >/dev/null; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1; }
failed=0
for preset in "$here"/presets/*.XML; do
	name=$(basename "$preset" .XML)
	"$build/tests/trial_host" synth "$plugin" 44100 512 8 one "$preset" "$here/notes.txt" "$out/a.raw" >"$out/log" 2>&1 || { cat "$out/log"; exit 1; }
	if [ -z "$(head -c 400000 "$out/a.raw" | tr -d '\0' | head -c 1 | od -An -tx1)" ]; then echo "SILENT   $name"; failed=1; fi
	got=$(sum "$out/a.raw")
	if [ "$mode" = write ]; then echo "$got $name"; continue; fi
	want=$(grep -F " $name" "$here/expected.txt" | cut -d' ' -f1 || true)
	if [ "$got" = "$want" ]; then echo "same     $name"; else echo "DIFFERS  $name: $got"; failed=1; fi
done
exit $failed
