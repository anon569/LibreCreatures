#!/bin/sh
# Runs the death equivalence test (Creature::Die) against an original
# Creatures.exe (only read).
# The code under test has no switch of docs/original-bugs.md, so LC native
# and LC as shipped must both match on every case.
#
#   tests/equivalence/run_die.sh <Creatures.exe> <cases> <build-dir>
# WINEPREFIX is used as set; a throwaway prefix is best.
set -e
exe=$1; cases=$2; out=$3
here=$(cd "$(dirname "$0")" && pwd)
export WINEDEBUG=-all
winexe=$(winepath -w "$exe")
status=0
for build in native fixed; do
    wine "$out/die_equivalence_$build.exe" "$winexe" -cases "$cases" > "$out/die-$build.txt" || status=1
    tail -1 "$out/die-$build.txt" | sed "s/^/$build: /"
done
switches=$(awk '/^void Creature::die\(/,/^}/' "$here/../../src/c1/creatures/creature.cpp" |
           grep -o 'LC_FIX([0-9]*)' | sort -u | tr '\n' ' ')
[ -z "$switches" ] || { echo "unexpected switches in die: $switches"; status=1; }
exit $status
