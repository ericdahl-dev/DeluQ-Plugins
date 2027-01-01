#!/bin/sh
# Builds DeluQ's deluq-bounce alone for the board: cross-built for 32-bit ARM with the board's own toolchain and options (DeluQ's
# cross/), configured as DeluQ's scripts/pc-suites.sh does. Runs in DeluQ's deluge-cross image, in a checkout of DeluQ.
#   build_board.sh <folder>   gets deluq-bounce, card.img, the card that DeluQ's own bounce tests play from, and deluq-bounce-window,
#                             which has room for 64 frames a render in place of 32 (see itself.py); the checkout is changed for that one
set -eu
build=deluge/build-armhf
cmake -C cross/board-build.cmake -S deluge/tests -B $build -G Ninja -DCMAKE_TOOLCHAIN_FILE="$PWD/cross/armhf.cmake" \
	-DDELUGE_HOST_AUDIO_ENGINE=ON -DDELUGE_HOST_MAIN_LOOP=ON -DDELUGE_HOST_DEBUG_INFO=-g1 \
	-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache
ninja -C $build deluq-bounce
cp $build/unit/bounce/deluq-bounce "$1/"
mkfs.fat -C -F 32 -n DELUGE "$1/card.img" 65536 >/dev/null
mcopy -s -i "$1/card.img" deluge/tests/unit/headless/card/* ::
room=deluge/tests/unit/firmware/host_audio_offline.h
grep -q 'kRoom = 32;' $room
sed -i 's/kRoom = 32;/kRoom = 64;/' $room
ninja -C $build deluq-bounce
ccache -s
cp $build/unit/bounce/deluq-bounce "$1/deluq-bounce-window"
if cmp -s "$1/deluq-bounce" "$1/deluq-bounce-window"; then echo "the other window changes nothing in the program" >&2; exit 1; fi
