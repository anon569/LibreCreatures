#!/bin/sh
# Runs the favourite places test (the Camera menu's commands and the removal
# of a place) against an original Creatures.exe (only read).  The code under
# test has no LC_FIX switch, so LC as shipped and LC built native must both
# match the original on every case.
#
#   tests/equivalence/run_places.sh <Creatures.exe> <cases> <build-dir>
# WINEPREFIX is used as set; a throwaway prefix is best.
set -e
exe=$1; cases=$2; out=$3
here=$(cd "$(dirname "$0")" && pwd)
src=$here/../../src/c1
export WINEDEBUG=-all
winexe=$(winepath -w "$exe")
status=0
for build in native fixed; do
    wine "$out/places_equivalence_$build.exe" "$winexe" "$cases" \
        > "$out/places-$build.txt" || status=1
    tail -1 "$out/places-$build.txt" | sed "s/^/$build: /"
done
grep '^covered' "$out/places-native.txt" || true
switches=$({ cat "$src/world/places.cpp"
             awk '/^void Document::go_to_favourite_place\(/,/^}/' "$src/application/document.cpp"
           } | grep -o 'LC_FIX([0-9]*)' | sort -u | tr '\n' ' ')
[ -z "$switches" ] || { echo "unexpected switches: $switches"; status=1; }
exit $status
