#!/bin/sh
# Trace GPU interrupt functions for 8 s while submitting jobs.  sudo sh tools/irqtrace.sh
exec dtrace -Z -s tools/irqtrace.d -o build/irqtrace.txt \
    -c "/bin/sh -c 'i=0; while [ \$i -lt 20 ]; do build/gapload >/dev/null; i=\$((i+1)); done'"
