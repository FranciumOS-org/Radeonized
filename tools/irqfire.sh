#!/bin/sh
# Count ring interrupts while a GPU load runs.
#   sudo sh tools/irqfire.sh
cd "$(dirname "$0")/.." || exit 1
out=build/irqfire.txt
rm -f "$out"
dtrace -Z -s tools/irqfire.d -o "$out" &
d=$!
i=0
until grep -q READY "$out" 2>/dev/null; do
    kill -0 $d 2>/dev/null || { echo "dtrace exited before READY"; exit 1; }
    i=$((i+1)); [ $i -ge 60 ] && { echo "no READY after 60 s"; kill $d; exit 1; }
    sleep 1
done
build/out/irqtry off >/dev/null
build/out/irqtry on >/dev/null
for n in 1 2 3 4 5; do env -u DYLD_INSERT_LIBRARIES build/gapload | grep "all done"; sleep 1; done
wait $d
cat "$out"
echo "-- handler probes dtrace can see (none = the zero above means nothing):"
dtrace -l -n 'fbt:com.apple.kext.AMDRadeonX6000:*timeStampInterruptCallback*:entry' 2>&1 | tail -n +2 | cut -c1-200
dtrace -l -n 'fbt:com.apple.kext.AMDRadeonX6000Framebuffer:*AmdInterruptManager7handler*:entry' 2>&1 | tail -n +2 | cut -c1-200
