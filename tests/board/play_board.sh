#!/bin/sh
# Plays songs with the board's build of DeluQ (build_board.sh), which runs here under qemu-user. Runs in DeluQ's deluge-cross image.
#   play_board.sh <folder from build_board.sh> <folder with songs, *.XML> <folder for the renders>
# A song becomes <name>.wav, the sound of its first track, and <name>.log. A song that gives no sound has no .wav, which the
# comparison reports. For itself.py, <name>+again.wav is the same once more and <name>+window.wav is the same song cut into
# other renders. <name>+later.XML is a song of its own. deluge-24dB is played by deluq-bounce-seeded.
set -eu
if [ "${4:-}" = one ]; then
	name=$(basename "$2" .XML)
	work=$(mktemp -d)
	trap 'rm -r "$work"' EXIT
	# play <program> <folder>: two bars and a second more, as long as the plugin is played. Its own length would be as long as the clip
	play() {
		"$program/$1" --card "$program/card.img" --song-file "$song" --tracks "$work/$2" --bars 2 --tail 1 --temp "$work" >>"$log" 2>&1
	}
	program=$1 song=$2 log=$3/$name.log
	bounce=deluq-bounce
	case $name in deluge-24dB) bounce=$bounce-seeded ;; esac
	play $bounce 1 || exit 0
	mv "$work/1/01 BOARD.WAV" "$3/$name.wav"
	case $name in *+later) exit 0 ;; esac
	play $bounce 2 || exit 0
	mv "$work/2/01 BOARD.WAV" "$3/$name+again.wav"
	[ $bounce = deluq-bounce ] || exit 0
	play deluq-bounce-window 3 || exit 0
	mv "$work/3/01 BOARD.WAV" "$3/$name+window.wav"
	exit 0
fi
mkdir -p "$3"
find "$2" -name '*.XML' -print0 | xargs -0 -P "$(nproc)" -I {} sh "$0" "$1" {} "$3" one
echo "$(find "$3" -name '*.wav' ! -name '*+window.wav' ! -name '*+again.wav' | wc -l) of $(find "$2" -name '*.XML' | wc -l) songs rendered"
