#!/bin/sh
# 3bnd-dd: run over SSH in a frozen -rbgpuagdcext boot. Tests whether pipe 1's missing
# DCN interrupt is what keeps transaction 1 from completing. Reads OTG1/HUBPREQ1, then
# sets VSTARTUP_INT_EN (bit 0) and VUPDATE_INT_EN (bit 5) in OTG1_OTG_GLOBAL_SYNC_STATUS
# for 5 s and puts the old value back. Pipe 1 only. Needs sudo (rbpoke is root-only).
cd "$(dirname "$0")/.." || exit 1
d="logs/poke-$(date +%Y%m%d-%H%M%S)"
mkdir -p "$d" || exit 1
P="sudo build/out/rbpoke"
# frame, control, sync status, int control, vline0, flip int, flip control, addr lo/hi, dest
REGS="0x508c 0x5081 0x50ca 0x5099 0x50a3 0x3bbc 0x3bb7 0x3ba6 0x3ba7 0x3617"
snap() {
    echo "== $1"
    $P r $REGS 2>&1
    ioreg -rl -c RembrandtGPUPeer -w0 | grep -oE '"txlog_[a-z_]+"=[0-9]+' | tr '\n' ' '
    echo
}
{
    snap before
    OLD=$($P r 0x50ca 2>&1 | awk '/value/ {print $2; exit}')
    case "$OLD" in
        0x*)
            NEW=$(printf '0x%x' $((OLD | 0x21)))
            echo "== write 0x50ca $OLD -> $NEW"
            $P w 0x50ca "$NEW" 2>&1
            sleep 1; snap after-1s
            sleep 4; snap after-5s
            echo "== restore 0x50ca $OLD"
            $P w 0x50ca "$OLD" 2>&1
            snap restored ;;
        *)  echo "read of 0x50ca not OK (got '$OLD'); nothing written" ;;
    esac
} 2>&1 | tee "$d/poke.txt"
/usr/bin/log show --last 1m --style compact --predicate 'process == "kernel"' 2>/dev/null |
    grep -E 'IOAccelDisplayPipe|channel 60' | tail -20 > "$d/log.txt"
sync
echo "saved $d"
