#!/bin/sh
# Read-only recorder for what the external display state is during a restart.
# Ignores TERM/HUP so it keeps sampling while macOS tears userspace down.
# Run:  nohup sh tools/shutcap.sh >/dev/null 2>&1 &     then press Restart.
# Output: build/shutcap.log (last run only). Stops by itself after $1 s (default 120).
trap '' TERM HUP INT
cd "$(dirname "$0")/.." || exit 1
mkdir -p build
out=build/shutcap.log
: > "$out"
end=$(($(date +%s) + ${1:-120}))
while [ "$(date +%s)" -lt "$end" ]; do
    {
        echo "=== $(date '+%H:%M:%S')"
        ps -axco pid,comm | grep -E 'WindowServer|loginwindow|Dock$|SystemUIServer'
        /usr/sbin/ioreg -rl -w0 -c RembrandtGPUPeer | grep '"RBGPUDiag"' | tr ',' '\n' |
            grep -E '"(dal_h1addr_|dal_writes|dal_passed|p1b_|p1_|h1|ext_|si_seq|fbsl|dpr_)' | tr '\n' ' '
        echo
    } >> "$out"
    sync
    sleep 0.5
done
