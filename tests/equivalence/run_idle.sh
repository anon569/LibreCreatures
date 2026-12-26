#!/bin/sh
# Runs the idle cycle's equivalence test (SFCApp::OnIdle) against an original
# Creatures.exe (only read).
#
#   tests/equivalence/run_idle.sh <Creatures.exe> <cases> <build-dir>
# WINEPREFIX is used as set; a throwaway prefix is best.
set -e
exe=$1; cases=$2; out=$3
here=$(cd "$(dirname "$0")" && pwd)
export WINEDEBUG=-all
winexe=$(winepath -w "$exe")
status=0
for build in native fixed row114; do
    wine "$out/idle_equivalence_$build.exe" "$winexe" -cases "$cases" \
        > "$out/idle-$build.txt" || status=1
    tail -4 "$out/idle-$build.txt" | sed "s/^/$build: /"
done
# The native build polls as the original does.  LC as shipped sleeps, and
# keeps the original's numbers all the same; that is row 114's doing, which
# its build fixes alone.
if cmp -s "$out/idle-fixed.txt" "$out/idle-row114.txt"; then
    echo "LC as shipped: sleeps as with row 114 alone"
else
    echo "LC as shipped: not as with row 114 alone"; status=1
fi
switches=$(for f in update_idle_cadence time_polled_cycles sleep_through_idle_cycles run_idle_cycle; do
               awk "/^void $f\\(/,/^}/" "$here/../../src/c1/application/application.cpp"
           done | grep -o 'LC_FIX([0-9]*)' | sort -u | tr '\n' ' ')
[ "$switches" = "LC_FIX(114) " ] || { echo "unexpected switches: $switches"; status=1; }
exit $status
