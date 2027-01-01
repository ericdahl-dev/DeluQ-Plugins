#!/bin/sh
# Plays songs with the board's build of DeluQ (build_board.sh), which runs here under qemu-user. Runs in DeluQ's deluge-cross image.
#   play_board.sh <folder with deluq-bounce and card.img> <folder with songs, *.XML> <folder for the renders>
# A song becomes <name>.wav, the sound of its first track, and <name>.log. Each is rendered twice: where the two differ there
# is a <name>.unsteady as well. A song that gives no sound has no .wav, which the comparison reports.
set -eu
if [ "${4:-}" = one ]; then
	name=$(basename "$2" .XML)
	case $name in *-neverrests) export PROOF_NEVER_RESTS=1 ;; esac
	work=$(mktemp -d)
	trap 'rm -r "$work"' EXIT
	for turn in 1 2; do
		# Two bars and a second more, as long as the plugin is played. Its own length would be as long as the clip
		"$1/deluq-bounce" --card "$1/card.img" --song-file "$2" --tracks "$work/$turn" --bars 2 --tail 1 --temp "$work" \
			>>"$3/$name.log" 2>&1 || exit 0
	done
	cmp "$work/1/01 BOARD.WAV" "$work/2/01 BOARD.WAV" >>"$3/$name.log" 2>&1 || : >"$3/$name.unsteady"
	mv "$work/1/01 BOARD.WAV" "$3/$name.wav"
	exit 0
fi
mkdir -p "$3"
find "$2" -name '*.XML' -print0 | xargs -0 -P "$(nproc)" -I {} sh "$0" "$1" {} "$3" one
echo "$(find "$3" -name '*.wav' | wc -l) of $(find "$2" -name '*.XML' | wc -l) songs rendered"
