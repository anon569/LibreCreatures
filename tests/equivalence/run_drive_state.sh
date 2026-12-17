#!/bin/sh
# Runs the drive state equivalence test (Creature::UpdateDriveThresholdState) against an
# original Creatures.exe (only read), and attributes LC's differences to
# docs/original-bugs.md rows.
#
#   tests/equivalence/run_drive_state.sh <Creatures.exe> <cases> <build-dir>
# WINEPREFIX is used as set; a throwaway prefix is best.
set -e
exe=$1; cases=$2; out=$3
here=$(cd "$(dirname "$0")" && pwd)
export WINEDEBUG=-all
winexe=$(winepath -w "$exe")
status=0
wine "$out/drive_state_equivalence_native.exe" "$winexe" -cases "$cases" \
    > "$out/drive_state-native.txt" || status=1
tail -2 "$out/drive_state-native.txt"
for build in fixed row88; do
    wine "$out/drive_state_equivalence_$build.exe" "$winexe" -cases "$cases" \
        > "$out/drive_state-$build.txt"
    tail -1 "$out/drive_state-$build.txt" | sed "s/^/$build: /"
done
# The native build matches on every case, so each difference of LC as
# shipped comes from a switch in update_drive_threshold_state; row 88 is
# the only one, and it must only turn the original's state 2 into 3.
grep '^case ' "$out/drive_state-fixed.txt" > "$out/drive_state-fixed.cases" || true
grep '^case ' "$out/drive_state-row88.txt" > "$out/drive_state-row88.cases" || true
if cmp -s "$out/drive_state-fixed.cases" "$out/drive_state-row88.cases"; then
    echo "LC as shipped: every differing case is row 88's"
else
    echo "LC as shipped: differing cases not explained by row 88"; status=1
fi
other=$(grep -vc 'drive state: native state 2 .* lc state 3 ' "$out/drive_state-fixed.cases" || true)
[ "$other" = 0 ] || { echo "row 88: $other differences other than state 2 shown as 3"; status=1; }
switches=$(awk '/^void Creature::update_drive_threshold_state\(/,/^}/' "$here/../../src/c1/creatures/creature.cpp" |
           grep -o 'LC_FIX([0-9]*)' | sort -u | tr '\n' ' ')
[ "$switches" = "LC_FIX(88) " ] || { echo "unexpected switches in update_drive_threshold_state: $switches"; status=1; }
exit $status
