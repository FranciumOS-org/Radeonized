#!/bin/sh
# Trace GPU interrupt functions while submitting jobs.  sudo sh tools/irqtrace.sh
# dtrace -c splits on spaces and ignores quotes, so the load is its own script.
exec dtrace -Z -s tools/irqtrace.d -o build/irqtrace.txt -c "/bin/sh tools/irqload.sh"
