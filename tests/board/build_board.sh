#!/bin/sh
# Builds DeluQ's deluq-bounce alone for the board: cross-built for 32-bit ARM with the board's own toolchain and options (DeluQ's
# cross/), configured as DeluQ's scripts/pc-suites.sh does. Runs in DeluQ's deluge-cross image, in a checkout of DeluQ.
#   build_board.sh <folder>   gets deluq-bounce, card.img, the card that DeluQ's own bounce tests play from, and deluq-bounce-window,
#                             which cuts its renders as the board does when it is played (see itself.py); the checkout is changed
#                             for that one, and deluq-bounce-seeded, whose random numbers begin as the plugin's do and are drawn by the
#                             sound alone: for a sound that mixes in noise (play_board.sh)
set -eu
build=deluge/build-armhf
cmake -C cross/board-build.cmake -S deluge/tests -B $build -G Ninja -DCMAKE_TOOLCHAIN_FILE="$PWD/cross/armhf.cmake" \
	-DDELUGE_HOST_AUDIO_ENGINE=ON -DDELUGE_HOST_MAIN_LOOP=ON -DDELUGE_HOST_DEBUG_INFO=-g1 \
	-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache
ninja -C $build deluq-bounce
cp $build/unit/bounce/deluq-bounce "$1/"
mkfs.fat -C -F 32 -n DELUGE "$1/card.img" 65536 >/dev/null
mcopy -s -i "$1/card.img" deluge/tests/unit/headless/card/* ::
# The sound card takes a period of 32 frames at a time (codec_ring.cpp), so there is room up to a multiple of 32, not for 32 from anywhere
offline=deluge/tests/unit/firmware/host_audio_offline.cpp
cp $offline offline.before
sed -i 's/^\tdmaFrame = (takenTo + room) & (kRing - 1);$/\tdmaFrame = (takenTo + room) \& (kRing - 1) \& (remaining < 32 ? ~0u : ~31u);/' $offline
[ "$(grep -c 'remaining < 32' $offline)" = 2 ]
ninja -C $build deluq-bounce
cp $build/unit/bounce/deluq-bounce "$1/deluq-bounce-window"
if cmp -s "$1/deluq-bounce" "$1/deluq-bounce-window"; then echo "the other window changes nothing in the program" >&2; exit 1; fi
# A new song seeds from a clock, and the sound card's output, which isn't the track that is compared, draws a number for each sample
mv offline.before $offline
sed -i 's/^\tjcong = \*TCNT.*;$/\tjcong = 380116160;/' deluge/src/deluge/util/functions.cpp
grep -q 'jcong = 380116160;' deluge/src/deluge/util/functions.cpp
sed -i 's/ + (int64_t)getNoise();$/;/' deluge/src/deluge/processing/engines/audio_engine.cpp
if grep -q getNoise deluge/src/deluge/processing/engines/audio_engine.cpp; then exit 1; fi
ninja -C $build deluq-bounce
ccache -s
cp $build/unit/bounce/deluq-bounce "$1/deluq-bounce-seeded"
