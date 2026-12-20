#!/bin/sh
# Turn files into a C table of the read-only ROM: drive, for the desktop
# build (the Pico build does the same with firmware/main/pico/romfs.cmake).
#   tools/mkromfs.sh out.c file.bas...
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
out=$1
shift
tmp=$out.tmp
{
    echo '/* generated from rom-drive/demos by tools/mkromfs.sh */'
    echo '#include <stddef.h>'
    echo '#include "romfs.h"'
    echo
    i=0
    for f in "$@"; do
        printf 'static const char file%d[] = {' "$i"
        od -An -v -tx1 "$f" | tr -s ' \n' '  ' | sed 's/ *\([0-9a-f][0-9a-f]\)/0x\1,/g'
        echo '0};'
        i=$((i + 1))
    done
    echo
    echo 'const RomFile rom_files[] = {'
    i=0
    for f in "$@"; do
        printf '    {"%s", file%d, %d},\n' "$(basename "$f")" "$i" "$(wc -c < "$f" | tr -d ' ')"
        i=$((i + 1))
    done
    echo '    {NULL, NULL, 0},'
    echo '};'
} > "$tmp"
mv "$tmp" "$out"
