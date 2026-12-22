#!/bin/sh
# Trace GPU interrupt functions while submitting jobs.
#   sudo sh tools/irqtrace.sh [irqtrace|irqreg]
# The load is started here, not by dtrace -c, which ran nothing.
name=${1:-irqtrace}
out=build/$name.txt
rm -f "$out"
dtrace -Z -s "tools/$name.d" -o "$out" &
d=$!
i=0
until grep -q READY "$out" 2>/dev/null; do
    kill -0 $d 2>/dev/null || { echo "dtrace exited before READY"; exit 1; }
    i=$((i+1)); [ $i -ge 60 ] && { echo "no READY after 60 s"; kill $d; exit 1; }
    sleep 1
done
echo "tracing, running load"
sh tools/irqload.sh | wc -l
echo "waiting for the trace to end"
[ "$name" = irqreg ] && echo ">>> now: Apple menu > Sleep, wait 15 s, wake the Mac <<<"
wait $d
grep '^C ' "$out"
