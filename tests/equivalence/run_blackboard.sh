#!/bin/sh
# Runs the blackboard test, its words, values, display and edit mode,
# against an original Creatures.exe (only read), and attributes LC's
# differences to docs/original-bugs.md rows.
#
#   tests/equivalence/run_blackboard.sh <Creatures.exe> <cases> <build-dir>
# WINEPREFIX is used as set; a throwaway prefix is best.
set -e
exe=$1; cases=$2; out=$3
here=$(cd "$(dirname "$0")" && pwd)
src=$here/../../src/c1
export WINEDEBUG=-all
winexe=$(winepath -w "$exe")
status=0
wine "$out/blackboard_equivalence_native.exe" "$winexe" "$cases" \
    > "$out/blackboard-native.txt" || status=1
tail -2 "$out/blackboard-native.txt"
for build in fixed rows; do
    wine "$out/blackboard_equivalence_$build.exe" "$winexe" "$cases" > "$out/blackboard-$build.txt" || true
    tail -1 "$out/blackboard-$build.txt" | sed "s/^/$build: /"
done
# The native build matches on every case, so each difference of LC as
# shipped comes from a switch in the code under test: row 96, which the rows
# build fixes alone.
grep -o '^case [0-9]*' "$out/blackboard-fixed.txt" > "$out/blackboard-fixed.cases" || true
grep -o '^case [0-9]*' "$out/blackboard-rows.txt" > "$out/blackboard-rows.cases" || true
if cmp -s "$out/blackboard-fixed.cases" "$out/blackboard-rows.cases"; then
    echo "LC as shipped: every differing case is explained by row 96"
else
    echo "LC as shipped: differing cases not explained by row 96"; status=1
fi
switches=$(for f in initialize_state redraw_display set_edit_mode set_current_word_text; do
               awk "/^[A-Za-z:0-9_ ]+Blackboard::$f\\(/,/^}/" "$src/brain/blackboard.cpp"
           done | grep -o 'LC_FIX([0-9]*)' | sort -u | tr '\n' ' ')
[ "$switches" = "LC_FIX(96) " ] || { echo "unexpected switches: $switches"; status=1; }
exit $status
