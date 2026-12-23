#!/bin/sh
# 3bnd-hg: watch HPD2 (port C) across an unplug and replug, for 120 s.
#   sudo sh tools/hpdwatch.sh      needs -rbgpudalpoke; writes build/hpdwatch.txt
# 0x53e4 INT_STATUS (bit0 latched, bit1 sense), 0x53e5 INT_CONTROL (bit0 ack,
# bit8 polarity, bit16 enable, bit24 RX enable).
cd "$(dirname "$0")/.." || exit 1
out=build/hpdwatch.txt
: > "$out"
dtrace -q -Z -n 'fbt::*HotplugInterrupt*handle*:entry,fbt::*HpdRxInterrupt*handle:entry,fbt::*handleHotPlug*:entry,fbt::*detectLink*:entry,fbt::*connectChange*:entry{printf("%Y %s\n",walltimestamp,probefunc);} tick-125s{exit(0);}' -o build/hpdwatch-dt.$$.txt 2>>"$out" &
dt=$!
end=$(($(date +%s) + 120))
last=
while [ "$(date +%s)" -lt $end ]; do
    regs=$(build/out/rbpoke r 0x53e4 0x53e5 2>&1 | awk '/value/{print $2}' | tr '\n' ' ')
    fb=$(ioreg -l -w0 | grep -oE '"RBFBHpd(Changes|Sink)" = [0-9]+' | awk '{print $1 $3}' | tr -d '"' | tr '\n' ' ')
    now="$regs$fb"
    [ "$now" != "$last" ] && echo "$(date +%H:%M:%S) status/control: $now" >> "$out"
    last=$now
    sleep 0.3
done
wait $dt
echo "--- driver calls" >> "$out"
grep . build/hpdwatch-dt.$$.txt >> "$out" 2>/dev/null
rm -f build/hpdwatch-dt.$$.txt
