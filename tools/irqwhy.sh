#!/bin/sh
# Ask for the ring interrupts again while tracing why it is refused.
#   sudo sh tools/irqwhy.sh
cd "$(dirname "$0")/.." || exit 1
out=build/irqwhy.txt
rm -f "$out"
dtrace -Z -s tools/irqwhy.d -o "$out" &
d=$!
i=0
until grep -q READY "$out" 2>/dev/null; do
    kill -0 $d 2>/dev/null || { echo "dtrace exited before READY"; exit 1; }
    i=$((i+1)); [ $i -ge 60 ] && { echo "no READY after 60 s"; kill $d; exit 1; }
    sleep 1
done
build/out/irqtry on >/dev/null
wait $d
cat "$out"
