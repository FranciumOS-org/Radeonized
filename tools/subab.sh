#!/bin/sh
# A/B the retire occasions per vblank against a job burst. Run with sudo.
#   sudo sh tools/subab.sh <load program>
# Leaves sub at 4 (the derived value at the panel's native refresh).
trap 'build/out/subret 4 >/dev/null' EXIT INT TERM
for round in 1 2; do
    for s in 1 4 8; do
        echo "== sub $s"
        build/out/subret $s | grep "set RBGPU"
        sleep 1
        "$1" | grep -E "all done|gap previous"
    done
done
