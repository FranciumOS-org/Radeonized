#!/bin/sh
# The load irqtrace.sh runs: 20 bursts of GPU jobs.
i=0
while [ $i -lt 20 ]; do
    build/gapload | grep "all done"
    i=$((i+1))
done
