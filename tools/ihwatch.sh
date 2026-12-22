#!/bin/sh
# 3bnd-ft: sudo sh tools/ihwatch.sh dry|on - turns the interrupt ring on in that
# mode, makes GPU work and shows what the GPU wrote.  dry is turned off again.
cd "$(dirname "$0")/.." || exit 1
mode=$1
case $mode in dry|on) ;; *) echo "usage: ihwatch.sh dry|on"; exit 2;; esac
build/out/irqtry on >/dev/null
dtrace -s tools/ihwatch.d -c "sh -c 'sleep 1; build/out/ihring $mode; build/gapload; build/gapload; sleep 5; build/out/ihring state'" \
    2>&1 | tee build/ihwatch-$mode.txt
[ "$mode" = dry ] && build/out/ihring off
