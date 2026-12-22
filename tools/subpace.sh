#!/bin/sh
# A/B retire occasions per vblank against frame pacing. Keep the load on screen.
#   sudo sh tools/subpace.sh <framepace binary>
# Leaves sub at 4.
trap 'build/out/subret 4 >/dev/null' EXIT INT TERM
for round in 1 2 3; do
    for s in 4 8; do
        echo "== sub $s"
        build/out/subret $s | grep "set RBGPU"
        sleep 1
        sudo -u "$SUDO_USER" "$1" -1 5
    done
done
