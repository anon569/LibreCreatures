#!/bin/sh
# Runs the status bar test (CEventBar::UpdateStatusPanes, CEventBar's
# DefWindowProc, the pane layout, and CEventBar::RefreshObjectDisplayPanes)
# against an original Creatures.exe (only read), with the install's MFC for
# its CStrings.  The code under test has no LC_FIX switch, so LC as shipped
# and LC built native must both match the original on every case.
#
#   tests/equivalence/run_status_bar.sh <Creatures.exe> <cases> <build-dir> <install-dir>
# WINEPREFIX is used as set; a throwaway prefix is best.
set -e
exe=$1; cases=$2; out=$3; install=$4
here=$(cd "$(dirname "$0")" && pwd)
src=$here/../../src/c1
export WINEDEBUG=-all
winexe=$(winepath -w "$exe")
wininstall=$(winepath -w "$install")
status=0
for build in native fixed; do
    wine "$out/status_bar_equivalence_$build.exe" "$winexe" "$wininstall" "$cases" \
        > "$out/status-bar-$build.txt" || status=1
    tail -1 "$out/status-bar-$build.txt" | sed "s/^/$build: /"
done
grep '^covered' "$out/status-bar-native.txt" || true
tested='update_status_panes|window_proc|refresh_object_display_panes|update_object_display_panes'
switches=$(awk "/^void EventBar::($tested)\\(/,/^}/" "$src/ui/event_bar.cpp" |
           grep -o 'LC_FIX([0-9]*)' | sort -u | tr '\n' ' ')
[ -z "$switches" ] || { echo "unexpected switches: $switches"; status=1; }
exit $status
