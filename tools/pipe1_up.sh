#!/bin/sh
# tools/pipe1_up.sh - 3bnd-bv, the first picture on the USB-C monitor (boot 717).
# Recipe that puts the laptop's desktop on the external panel through chip pipe 1.
#
# Run from the repo root on a LIVE armed boot (cable in at boot, DIG2 link up):
#   sh tools/pipe1_up.sh
# The user runs it and types the sudo password. Claude does not run it.
# Every access goes through the plugin's allow policy (src/common/rb_poke.h).
# A refused write prints "-> <VERDICT>" with no "before" line, so read each step.
# Reads are harmless and come first; writes come after each step's reason.
#
# Notes on the values: HUBPREQ1 viewport 0x02d00500 is 1280x720 (height 720 in
# bits 31:16, width 1280 in 15:0). The panel is 1920x1080, so 1080p is still open.
# The surface address is 0xf4_<HUBPREQ0 low dword>; it is read at run time because
# pipe 0's surface page-flips.

P="sudo -n build/out/rbpoke"
DP="sh tools/dpstream_try.sh"

# Filter a rbpoke run to its verdict lines. Reads print "value", writes print "before".
show() { grep -E -- '->|value|before|no reply|no RembrandtGPUPeer|refused|usage'; }

# Preflight, read only: DET1 size (step 1), HUBPREQ0 surface low (step 6), and the
# clocks and timing that plane2 turns on (steps 2 to 5).
echo "== preflight (reads only)"
$P r 0x398d 0x3aca 0x39ee 0x3b90 0x42f0 0x3b8f 0x9020 2>&1 | show

# Step 1. DCHUBBUB_DET1_CTRL (0x398d). Key cause: DET1 was 0, so pipe 1 had no
# request buffer and HUBP1 underflowed. Size 3 is the value plane2 writes.
# plane2.sh also sets the HUBPREQ1 high address (0x3ba7 = 0xf4), the DCN VM aperture
# (0x3bd1, 0x3bd2: DCN aperture was 0), the HUBP1 and DPP1 clocks (0x3b90, 0x42f0:
# both were off), VTG1 (0x39ee: off), DPG1 (0x4d6e: on), and MPCC1 (0x9020, 0x9022,
# 0x9584: unconnected), plus the surface pitch, viewport and scaler sizes.
echo "== plane2 (DET1, clocks, aperture, VTG1, DPG1, MPCC1 first pass)"
sh logs/plane2.sh 2>&1 | grep -E 'before|REFUS|->|no reply'

# Step 2. DSCL1 scaler (0x4326..0x433b). Key cause: DSCL1 was never programmed, so
# there was no scale mode, no 1:1 ratio and no blanking for OTG1. Mode 1, enable,
# 2-tap, horizontal and vertical ratio 1.0, autocal, and the OTG1 H and V blanks.
echo "== step 2 DSCL1 scaler"
$P w 0x4326 1 0x4328 1 0x4329 0x01110111 0x432b 0x01000000 0x432f 0x01000000 \
     0x4337 0x100 0x433a 0x01040604 0x433b 0x001902e9 2>&1 | show

# Step 3. HUBP1 request size, CNVC format, HUBP1 control (0x3b8d, 0x42fb, 0x3b8f).
# Recipe values, in order. HUBP1_DCHUBP_CNTL is written twice; the second write
# (0x1010) is the final state. The reason for each value is the recipe's, not
# measured here: confirm with the readback.
echo "== step 3 HUBP1 request size, CNVC format, HUBP1 control"
$P w 0x3b8d 0x055d0300 0x42fb 0x24000000 0x3b8f 0x84001011 0x3b8f 0x1010 2>&1 | show

# Step 4. MPCC1 (0x9023, 0x9584). Key cause: MPCC1 was unconnected (no path to OPP1).
# MPCC1_MPCC_CONTROL and MPC_OUT1_MUX are the recipe values.
echo "== step 4 MPCC1 control and output mux"
$P w 0x9023 0xffff0461 0x9584 0x4001 2>&1 | show

# Step 5. Link to RGB through the DIG2 stream (tools/dpstream_try.sh): pixel format
# 0x01000000, MSA colorimetry 0x20000000, MSA_MISC 0. MSA_MISC 0 clears the VSC
# colorimetry bit that stopped the sink syncing (3bnd-bs). dpstream_try.sh stops the
# stream, resets the FIFO, restarts it, and reads the sink status (DPCD 0x200) back.
echo "== step 5 link to RGB (DIG2 stream)"
$DP "link to RGB" DP2_DP_PIXEL_FORMAT 0x01000000 DP2_DP_MSA_COLORIMETRY 0x20000000 DP2_DP_MSA_MISC 0

# Step 6. HUBPREQ1 surface address, last. Key cause: DAL's own surface address
# (0x1_08380000, GART-like) does not fetch, so pipe 1 scans pipe 0's live surface
# instead: 0xf4_<HUBPREQ0 low dword>. The low dword (0x3aca) page-flips, so it is read
# immediately before the write, and the write is skipped unless the read is OK.
echo "== step 6 HUBPREQ1 surface address = 0xf4_(HUBPREQ0 0x3aca)"
if [ -z "$RB_NOMIRROR" ]; then
LOW=$($P r 0x3aca 2>&1 | awk '/value/ {print $2}')
case "$LOW" in
    0x*) $P w 0x3ba7 0xf4 0x3ba6 "$LOW" 2>&1 | show ;;
    *)   echo "HUBPREQ0 0x3aca read not OK (got '$LOW'); HUBPREQ1 address NOT written" ;;
esac
fi

# Step 7. MPCC1 TOP_SEL (0x9020 = 1), written again last, after the surface change.
echo "== step 7 MPCC1 TOP_SEL"
$P w 0x9020 1 2>&1 | show

# Readback. Read-only: the surface pair, the MPCC and the DET1 and HUBP1 state.
echo "== readback (reads only)"
$P r 0x3aca 0x3ba6 0x3ba7 0x9020 0x398d 0x3b8f 2>&1 | show
