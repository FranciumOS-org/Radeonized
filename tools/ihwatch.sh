#!/bin/sh
# 3bnd-ft: sudo sh tools/ihwatch.sh dry|trial|norearm|reg - turns the interrupt ring on, makes
# GPU work and turns it off.  dry: interrupt off.  dry and reg: dtrace counts the ring entries and calls.
# trial: interrupt on, the plugin cuts it off within 5 s; its counters and NVRAM
# rbgpu-ih say what happened.  norearm: the trial without RPTR_REARM.
# reg: the trial with Apple's handler reading WPTR from the chip.
cd "$(dirname "$0")/.." || exit 1
mode=$1
case $mode in dry|trial|norearm|reg) ;; *) echo "usage: ihwatch.sh dry|trial|norearm|reg"; exit 2;; esac
out=build/ihwatch-$mode.txt
trace=build/ihwatch-$mode.dtrace
rm -f "$out" "$trace"
if [ $mode = dry ] || [ $mode = reg ]; then
    # Not dtrace -c: it splits the command on spaces, so a quoted sh -c never runs.
    dtrace -s tools/ihwatch.d -o "$trace" &
    d=$!
    i=0
    until grep -q READY "$trace" 2>/dev/null; do
        kill -0 $d 2>/dev/null || { echo "dtrace exited before READY"; exit 1; }
        i=$((i+1)); [ $i -ge 60 ] && { echo "no READY after 60 s"; kill $d; exit 1; }
        sleep 1
    done
fi
sync
{
    build/out/irqtry off >/dev/null
    build/out/ihring "$mode"
    build/out/irqtry on    # after the ring opens: its enable writes pass only then
    env -u DYLD_INSERT_LIBRARIES build/gapload
    env -u DYLD_INSERT_LIBRARIES build/gapload
    sleep 3
    build/out/ihring state
    nvram rbgpu-ih
    build/out/irqtry off   # while the ring is open, so the enables go back
    build/out/ihring off
} 2>&1 | tee "$out"
sync
if [ $mode = dry ] || [ $mode = reg ]; then
    sleep 2
    kill -TERM $d; wait $d
    echo "-- dtrace" | tee -a "$out"
    tee -a "$out" < "$trace"
fi
