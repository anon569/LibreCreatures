#!/bin/sh
# Runs the equivalence test of the body sprite files made again at a world's
# load (Skeleton::ValidateBodySprites) against an original Creatures.exe (only
# read).
#
#   tests/equivalence/run_body_sprites.sh <Creatures.exe> <cases> <build-dir>
# WINEPREFIX is used as set; a throwaway prefix is best.
set -e
exe=$1; cases=$2; out=$3
here=$(cd "$(dirname "$0")" && pwd)
export WINEDEBUG=-all
winexe=$(winepath -w "$exe")
status=0
for build in native fixed; do
    wine "$out/body_sprites_equivalence_$build.exe" "$winexe" -cases "$cases" \
        > "$out/body_sprites-$build.txt" || status=1
    tail -1 "$out/body_sprites-$build.txt" | sed "s/^/$build: /"
done
grep '^on a cleared stack' "$out/body_sprites-native.txt"
# Row 16 is the missing file, which this test does not generate.
switches=$(awk '/^bool Skeleton::body_sprites_are_rebuilt_at_load\(/,/^}/' "$here/../../src/c1/creatures/skeleton.cpp" |
           grep -o 'LC_FIX([0-9]*)' | sort -u | tr '\n' ' ')
[ "$switches" = "LC_FIX(16) " ] || { echo "unexpected switches: $switches"; status=1; }
exit $status
