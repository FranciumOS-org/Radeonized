#!/bin/sh
# 3bnd-fv: sudo sh tools/animwatch.sh - 30 s recording.  After GO: click the
# wallpaper (windows leave), wait 2 s, click again (they return), and so on.
cd "$(dirname "$0")/.." || exit 1
out=build/animwatch.txt
gpu=build/animwatch-gpu.txt
rm -f "$out" "$gpu"
dtrace -Z -s tools/animwatch.d -o "$out" &
d=$!
i=0
until grep -q READY "$out" 2>/dev/null; do
    kill -0 $d 2>/dev/null || { echo "dtrace exited before READY"; exit 1; }
    i=$((i+1)); [ $i -ge 60 ] && { echo "no READY after 60 s"; kill $d; exit 1; }
    sleep 1
done
echo "GO - click the wallpaper, wait 2 s, click again. 30 s."
n=0
while kill -0 $d 2>/dev/null; do
    echo "G $n $(ioreg -rc IOAccelerator -l -d1 | grep -oE '"(Device Utilization %|inUseVidMemoryBytes|ioSurfacePageInBytes|iosurfaceTextureCreationCount)"=[0-9]+' | sort -u | tr '\n' ' ')" >> "$gpu"
    n=$((n+1))
    sleep 0.2
done
wait $d
echo "done: $out"
