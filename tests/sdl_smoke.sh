#!/bin/sh
# Start the SDL emulator with no window or sound, type a program, and check
# what appears on its screen.
# SPDX-License-Identifier: GPL-3.0-or-later
BIN=${1:-build/natebit-sdl}
out=$(SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy "$BIN" --echo --frames 90 \
    --type '10 FOR I = 1 TO 3\n20 PRINT "HI"; I\n30 NEXT\nRUN\nPLAY "T200 L16 C E G"\nPRINT JOY(1)\n' 2>&1)
want='HI 1 
HI 2 
HI 3 
READY.
PLAY "T200 L16 C E G"
READY.
PRINT JOY(1)
 0 
READY.'
case "$out" in
*"$want"*) echo "SDL smoke test passed" ;;
*) echo "SDL smoke test FAILED. Output was:"; echo "$out"; exit 1 ;;
esac
