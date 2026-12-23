#!/bin/sh
# Runs the world view's scroll-bar equivalence test against an original
# Creatures.exe (only read): the start of the scroll half-extents, OnHScroll,
# OnVScroll and the world-size switch.  No LibreFixes row switches these
# functions, so LC native and LC as shipped must both match every case.
#
#   tests/equivalence/run_scroll.sh <Creatures.exe> <cases> <build-dir>
# WINEPREFIX is used as set; a throwaway prefix is best.
set -e
exe=$1; cases=$2; out=$3
here=$(cd "$(dirname "$0")" && pwd)
src=$here/../../src/c1
export WINEDEBUG=-all
winexe=$(winepath -w "$exe")
status=0
for build in native fixed; do
    wine "$out/scroll_equivalence_$build.exe" "$winexe" -cases "$cases" \
        > "$out/scroll-$build.txt" || status=1
    head -1 "$out/scroll-$build.txt" | sed "s/^/$build: /"
    tail -1 "$out/scroll-$build.txt" | sed "s/^/$build: /"
done
switches=$(for f in initialize_view on_horizontal_scroll on_vertical_scroll \
                    toggle_infinite_scroll_world_size set_viewport_navigation_mode; do
               awk "/^void $f\\(/,/^}/" "$src/ui/views.cpp"
           done | grep -o 'LC_FIX([0-9]*)' | sort -u | tr '\n' ' ')
[ -z "$switches" ] || { echo "unexpected switches: $switches"; status=1; }
exit $status
