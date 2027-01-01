#!/bin/sh
# Builds DeluQ's deluq-bounce alone for the board: cross-built for 32-bit ARM with the board's own toolchain and options (DeluQ's
# cross/), configured as DeluQ's scripts/pc-suites.sh does. Runs in DeluQ's deluge-cross image, in a checkout of DeluQ.
#   build_board.sh <folder>   gets deluq-bounce and card.img, the card that DeluQ's own bounce tests play from
set -eu
build=deluge/build-armhf
cmake -C cross/board-build.cmake -S deluge/tests -B $build -G Ninja -DCMAKE_TOOLCHAIN_FILE="$PWD/cross/armhf.cmake" \
	-DDELUGE_HOST_AUDIO_ENGINE=ON -DDELUGE_HOST_MAIN_LOOP=ON -DDELUGE_HOST_DEBUG_INFO=-g1 \
	-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache
ninja -C $build deluq-bounce
ccache -s
cp $build/unit/bounce/deluq-bounce "$1/"
mkfs.fat -C -F 32 -n DELUGE "$1/card.img" 65536 >/dev/null
mcopy -s -i "$1/card.img" deluge/tests/unit/headless/card/* ::
