#!/bin/sh
# Runs the world view's equivalence test (the middle-button drag, and the
# camera commands of CAOS) against an original Creatures.exe (only read), and
# attributes LC's differences to docs/original-bugs.md rows.  The camera
# commands have no row: every build must match on them.
#
#   tests/equivalence/run_view.sh <Creatures.exe> <cases> <build-dir>
# WINEPREFIX is used as set; a throwaway prefix is best.
set -e
exe=$1; cases=$2; out=$3
here=$(cd "$(dirname "$0")" && pwd)
src=$here/../../src/c1
export WINEDEBUG=-all
winexe=$(winepath -w "$exe")
status=0
wine "$out/view_equivalence_native.exe" "$winexe" -cases "$cases" \
    > "$out/view-native.txt" || status=1
tail -3 "$out/view-native.txt"
for build in fixed rows; do
    wine "$out/view_equivalence_$build.exe" "$winexe" -cases "$cases" > "$out/view-$build.txt" || status=1
    grep '^script camera: ' "$out/view-$build.txt" | sed "s/^/$build: /"
    tail -1 "$out/view-$build.txt" | sed "s/^/$build: /"
done
# The native build matches on every case, so each difference of LC as
# shipped comes from a switch in the code under test: row 94, which the
# rows build fixes alone.
grep -o '^case [0-9]*' "$out/view-fixed.txt" > "$out/view-fixed.cases"
grep -o '^case [0-9]*' "$out/view-rows.txt" > "$out/view-rows.cases"
if cmp -s "$out/view-fixed.cases" "$out/view-rows.cases"; then
    echo "LC as shipped: every differing case is explained by row 94"
else
    echo "LC as shipped: differing cases not explained by row 94"; status=1
fi
switches=$(for f in begin_drag_resize on_mouse_button_release on_mouse_move \
                    set_viewport_navigation_mode; do
               awk "/^void $f\\(/,/^}/" "$src/ui/views.cpp"
           done | grep -o 'LC_FIX([0-9]*)' | sort -u | tr '\n' ' ')
[ "$switches" = "LC_FIX(94) " ] || { echo "unexpected switches: $switches"; status=1; }
exit $status
