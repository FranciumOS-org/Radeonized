#!/bin/sh
# Capture state from a stuck armed boot over SSH. No sudo, read-only.
cd "$(dirname "$0")/.." || exit 1
d="logs/stuck-$(date +%Y%m%d-%H%M%S)"
mkdir -p "$d" || exit 1
sysctl -n kern.boottime kern.bootargs > "$d/boot.txt" 2>&1
{ nvram rbgpu-txlog; nvram rbgpu-txstuck; } > "$d/txlog.txt" 2>&1
nvram rbgpu-pipelog > "$d/pipelog.txt" 2>&1
ioreg -rl -c RembrandtGPUPeer -w0 > "$d/peer.txt" 2>&1
/usr/bin/log show --last 5m --style compact --predicate 'process == "kernel" OR process == "WindowServer"' > "$d/log.txt" 2>/dev/null
sync
echo "saved $d ($(wc -l < "$d/log.txt") log lines)"
grep -oE '"txlog_[a-z_]+"=[0-9]+' "$d/peer.txt" | tr '\n' ' '; echo
cat "$d/txlog.txt"
cat "$d/pipelog.txt"
