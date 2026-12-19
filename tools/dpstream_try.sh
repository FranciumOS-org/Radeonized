#!/bin/sh
# usage: try.sh LABEL [REG VAL]...  : stream off, writes, FIFO reset, stream on, read sink status
P="sudo -n build/out/rbpoke"; echo "== $1"; shift
$P w DP2_DP_VID_STREAM_CNTL 0x200 >/dev/null; sleep 0.1
while [ $# -gt 1 ]; do $P w $1 $2 | grep -E 'REFUS|ERR|after'; shift 2; done
$P w DP2_DP_STEER_FIFO 1 >/dev/null; sleep 0.05; $P w DP2_DP_STEER_FIFO 0 >/dev/null
$P w DP2_DP_VID_STREAM_CNTL 0x201 >/dev/null; sleep 1
$P r DP2_DP_VID_STREAM_CNTL | grep value
sudo -n build/out/dpcdread 0x200 8 | grep 'bytes  '
