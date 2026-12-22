#!/bin/sh
# 3bnd-gp: does the external pointer's position register (CURSOR0_1, 0x3c18)
# follow the mouse? 150 reads while the pointer circles on the external screen.
#   sudo sh tools/curpos.sh
cd "$(dirname "$0")/.." || exit 1
echo "Circle the pointer on the EXTERNAL screen until this says done..."
sleep 3
args=""; i=0
while [ $i -lt 150 ]; do args="$args 0x3c18"; i=$((i+1)); done
s=$(date +%s)
build/out/rbpoke r $args > build/curpos.txt 2>&1
echo "done, $(($(date +%s) - s)) s"
