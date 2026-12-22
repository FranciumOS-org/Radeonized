#!/bin/sh
# 3bnd-fs: the interrupt ring and PCI MSI settings, read only.
#   sudo sh tools/ihsnap.sh
cd "$(dirname "$0")/.." || exit 1
build/out/irqtry state | grep -E "irq_(pcicmd|msi)"
for pass in 1 2; do
    echo "== IH pass $pass"
    for r in 0x1120:RB_CNTL 0x1121:RB_BASE 0x1122:RB_BASE_HI 0x1123:RPTR 0x1124:WPTR \
             0x1125:WPTR_ADDR_HI 0x1126:WPTR_ADDR_LO 0x1127:DOORBELL_RPTR \
             0x1160:IH_CNTL 0x1162:IH_STATUS 0x122c:IH_CHICKEN; do
        printf '%-14s ' "${r#*:}"; build/out/rbpoke r "${r%:*}" 2>&1 | tail -1
    done
    [ "$pass" = 1 ] || break
    build/out/irqtry on >/dev/null
    for n in 1 2 3; do build/gapload >/dev/null 2>&1; done
done
