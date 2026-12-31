#!/bin/sh
# Runs the test of what shows the selected creature (a selection, and the
# naming of a creature by a kit) against an original Creatures.exe (only
# read).  The code under test has no LC_FIX switch, so LC as shipped and LC
# built native must both match the original on every case.
#
#   tests/equivalence/run_selection.sh <Creatures.exe> <cases> <build-dir>
# WINEPREFIX is used as set; a throwaway prefix is best.
set -e
exe=$1; cases=$2; out=$3
here=$(cd "$(dirname "$0")" && pwd)
src=$here/../../src/c1
export WINEDEBUG=-all
winexe=$(winepath -w "$exe")
status=0
for build in native fixed; do
    wine "$out/selection_equivalence_$build.exe" "$winexe" "$cases" \
        > "$out/selection-$build.txt" || status=1
    tail -1 "$out/selection-$build.txt" | sed "s/^/$build: /"
done
tail -2 "$out/selection-native.txt" | head -1
switches=$({ awk '/^void apply_selected_creature\(/,/^}/' "$src/application/application.cpp"
             awk '/^void write_creature_history\(/,/^}/' "$src/application/application.cpp"
             awk '/^void return_viewport_navigation_to_selected_creature\(/,/^}/' "$src/ui/views.cpp"
             awk '/^void update_eye_view_title\(/,/^}/' "$src/ui/eye_view.cpp"
             cat "$src/ui/main_window.cpp"
           } | grep -o 'LC_FIX([0-9]*)' | sort -u | tr '\n' ' ')
[ -z "$switches" ] || { echo "unexpected switches: $switches"; status=1; }
exit $status
