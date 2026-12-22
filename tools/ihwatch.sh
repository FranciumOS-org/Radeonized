#!/bin/sh
# 3bnd-ft: sudo sh tools/ihwatch.sh dry|on - turns the interrupt ring on in that
# mode, makes GPU work and shows what the GPU wrote.  dry is turned off again.
cd "$(dirname "$0")/.." || exit 1
mode=$1
case $mode in dry|on) ;; *) echo "usage: ihwatch.sh dry|on"; exit 2;; esac
out=build/ihwatch-$mode.txt
trace=build/ihwatch-$mode.dtrace
rm -f "$out" "$trace"
# Not dtrace -c: it splits the command on spaces, so a quoted sh -c never runs.
dtrace -s tools/ihwatch.d -o "$trace" &
d=$!
i=0
until grep -q READY "$trace" 2>/dev/null; do
    kill -0 $d 2>/dev/null || { echo "dtrace exited before READY"; exit 1; }
    i=$((i+1)); [ $i -ge 60 ] && { echo "no READY after 60 s"; kill $d; exit 1; }
    sleep 1
done
{
    build/out/irqtry on >/dev/null
    build/out/ihring "$mode"
    env -u DYLD_INSERT_LIBRARIES build/gapload
    env -u DYLD_INSERT_LIBRARIES build/gapload
    sleep 5
    build/out/ihring state
    [ "$mode" = dry ] && build/out/ihring off
    sleep 2
} 2>&1 | tee "$out"
kill -TERM $d; wait $d
echo "-- dtrace" | tee -a "$out"
tee -a "$out" < "$trace"
