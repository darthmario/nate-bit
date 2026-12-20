#!/bin/sh
# Run the Nate-bit BASIC test battery.
#
#   tests/basic/NAME.bas  a program; NAME.out is its expected output and
#                         NAME.in, if present, is typed in for INPUT
#   tests/repl/NAME.in    lines typed at the READY prompt; NAME.out expected.
#                         Each starts in an empty folder, its SD card.
#
# SPDX-License-Identifier: GPL-3.0-or-later
NATEBIT=${1:-build/natebit}
NATEBIT=$(cd "$(dirname "$NATEBIT")" && pwd)/$(basename "$NATEBIT")
DIR=$(cd "$(dirname "$0")" && pwd)
pass=0
fail=0
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

check() {
    name=$1
    expected=$2
    if diff -u "$expected" "$tmp/out" > "$tmp/diff"; then
        pass=$((pass + 1))
    else
        fail=$((fail + 1))
        echo "FAIL $name"
        cat "$tmp/diff"
    fi
}

for f in "$DIR"/basic/*.bas "$DIR"/compat/*/*.bas; do
    [ -f "$f" ] || continue
    base=${f%.bas}
    [ -f "$base.out" ] || continue
    input=/dev/null
    [ -f "$base.in" ] && input=$base.in
    "$NATEBIT" "$f" < "$input" > "$tmp/out" 2>&1
    check "${f#$DIR/}" "$base.out"
done

for f in "$DIR"/repl/*.in; do
    [ -f "$f" ] || continue
    base=${f%.in}
    sd="$tmp/sd-$(basename "$base")"
    mkdir "$sd"
    # the free space on the SD card changes, so leave it out
    (cd "$sd" && "$NATEBIT" < "$f" 2>&1 | sed 's/programs*, [0-9]* [KMG]B free$/programs, N free/' > "$tmp/out")
    check "${f#$DIR/}" "$base.out"
done

echo "$pass passed, $fail failed"
[ "$fail" -eq 0 ]
