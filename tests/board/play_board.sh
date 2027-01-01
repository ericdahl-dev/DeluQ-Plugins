#!/bin/sh
# Plays a song with the board's build of DeluQ, which runs here under qemu-user: cross-built for 32-bit ARM with the board's own
# toolchain and options (DeluQ's cross/). Runs in DeluQ's deluge-cross image, with a checkout of DeluQ as the current folder.
#   play_board.sh build                     builds deluq-bounce alone, as DeluQ's scripts/pc-suites.sh configures it
#   play_board.sh play <SONG.XML> <folder>  the song's one track as <folder>/track.wav; exit 1 if two renders of it differ
set -eu
build=deluge/build-armhf
case $1 in
build)
	cmake -C cross/board-build.cmake -S deluge/tests -B $build -G Ninja -DCMAKE_TOOLCHAIN_FILE="$PWD/cross/armhf.cmake" \
		-DDELUGE_HOST_AUDIO_ENGINE=ON -DDELUGE_HOST_MAIN_LOOP=ON -DDELUGE_HOST_DEBUG_INFO=-g1 \
		-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache
	ninja -C $build deluq-bounce
	ccache -s
	;;
play)
	song=$2 out=$3
	work=$(mktemp -d)
	trap 'rm -r "$work"' EXIT
	# The card that DeluQ's own bounce tests play from
	mkfs.fat -C -F 32 -n DELUGE "$work/card.img" 65536 >/dev/null
	mcopy -s -i "$work/card.img" deluge/tests/unit/headless/card/* ::
	mkdir -p "$out"
	for turn in 1 2; do
		# Two bars and a second more, as long as the plugin is played. Its own length would be as long as the clip
		$build/unit/bounce/deluq-bounce --card "$work/card.img" --song-file "$song" --tracks "$work/$turn" --bars 2 --tail 1
		ls -l "$work/$turn"
		set -- "$work/$turn"/*.WAV
		[ $# = 1 ] && [ -f "$1" ] || { echo "not one track, but $#" >&2; exit 1; }
		cp "$1" "$work/$turn.wav"
	done
	cmp "$work/1.wav" "$work/2.wav"
	cp "$work/1.wav" "$out/track.wav"
	;;
*) exit 2 ;;
esac
