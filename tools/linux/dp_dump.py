#!/usr/bin/env python3
"""Capture a Linux amdgpu DisplayPort reference dump (Radeon 680M, 1002:1681).

Run on a Linux live USB (Ubuntu, amdgpu) on the same laptop, with the USB-C
monitor lit. Run it once per plug orientation:

    sudo python3 dp_dump.py normal
    sudo python3 dp_dump.py flipped

Read-only. Register reads are 32-bit mmap reads of PCI BAR5 (PROT_READ);
DPCD reads are AUX reads through /dev/drm_dp_aux*. Nothing is written to the
GPU or to PCI config space. Output goes to dp_dump_LABEL_TIME/ next to this
script (or the invoking user's home if that is not writable), plus a
.tar.gz of it. Errors are recorded in run.log and do not stop the capture.

--list prints the baked register table and needs no hardware or root.
"""

import argparse
import datetime
import glob
import mmap
import os
import pwd
import re
import struct
import subprocess
import sys
import tarfile

SEG_BASE = {0: 0x12, 1: 0xC0, 2: 0x34C0, 3: 0x9000}

DRM_DEBUG = "/sys/module/drm/parameters/debug"
DRM_DEBUG_VALUE = "0x104"

AMD_VENDOR = "0x1002"
AMD_DEVICE = "0x1681"

DPCD_RANGES = [
    (0x000, 16),
    (0x100, 16),
    (0x200, 8),
    (0x600, 1),
    (0xF0000, 8),
]

DEBUGFS_DRI = "/sys/kernel/debug/dri"
DEBUGFS_CARD_FILES = {"amdgpu_dm_dtn_log", "amdgpu_firmware_info"}
CONNECTOR_FILES = {"link_settings", "phy_settings", "output_bpc"}

LOG = []


def note(msg):
    print(msg)
    LOG.append(msg)


def read_text(path):
    with open(path) as f:
        return f.read()


def write_text(path, text):
    with open(path, "w") as f:
        f.write(text)


# Generated from third_party/linux-ref/dcn_3_1_2_offset.h and
# third_party/linux-ref/dpcs_4_2_0_offset.h by a generator run that checked
# every name against the headers. Fields: name without the "reg" prefix,
# dword offset from the header, BASE_IDX. Byte address = (SEG_BASE[BASE_IDX]
# + dword offset) * 4. Rules applied: no *_DATA, CR_ADDR/CR_DATA, SRAM,
# CLEAR or ACK names (read side effects). No DPCSTX*_ names exist in either
# header, so none are included. DIO_LINK, UNIPHY, PHYPLL, SYMCLK and
# DP/DIG instances 0..4 (or A..F / A..E where the header uses letters) are
# listed for every instance the header defines.
REGS = [
    ("DCCG_GATE_DISABLE_CNTL", 0x74, 1),
    ("DCCG_GATE_DISABLE_CNTL2", 0x7c, 1),
    ("DCCG_GATE_DISABLE_CNTL3", 0x5a, 2),
    ("DCCG_GATE_DISABLE_CNTL4", 0x49, 1),
    ("DCIO_SOFT_RESET", 0x289e, 2),
    ("DIG0_DIG_BE_CNTL", 0x20b0, 2),
    ("DIG0_DIG_BE_EN_CNTL", 0x20b1, 2),
    ("DIG0_DIG_CLOCK_PATTERN", 0x208e, 2),
    ("DIG0_DIG_FE_CNTL", 0x208b, 2),
    ("DIG0_DIG_FIFO_STATUS", 0x2091, 2),
    ("DIG0_DIG_TEST_PATTERN", 0x208f, 2),
    ("DIG1_DIG_BE_CNTL", 0x21b0, 2),
    ("DIG1_DIG_BE_EN_CNTL", 0x21b1, 2),
    ("DIG1_DIG_CLOCK_PATTERN", 0x218e, 2),
    ("DIG1_DIG_FE_CNTL", 0x218b, 2),
    ("DIG1_DIG_FIFO_STATUS", 0x2191, 2),
    ("DIG1_DIG_TEST_PATTERN", 0x218f, 2),
    ("DIG2_DIG_BE_CNTL", 0x22b0, 2),
    ("DIG2_DIG_BE_EN_CNTL", 0x22b1, 2),
    ("DIG2_DIG_CLOCK_PATTERN", 0x228e, 2),
    ("DIG2_DIG_FE_CNTL", 0x228b, 2),
    ("DIG2_DIG_FIFO_STATUS", 0x2291, 2),
    ("DIG2_DIG_TEST_PATTERN", 0x228f, 2),
    ("DIG3_DIG_BE_CNTL", 0x23b0, 2),
    ("DIG3_DIG_BE_EN_CNTL", 0x23b1, 2),
    ("DIG3_DIG_CLOCK_PATTERN", 0x238e, 2),
    ("DIG3_DIG_FE_CNTL", 0x238b, 2),
    ("DIG3_DIG_FIFO_STATUS", 0x2391, 2),
    ("DIG3_DIG_TEST_PATTERN", 0x238f, 2),
    ("DIG4_DIG_BE_CNTL", 0x24b0, 2),
    ("DIG4_DIG_BE_EN_CNTL", 0x24b1, 2),
    ("DIG4_DIG_CLOCK_PATTERN", 0x248e, 2),
    ("DIG4_DIG_FE_CNTL", 0x248b, 2),
    ("DIG4_DIG_FIFO_STATUS", 0x2491, 2),
    ("DIG4_DIG_TEST_PATTERN", 0x248f, 2),
    ("DIO_LINKA_CNTL", 0x1f04, 2),
    ("DIO_LINKB_CNTL", 0x1f05, 2),
    ("DIO_LINKC_CNTL", 0x1f06, 2),
    ("DIO_LINKD_CNTL", 0x1f07, 2),
    ("DIO_LINKE_CNTL", 0x1f08, 2),
    ("DIO_LINKF_CNTL", 0x1f09, 2),
    ("DP0_DP_CONFIG", 0x210b, 2),
    ("DP0_DP_DPHY_8B10B_CNTL", 0x211c, 2),
    ("DP0_DP_DPHY_BS_SR_SWAP_CNTL", 0x2144, 2),
    ("DP0_DP_DPHY_CNTL", 0x2117, 2),
    ("DP0_DP_DPHY_CRC_CNTL", 0x2120, 2),
    ("DP0_DP_DPHY_CRC_EN", 0x211f, 2),
    ("DP0_DP_DPHY_CRC_MST_CNTL", 0x2122, 2),
    ("DP0_DP_DPHY_CRC_MST_STATUS", 0x2123, 2),
    ("DP0_DP_DPHY_CRC_RESULT", 0x2121, 2),
    ("DP0_DP_DPHY_FAST_TRAINING", 0x2124, 2),
    ("DP0_DP_DPHY_FAST_TRAINING_STATUS", 0x2125, 2),
    ("DP0_DP_DPHY_HBR2_PATTERN_CONTROL", 0x2145, 2),
    ("DP0_DP_DPHY_INTERNAL_CTRL", 0x210f, 2),
    ("DP0_DP_DPHY_PRBS_CNTL", 0x211d, 2),
    ("DP0_DP_DPHY_SCRAM_CNTL", 0x211e, 2),
    ("DP0_DP_DPHY_SYM0", 0x2119, 2),
    ("DP0_DP_DPHY_SYM1", 0x211a, 2),
    ("DP0_DP_DPHY_SYM2", 0x211b, 2),
    ("DP0_DP_DPHY_TRAINING_PATTERN_SEL", 0x2118, 2),
    ("DP0_DP_LINK_CNTL", 0x2108, 2),
    ("DP0_DP_LINK_FRAMING_CNTL", 0x2113, 2),
    ("DP0_DP_MSE_LINK_TIMING", 0x213e, 2),
    ("DP0_DP_MSE_MISC_CNTL", 0x213f, 2),
    ("DP0_DP_MSE_RATE_CNTL", 0x2137, 2),
    ("DP0_DP_MSE_RATE_UPDATE", 0x2139, 2),
    ("DP0_DP_MSE_SAT0", 0x213a, 2),
    ("DP0_DP_MSE_SAT0_STATUS", 0x2147, 2),
    ("DP0_DP_MSE_SAT1", 0x213b, 2),
    ("DP0_DP_MSE_SAT1_STATUS", 0x2148, 2),
    ("DP0_DP_MSE_SAT2", 0x213c, 2),
    ("DP0_DP_MSE_SAT2_STATUS", 0x2149, 2),
    ("DP0_DP_MSE_SAT_UPDATE", 0x213d, 2),
    ("DP0_DP_PIXEL_FORMAT", 0x2109, 2),
    ("DP0_DP_SEC_CNTL", 0x212b, 2),
    ("DP0_DP_STEER_FIFO", 0x210d, 2),
    ("DP0_DP_VID_STREAM_CNTL", 0x210c, 2),
    ("DP1_DP_CONFIG", 0x220b, 2),
    ("DP1_DP_DPHY_8B10B_CNTL", 0x221c, 2),
    ("DP1_DP_DPHY_BS_SR_SWAP_CNTL", 0x2244, 2),
    ("DP1_DP_DPHY_CNTL", 0x2217, 2),
    ("DP1_DP_DPHY_CRC_CNTL", 0x2220, 2),
    ("DP1_DP_DPHY_CRC_EN", 0x221f, 2),
    ("DP1_DP_DPHY_CRC_MST_CNTL", 0x2222, 2),
    ("DP1_DP_DPHY_CRC_MST_STATUS", 0x2223, 2),
    ("DP1_DP_DPHY_CRC_RESULT", 0x2221, 2),
    ("DP1_DP_DPHY_FAST_TRAINING", 0x2224, 2),
    ("DP1_DP_DPHY_FAST_TRAINING_STATUS", 0x2225, 2),
    ("DP1_DP_DPHY_HBR2_PATTERN_CONTROL", 0x2245, 2),
    ("DP1_DP_DPHY_INTERNAL_CTRL", 0x220f, 2),
    ("DP1_DP_DPHY_PRBS_CNTL", 0x221d, 2),
    ("DP1_DP_DPHY_SCRAM_CNTL", 0x221e, 2),
    ("DP1_DP_DPHY_SYM0", 0x2219, 2),
    ("DP1_DP_DPHY_SYM1", 0x221a, 2),
    ("DP1_DP_DPHY_SYM2", 0x221b, 2),
    ("DP1_DP_DPHY_TRAINING_PATTERN_SEL", 0x2218, 2),
    ("DP1_DP_LINK_CNTL", 0x2208, 2),
    ("DP1_DP_LINK_FRAMING_CNTL", 0x2213, 2),
    ("DP1_DP_MSE_LINK_TIMING", 0x223e, 2),
    ("DP1_DP_MSE_MISC_CNTL", 0x223f, 2),
    ("DP1_DP_MSE_RATE_CNTL", 0x2237, 2),
    ("DP1_DP_MSE_RATE_UPDATE", 0x2239, 2),
    ("DP1_DP_MSE_SAT0", 0x223a, 2),
    ("DP1_DP_MSE_SAT0_STATUS", 0x2247, 2),
    ("DP1_DP_MSE_SAT1", 0x223b, 2),
    ("DP1_DP_MSE_SAT1_STATUS", 0x2248, 2),
    ("DP1_DP_MSE_SAT2", 0x223c, 2),
    ("DP1_DP_MSE_SAT2_STATUS", 0x2249, 2),
    ("DP1_DP_MSE_SAT_UPDATE", 0x223d, 2),
    ("DP1_DP_PIXEL_FORMAT", 0x2209, 2),
    ("DP1_DP_SEC_CNTL", 0x222b, 2),
    ("DP1_DP_STEER_FIFO", 0x220d, 2),
    ("DP1_DP_VID_STREAM_CNTL", 0x220c, 2),
    ("DP2_DP_CONFIG", 0x230b, 2),
    ("DP2_DP_DPHY_8B10B_CNTL", 0x231c, 2),
    ("DP2_DP_DPHY_BS_SR_SWAP_CNTL", 0x2344, 2),
    ("DP2_DP_DPHY_CNTL", 0x2317, 2),
    ("DP2_DP_DPHY_CRC_CNTL", 0x2320, 2),
    ("DP2_DP_DPHY_CRC_EN", 0x231f, 2),
    ("DP2_DP_DPHY_CRC_MST_CNTL", 0x2322, 2),
    ("DP2_DP_DPHY_CRC_MST_STATUS", 0x2323, 2),
    ("DP2_DP_DPHY_CRC_RESULT", 0x2321, 2),
    ("DP2_DP_DPHY_FAST_TRAINING", 0x2324, 2),
    ("DP2_DP_DPHY_FAST_TRAINING_STATUS", 0x2325, 2),
    ("DP2_DP_DPHY_HBR2_PATTERN_CONTROL", 0x2345, 2),
    ("DP2_DP_DPHY_INTERNAL_CTRL", 0x230f, 2),
    ("DP2_DP_DPHY_PRBS_CNTL", 0x231d, 2),
    ("DP2_DP_DPHY_SCRAM_CNTL", 0x231e, 2),
    ("DP2_DP_DPHY_SYM0", 0x2319, 2),
    ("DP2_DP_DPHY_SYM1", 0x231a, 2),
    ("DP2_DP_DPHY_SYM2", 0x231b, 2),
    ("DP2_DP_DPHY_TRAINING_PATTERN_SEL", 0x2318, 2),
    ("DP2_DP_LINK_CNTL", 0x2308, 2),
    ("DP2_DP_LINK_FRAMING_CNTL", 0x2313, 2),
    ("DP2_DP_MSE_LINK_TIMING", 0x233e, 2),
    ("DP2_DP_MSE_MISC_CNTL", 0x233f, 2),
    ("DP2_DP_MSE_RATE_CNTL", 0x2337, 2),
    ("DP2_DP_MSE_RATE_UPDATE", 0x2339, 2),
    ("DP2_DP_MSE_SAT0", 0x233a, 2),
    ("DP2_DP_MSE_SAT0_STATUS", 0x2347, 2),
    ("DP2_DP_MSE_SAT1", 0x233b, 2),
    ("DP2_DP_MSE_SAT1_STATUS", 0x2348, 2),
    ("DP2_DP_MSE_SAT2", 0x233c, 2),
    ("DP2_DP_MSE_SAT2_STATUS", 0x2349, 2),
    ("DP2_DP_MSE_SAT_UPDATE", 0x233d, 2),
    ("DP2_DP_PIXEL_FORMAT", 0x2309, 2),
    ("DP2_DP_SEC_CNTL", 0x232b, 2),
    ("DP2_DP_STEER_FIFO", 0x230d, 2),
    ("DP2_DP_VID_STREAM_CNTL", 0x230c, 2),
    ("DP3_DP_CONFIG", 0x240b, 2),
    ("DP3_DP_DPHY_8B10B_CNTL", 0x241c, 2),
    ("DP3_DP_DPHY_BS_SR_SWAP_CNTL", 0x2444, 2),
    ("DP3_DP_DPHY_CNTL", 0x2417, 2),
    ("DP3_DP_DPHY_CRC_CNTL", 0x2420, 2),
    ("DP3_DP_DPHY_CRC_EN", 0x241f, 2),
    ("DP3_DP_DPHY_CRC_MST_CNTL", 0x2422, 2),
    ("DP3_DP_DPHY_CRC_MST_STATUS", 0x2423, 2),
    ("DP3_DP_DPHY_CRC_RESULT", 0x2421, 2),
    ("DP3_DP_DPHY_FAST_TRAINING", 0x2424, 2),
    ("DP3_DP_DPHY_FAST_TRAINING_STATUS", 0x2425, 2),
    ("DP3_DP_DPHY_HBR2_PATTERN_CONTROL", 0x2445, 2),
    ("DP3_DP_DPHY_INTERNAL_CTRL", 0x240f, 2),
    ("DP3_DP_DPHY_PRBS_CNTL", 0x241d, 2),
    ("DP3_DP_DPHY_SCRAM_CNTL", 0x241e, 2),
    ("DP3_DP_DPHY_SYM0", 0x2419, 2),
    ("DP3_DP_DPHY_SYM1", 0x241a, 2),
    ("DP3_DP_DPHY_SYM2", 0x241b, 2),
    ("DP3_DP_DPHY_TRAINING_PATTERN_SEL", 0x2418, 2),
    ("DP3_DP_LINK_CNTL", 0x2408, 2),
    ("DP3_DP_LINK_FRAMING_CNTL", 0x2413, 2),
    ("DP3_DP_MSE_LINK_TIMING", 0x243e, 2),
    ("DP3_DP_MSE_MISC_CNTL", 0x243f, 2),
    ("DP3_DP_MSE_RATE_CNTL", 0x2437, 2),
    ("DP3_DP_MSE_RATE_UPDATE", 0x2439, 2),
    ("DP3_DP_MSE_SAT0", 0x243a, 2),
    ("DP3_DP_MSE_SAT0_STATUS", 0x2447, 2),
    ("DP3_DP_MSE_SAT1", 0x243b, 2),
    ("DP3_DP_MSE_SAT1_STATUS", 0x2448, 2),
    ("DP3_DP_MSE_SAT2", 0x243c, 2),
    ("DP3_DP_MSE_SAT2_STATUS", 0x2449, 2),
    ("DP3_DP_MSE_SAT_UPDATE", 0x243d, 2),
    ("DP3_DP_PIXEL_FORMAT", 0x2409, 2),
    ("DP3_DP_SEC_CNTL", 0x242b, 2),
    ("DP3_DP_STEER_FIFO", 0x240d, 2),
    ("DP3_DP_VID_STREAM_CNTL", 0x240c, 2),
    ("DP4_DP_CONFIG", 0x250b, 2),
    ("DP4_DP_DPHY_8B10B_CNTL", 0x251c, 2),
    ("DP4_DP_DPHY_BS_SR_SWAP_CNTL", 0x2544, 2),
    ("DP4_DP_DPHY_CNTL", 0x2517, 2),
    ("DP4_DP_DPHY_CRC_CNTL", 0x2520, 2),
    ("DP4_DP_DPHY_CRC_EN", 0x251f, 2),
    ("DP4_DP_DPHY_CRC_MST_CNTL", 0x2522, 2),
    ("DP4_DP_DPHY_CRC_MST_STATUS", 0x2523, 2),
    ("DP4_DP_DPHY_CRC_RESULT", 0x2521, 2),
    ("DP4_DP_DPHY_FAST_TRAINING", 0x2524, 2),
    ("DP4_DP_DPHY_FAST_TRAINING_STATUS", 0x2525, 2),
    ("DP4_DP_DPHY_HBR2_PATTERN_CONTROL", 0x2545, 2),
    ("DP4_DP_DPHY_INTERNAL_CTRL", 0x250f, 2),
    ("DP4_DP_DPHY_PRBS_CNTL", 0x251d, 2),
    ("DP4_DP_DPHY_SCRAM_CNTL", 0x251e, 2),
    ("DP4_DP_DPHY_SYM0", 0x2519, 2),
    ("DP4_DP_DPHY_SYM1", 0x251a, 2),
    ("DP4_DP_DPHY_SYM2", 0x251b, 2),
    ("DP4_DP_DPHY_TRAINING_PATTERN_SEL", 0x2518, 2),
    ("DP4_DP_LINK_CNTL", 0x2508, 2),
    ("DP4_DP_LINK_FRAMING_CNTL", 0x2513, 2),
    ("DP4_DP_MSE_LINK_TIMING", 0x253e, 2),
    ("DP4_DP_MSE_MISC_CNTL", 0x253f, 2),
    ("DP4_DP_MSE_RATE_CNTL", 0x2537, 2),
    ("DP4_DP_MSE_RATE_UPDATE", 0x2539, 2),
    ("DP4_DP_MSE_SAT0", 0x253a, 2),
    ("DP4_DP_MSE_SAT0_STATUS", 0x2547, 2),
    ("DP4_DP_MSE_SAT1", 0x253b, 2),
    ("DP4_DP_MSE_SAT1_STATUS", 0x2548, 2),
    ("DP4_DP_MSE_SAT2", 0x253c, 2),
    ("DP4_DP_MSE_SAT2_STATUS", 0x2549, 2),
    ("DP4_DP_MSE_SAT_UPDATE", 0x253d, 2),
    ("DP4_DP_PIXEL_FORMAT", 0x2509, 2),
    ("DP4_DP_SEC_CNTL", 0x252b, 2),
    ("DP4_DP_STEER_FIFO", 0x250d, 2),
    ("DP4_DP_VID_STREAM_CNTL", 0x250c, 2),
    ("PHYASYMCLK_CLOCK_CNTL", 0x52, 2),
    ("PHYBSYMCLK_CLOCK_CNTL", 0x53, 2),
    ("PHYCSYMCLK_CLOCK_CNTL", 0x54, 2),
    ("PHYDSYMCLK_CLOCK_CNTL", 0x55, 2),
    ("PHYESYMCLK_CLOCK_CNTL", 0x56, 2),
    ("PHYPLLA_PIXCLK_RESYNC_CNTL", 0x40, 1),
    ("PHYPLLB_PIXCLK_RESYNC_CNTL", 0x41, 1),
    ("PHYPLLC_PIXCLK_RESYNC_CNTL", 0x42, 1),
    ("PHYPLLD_PIXCLK_RESYNC_CNTL", 0x43, 1),
    ("PHYPLLE_PIXCLK_RESYNC_CNTL", 0x4c, 1),
    ("RDPCSPIPE0_RDPCSPIPE_PHY_CNTL6", 0x2d73, 2),
    ("RDPCSPIPE1_RDPCSPIPE_PHY_CNTL6", 0x2e4b, 2),
    ("RDPCSPIPE2_RDPCSPIPE_PHY_CNTL6", 0x2d73, 2),
    ("RDPCSPIPE3_RDPCSPIPE_PHY_CNTL6", 0x2e4b, 2),
    ("RDPCSPIPE4_RDPCSPIPE_PHY_CNTL6", 0x2d73, 2),
    ("RDPCSTX0_RDPCSTX_CLOCK_CNTL", 0x2931, 2),
    ("RDPCSTX0_RDPCSTX_CNTL", 0x2930, 2),
    ("RDPCSTX0_RDPCSTX_CNTL2", 0x2939, 2),
    ("RDPCSTX0_RDPCSTX_PHY_CNTL0", 0x2940, 2),
    ("RDPCSTX0_RDPCSTX_PHY_CNTL1", 0x2941, 2),
    ("RDPCSTX0_RDPCSTX_PHY_CNTL10", 0x294a, 2),
    ("RDPCSTX0_RDPCSTX_PHY_CNTL11", 0x294b, 2),
    ("RDPCSTX0_RDPCSTX_PHY_CNTL12", 0x294c, 2),
    ("RDPCSTX0_RDPCSTX_PHY_CNTL13", 0x294d, 2),
    ("RDPCSTX0_RDPCSTX_PHY_CNTL14", 0x294e, 2),
    ("RDPCSTX0_RDPCSTX_PHY_CNTL15", 0x2958, 2),
    ("RDPCSTX0_RDPCSTX_PHY_CNTL16", 0x2959, 2),
    ("RDPCSTX0_RDPCSTX_PHY_CNTL17", 0x295a, 2),
    ("RDPCSTX0_RDPCSTX_PHY_CNTL2", 0x2942, 2),
    ("RDPCSTX0_RDPCSTX_PHY_CNTL3", 0x2943, 2),
    ("RDPCSTX0_RDPCSTX_PHY_CNTL4", 0x2944, 2),
    ("RDPCSTX0_RDPCSTX_PHY_CNTL5", 0x2945, 2),
    ("RDPCSTX0_RDPCSTX_PHY_CNTL6", 0x2946, 2),
    ("RDPCSTX0_RDPCSTX_PHY_CNTL7", 0x2947, 2),
    ("RDPCSTX0_RDPCSTX_PHY_CNTL8", 0x2948, 2),
    ("RDPCSTX0_RDPCSTX_PHY_CNTL9", 0x2949, 2),
    ("RDPCSTX0_RDPCSTX_PHY_FUSE0", 0x294f, 2),
    ("RDPCSTX0_RDPCSTX_PHY_FUSE1", 0x2950, 2),
    ("RDPCSTX0_RDPCSTX_PHY_FUSE2", 0x2951, 2),
    ("RDPCSTX0_RDPCSTX_PHY_FUSE3", 0x2952, 2),
    ("RDPCSTX1_RDPCSTX_CLOCK_CNTL", 0x2a09, 2),
    ("RDPCSTX1_RDPCSTX_CNTL", 0x2a08, 2),
    ("RDPCSTX1_RDPCSTX_CNTL2", 0x2a11, 2),
    ("RDPCSTX1_RDPCSTX_PHY_CNTL0", 0x2a18, 2),
    ("RDPCSTX1_RDPCSTX_PHY_CNTL1", 0x2a19, 2),
    ("RDPCSTX1_RDPCSTX_PHY_CNTL10", 0x2a22, 2),
    ("RDPCSTX1_RDPCSTX_PHY_CNTL11", 0x2a23, 2),
    ("RDPCSTX1_RDPCSTX_PHY_CNTL12", 0x2a24, 2),
    ("RDPCSTX1_RDPCSTX_PHY_CNTL13", 0x2a25, 2),
    ("RDPCSTX1_RDPCSTX_PHY_CNTL14", 0x2a26, 2),
    ("RDPCSTX1_RDPCSTX_PHY_CNTL15", 0x2a30, 2),
    ("RDPCSTX1_RDPCSTX_PHY_CNTL16", 0x2a31, 2),
    ("RDPCSTX1_RDPCSTX_PHY_CNTL17", 0x2a32, 2),
    ("RDPCSTX1_RDPCSTX_PHY_CNTL2", 0x2a1a, 2),
    ("RDPCSTX1_RDPCSTX_PHY_CNTL3", 0x2a1b, 2),
    ("RDPCSTX1_RDPCSTX_PHY_CNTL4", 0x2a1c, 2),
    ("RDPCSTX1_RDPCSTX_PHY_CNTL5", 0x2a1d, 2),
    ("RDPCSTX1_RDPCSTX_PHY_CNTL6", 0x2a1e, 2),
    ("RDPCSTX1_RDPCSTX_PHY_CNTL7", 0x2a1f, 2),
    ("RDPCSTX1_RDPCSTX_PHY_CNTL8", 0x2a20, 2),
    ("RDPCSTX1_RDPCSTX_PHY_CNTL9", 0x2a21, 2),
    ("RDPCSTX1_RDPCSTX_PHY_FUSE0", 0x2a27, 2),
    ("RDPCSTX1_RDPCSTX_PHY_FUSE1", 0x2a28, 2),
    ("RDPCSTX1_RDPCSTX_PHY_FUSE2", 0x2a29, 2),
    ("RDPCSTX1_RDPCSTX_PHY_FUSE3", 0x2a2a, 2),
    ("RDPCSTX2_RDPCSTX_CLOCK_CNTL", 0x2ae1, 2),
    ("RDPCSTX2_RDPCSTX_CNTL", 0x2ae0, 2),
    ("RDPCSTX2_RDPCSTX_CNTL2", 0x2ae9, 2),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL0", 0x2af0, 2),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL1", 0x2af1, 2),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL10", 0x2afa, 2),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL11", 0x2afb, 2),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL12", 0x2afc, 2),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL13", 0x2afd, 2),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL14", 0x2afe, 2),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL15", 0x2b08, 2),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL16", 0x2b09, 2),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL17", 0x2b0a, 2),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL2", 0x2af2, 2),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL3", 0x2af3, 2),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL4", 0x2af4, 2),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL5", 0x2af5, 2),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL6", 0x2af6, 2),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL7", 0x2af7, 2),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL8", 0x2af8, 2),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL9", 0x2af9, 2),
    ("RDPCSTX2_RDPCSTX_PHY_FUSE0", 0x2aff, 2),
    ("RDPCSTX2_RDPCSTX_PHY_FUSE1", 0x2b00, 2),
    ("RDPCSTX2_RDPCSTX_PHY_FUSE2", 0x2b01, 2),
    ("RDPCSTX2_RDPCSTX_PHY_FUSE3", 0x2b02, 2),
    ("RDPCSTX3_RDPCSTX_CLOCK_CNTL", 0x2bb9, 2),
    ("RDPCSTX3_RDPCSTX_CNTL", 0x2bb8, 2),
    ("RDPCSTX3_RDPCSTX_CNTL2", 0x2bc1, 2),
    ("RDPCSTX3_RDPCSTX_PHY_CNTL0", 0x2bc8, 2),
    ("RDPCSTX3_RDPCSTX_PHY_CNTL1", 0x2bc9, 2),
    ("RDPCSTX3_RDPCSTX_PHY_CNTL10", 0x2bd2, 2),
    ("RDPCSTX3_RDPCSTX_PHY_CNTL11", 0x2bd3, 2),
    ("RDPCSTX3_RDPCSTX_PHY_CNTL12", 0x2bd4, 2),
    ("RDPCSTX3_RDPCSTX_PHY_CNTL13", 0x2bd5, 2),
    ("RDPCSTX3_RDPCSTX_PHY_CNTL14", 0x2bd6, 2),
    ("RDPCSTX3_RDPCSTX_PHY_CNTL15", 0x2be0, 2),
    ("RDPCSTX3_RDPCSTX_PHY_CNTL16", 0x2be1, 2),
    ("RDPCSTX3_RDPCSTX_PHY_CNTL17", 0x2be2, 2),
    ("RDPCSTX3_RDPCSTX_PHY_CNTL2", 0x2bca, 2),
    ("RDPCSTX3_RDPCSTX_PHY_CNTL3", 0x2bcb, 2),
    ("RDPCSTX3_RDPCSTX_PHY_CNTL4", 0x2bcc, 2),
    ("RDPCSTX3_RDPCSTX_PHY_CNTL5", 0x2bcd, 2),
    ("RDPCSTX3_RDPCSTX_PHY_CNTL6", 0x2bce, 2),
    ("RDPCSTX3_RDPCSTX_PHY_CNTL7", 0x2bcf, 2),
    ("RDPCSTX3_RDPCSTX_PHY_CNTL8", 0x2bd0, 2),
    ("RDPCSTX3_RDPCSTX_PHY_CNTL9", 0x2bd1, 2),
    ("RDPCSTX3_RDPCSTX_PHY_FUSE0", 0x2bd7, 2),
    ("RDPCSTX3_RDPCSTX_PHY_FUSE1", 0x2bd8, 2),
    ("RDPCSTX3_RDPCSTX_PHY_FUSE2", 0x2bd9, 2),
    ("RDPCSTX3_RDPCSTX_PHY_FUSE3", 0x2bda, 2),
    ("RDPCSTX4_RDPCSTX_CLOCK_CNTL", 0x2c91, 2),
    ("RDPCSTX4_RDPCSTX_CNTL", 0x2c90, 2),
    ("RDPCSTX4_RDPCSTX_CNTL2", 0x2c99, 2),
    ("RDPCSTX4_RDPCSTX_PHY_CNTL0", 0x2ca0, 2),
    ("RDPCSTX4_RDPCSTX_PHY_CNTL1", 0x2ca1, 2),
    ("RDPCSTX4_RDPCSTX_PHY_CNTL10", 0x2caa, 2),
    ("RDPCSTX4_RDPCSTX_PHY_CNTL11", 0x2cab, 2),
    ("RDPCSTX4_RDPCSTX_PHY_CNTL12", 0x2cac, 2),
    ("RDPCSTX4_RDPCSTX_PHY_CNTL13", 0x2cad, 2),
    ("RDPCSTX4_RDPCSTX_PHY_CNTL14", 0x2cae, 2),
    ("RDPCSTX4_RDPCSTX_PHY_CNTL15", 0x2cb8, 2),
    ("RDPCSTX4_RDPCSTX_PHY_CNTL16", 0x2cb9, 2),
    ("RDPCSTX4_RDPCSTX_PHY_CNTL17", 0x2cba, 2),
    ("RDPCSTX4_RDPCSTX_PHY_CNTL2", 0x2ca2, 2),
    ("RDPCSTX4_RDPCSTX_PHY_CNTL3", 0x2ca3, 2),
    ("RDPCSTX4_RDPCSTX_PHY_CNTL4", 0x2ca4, 2),
    ("RDPCSTX4_RDPCSTX_PHY_CNTL5", 0x2ca5, 2),
    ("RDPCSTX4_RDPCSTX_PHY_CNTL6", 0x2ca6, 2),
    ("RDPCSTX4_RDPCSTX_PHY_CNTL7", 0x2ca7, 2),
    ("RDPCSTX4_RDPCSTX_PHY_CNTL8", 0x2ca8, 2),
    ("RDPCSTX4_RDPCSTX_PHY_CNTL9", 0x2ca9, 2),
    ("RDPCSTX4_RDPCSTX_PHY_FUSE0", 0x2caf, 2),
    ("RDPCSTX4_RDPCSTX_PHY_FUSE1", 0x2cb0, 2),
    ("RDPCSTX4_RDPCSTX_PHY_FUSE2", 0x2cb1, 2),
    ("RDPCSTX4_RDPCSTX_PHY_FUSE3", 0x2cb2, 2),
    ("SYMCLKA_CLOCK_ENABLE", 0xa0, 1),
    ("SYMCLKB_CLOCK_ENABLE", 0xa1, 1),
    ("SYMCLKC_CLOCK_ENABLE", 0xa2, 1),
    ("SYMCLKD_CLOCK_ENABLE", 0xa3, 1),
    ("SYMCLKE_CLOCK_ENABLE", 0xa4, 1),
    ("UNIPHYA_CHANNEL_XBAR_CNTL", 0x286e, 2),
    ("UNIPHYA_LINK_CNTL", 0x286d, 2),
    ("UNIPHYB_CHANNEL_XBAR_CNTL", 0x2870, 2),
    ("UNIPHYB_LINK_CNTL", 0x286f, 2),
    ("UNIPHYC_CHANNEL_XBAR_CNTL", 0x2872, 2),
    ("UNIPHYC_LINK_CNTL", 0x2871, 2),
    ("UNIPHYD_CHANNEL_XBAR_CNTL", 0x2874, 2),
    ("UNIPHYD_LINK_CNTL", 0x2873, 2),
    ("UNIPHYE_CHANNEL_XBAR_CNTL", 0x2876, 2),
    ("UNIPHYE_LINK_CNTL", 0x2875, 2),
]


def check_table():
    problems = []
    seen = set()
    for name, off, base in REGS:
        if name in seen:
            problems.append(f"duplicate {name}")
        seen.add(name)
        if base not in SEG_BASE:
            problems.append(f"{name}: no segment base for BASE_IDX {base}")
        if not isinstance(off, int) or off < 0:
            problems.append(f"{name}: bad offset {off!r}")
    return problems


def list_table():
    problems = check_table()
    for p in problems:
        print("TABLE ERROR:", p)
    print(f"# {len(REGS)} registers: name  BASE_IDX  absolute_dword  byte_addr")
    for name, off, base in REGS:
        absdw = SEG_BASE.get(base, 0) + off
        print(f"{name:<40} {base}  0x{absdw:08x}  0x{absdw * 4:09x}")
    return 1 if problems else 0


def user_home():
    sudo_user = os.environ.get("SUDO_USER")
    if sudo_user:
        try:
            return pwd.getpwnam(sudo_user).pw_dir
        except KeyError:
            pass
    return os.environ.get("HOME", os.path.expanduser("~"))


def make_outdir(name):
    here = os.path.dirname(os.path.abspath(__file__))
    for base in (here, user_home()):
        if os.access(base, os.W_OK):
            path = os.path.join(base, name)
            os.makedirs(path)
            return path
    sys.exit("no writable location for the output directory")


def set_drm_debug():
    """Set drm.debug to 0x104. Returns the old value, or None if unreadable."""
    try:
        old = read_text(DRM_DEBUG).strip()
    except OSError as e:
        note(f"ERROR read {DRM_DEBUG}: {e}")
        return None
    try:
        write_text(DRM_DEBUG, DRM_DEBUG_VALUE + "\n")
        note(f"drm.debug {old} -> {DRM_DEBUG_VALUE}")
    except OSError as e:
        note(f"ERROR write {DRM_DEBUG}: {e}")
    return old


def restore_drm_debug(old):
    if old is None:
        return
    try:
        write_text(DRM_DEBUG, old + "\n")
        note(f"drm.debug restored to {old}")
    except OSError as e:
        note(f"ERROR restore {DRM_DEBUG} to {old}: {e}")


def wait_for_replug():
    print()
    print("Unplug the USB-C monitor, then plug it back in.")
    print("When the picture is back, press Enter here.")
    try:
        input("> ")
    except EOFError:
        sys.exit("no terminal input; run this from a terminal")
    note("operator confirmed replug")


def save_dmesg(outdir):
    try:
        r = subprocess.run(["dmesg"], capture_output=True, text=True)
    except OSError as e:
        note(f"ERROR dmesg: {e}")
        return
    text = r.stdout
    if r.stderr:
        text += "\n[stderr]\n" + r.stderr
    write_text(os.path.join(outdir, "dmesg.txt"), text)
    if r.returncode:
        note(f"ERROR dmesg exit {r.returncode}")
    else:
        note(f"dmesg saved ({len(r.stdout.splitlines())} lines)")


def find_gpu():
    hits = []
    for dev in sorted(glob.glob("/sys/bus/pci/devices/*")):
        try:
            vid = read_text(os.path.join(dev, "vendor")).strip().lower()
            did = read_text(os.path.join(dev, "device")).strip().lower()
        except OSError:
            continue
        if vid == AMD_VENDOR and did == AMD_DEVICE:
            hits.append(dev)
    return hits


def bar5_size(dev):
    # sysfs "resource" lists "start end flags" per BAR, one line each.
    lines = read_text(os.path.join(dev, "resource")).splitlines()
    start, end, _flags = (int(x, 16) for x in lines[5].split())
    return end - start + 1 if end >= start else 0


def dump_registers(outdir):
    hits = find_gpu()
    if len(hits) != 1:
        note(f"ERROR {AMD_VENDOR}:{AMD_DEVICE} devices found: {len(hits)}; no register dump")
        return
    dev = hits[0]
    try:
        size = bar5_size(dev)
    except (OSError, ValueError, IndexError) as e:
        note(f"ERROR reading BAR5 size of {dev}: {e}")
        return
    if size <= 0:
        note(f"ERROR BAR5 of {dev} has no size; no register dump")
        return
    try:
        fd = os.open(os.path.join(dev, "resource5"), os.O_RDONLY)
    except OSError as e:
        note(f"ERROR open resource5: {e}")
        return
    rows = [
        f"# device {os.path.basename(dev)} BAR5 size 0x{size:x}",
        "# NAME absolute_dword value   (absolute_dword = SEG_BASE[BASE_IDX] + offset;"
        " byte = absolute_dword * 4)",
        "# SEG_BASE " + " ".join(f"{k}:0x{v:x}" for k, v in sorted(SEG_BASE.items())),
    ]
    errors = 0
    mm = None
    try:
        mm = mmap.mmap(fd, size, flags=mmap.MAP_SHARED, prot=mmap.PROT_READ)
        for name, off, base in REGS:
            absdw = SEG_BASE.get(base, 0) + off
            byte = absdw * 4
            if base not in SEG_BASE or byte < 0 or byte + 4 > size:
                rows.append(f"{name} 0x{absdw:x} ERR:out-of-range")
                errors += 1
                continue
            val = struct.unpack_from("<I", mm, byte)[0]
            rows.append(f"{name} 0x{absdw:x} 0x{val:08x}")
    except (OSError, ValueError) as e:
        note(f"ERROR mmap resource5: {e}")
        return
    finally:
        if mm is not None:
            mm.close()
        os.close(fd)
    write_text(os.path.join(outdir, "regs.txt"), "\n".join(rows) + "\n")
    note(f"registers: {len(REGS)} read, {errors} out of range")


DPCD_HEADER = "# offset len -> got bytes (hex)"


def dump_dpcd(outdir):
    devs = sorted(glob.glob("/dev/drm_dp_aux*"))
    if not devs:
        note("ERROR no /dev/drm_dp_aux* nodes")
    for dev in devs:
        lines = [f"# {dev}", DPCD_HEADER]
        try:
            fd = os.open(dev, os.O_RDONLY)
        except OSError as e:
            lines.append(f"ERR open: {e}")
            note(f"ERROR open {dev}: {e}")
            fd = None
        if fd is not None:
            try:
                for start, length in DPCD_RANGES:
                    try:
                        os.lseek(fd, start, os.SEEK_SET)
                        data = os.read(fd, length)
                        hexs = " ".join(f"{b:02x}" for b in data)
                        lines.append(f"0x{start:06x} len={length} got={len(data)}: {hexs}")
                    except OSError as e:
                        lines.append(f"0x{start:06x} len={length} ERR: {e}")
                        note(f"ERROR DPCD 0x{start:x} on {dev}: {e}")
            finally:
                os.close(fd)
        try:
            write_text(os.path.join(outdir, f"dpcd_{os.path.basename(dev)}.txt"),
                       "\n".join(lines) + "\n")
        except OSError as e:
            note(f"ERROR write DPCD file for {dev}: {e}")
    note(f"DPCD: {len(devs)} aux device(s)")


def listdir(path):
    try:
        return sorted(os.listdir(path))
    except OSError as e:
        note(f"ERROR listdir {path}: {e}")
        return []


def copy_one(src, dest_root):
    rel = os.path.relpath(src, DEBUGFS_DRI)
    dst = os.path.join(dest_root, rel)
    try:
        with open(src, "rb") as f:
            data = f.read()
    except OSError as e:
        note(f"ERROR read {src}: {e}")
        return
    try:
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        with open(dst, "wb") as f:
            f.write(data)
        note(f"copied {rel} ({len(data)} bytes)")
    except OSError as e:
        note(f"ERROR write {dst}: {e}")


def copy_debugfs(outdir):
    if not os.path.isdir(DEBUGFS_DRI):
        note(f"ERROR {DEBUGFS_DRI} missing (debugfs not mounted?)")
        return
    dest_root = os.path.join(outdir, "debugfs")
    for card_name in listdir(DEBUGFS_DRI):
        card = os.path.join(DEBUGFS_DRI, card_name)
        if not os.path.isdir(card):
            continue
        for entry in listdir(card):
            p = os.path.join(card, entry)
            if os.path.isfile(p) and entry in DEBUGFS_CARD_FILES:
                copy_one(p, dest_root)
            elif os.path.isdir(p):
                for sub in listdir(p):
                    sp = os.path.join(p, sub)
                    if not os.path.isfile(sp):
                        continue
                    if sub in CONNECTOR_FILES or sub.startswith("dp_dsc"):
                        copy_one(sp, dest_root)


def save_uname(outdir):
    parts = []
    try:
        r = subprocess.run(["uname", "-a"], capture_output=True, text=True)
        parts.append(r.stdout.strip())
    except OSError as e:
        note(f"ERROR uname: {e}")
    try:
        parts.append("cmdline: " + read_text("/proc/cmdline").strip())
    except OSError as e:
        note(f"ERROR /proc/cmdline: {e}")
    write_text(os.path.join(outdir, "uname.txt"), "\n".join(parts) + "\n")


def make_tarball(outdir):
    tgz = outdir + ".tar.gz"
    try:
        with tarfile.open(tgz, "w:gz") as tf:
            tf.add(outdir, arcname=os.path.basename(outdir))
        return tgz
    except (OSError, tarfile.TarError) as e:
        note(f"ERROR tarball: {e}")
        return None


def main():
    ap = argparse.ArgumentParser(
        description="Read-only amdgpu DP reference dump. Run with sudo.")
    ap.add_argument("label", nargs="?", help="run label, e.g. normal or flipped")
    ap.add_argument("--list", action="store_true",
                    help="print the register table and exit (no hardware)")
    args = ap.parse_args()

    if args.list:
        sys.exit(list_table())
    if not args.label:
        ap.error("LABEL is required, e.g. sudo python3 dp_dump.py normal")
    if os.geteuid() != 0:
        sys.exit("run with sudo: sudo python3 dp_dump.py LABEL")

    problems = check_table()
    for p in problems:
        note(f"TABLE ERROR: {p}")

    label = re.sub(r"[^A-Za-z0-9_.-]", "_", args.label)
    stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
    outdir = make_outdir(f"dp_dump_{label}_{stamp}")
    note(f"output directory: {outdir}")

    # (1) drm debug on, operator replugs; (2) dmesg; restore debug value.
    old_debug = None
    try:
        old_debug = set_drm_debug()
        wait_for_replug()
        save_dmesg(outdir)
    finally:
        restore_drm_debug(old_debug)

    # (3) registers (read-only BAR5 mmap), (4) DPCD, (5) debugfs and uname.
    dump_registers(outdir)
    dump_dpcd(outdir)
    copy_debugfs(outdir)
    save_uname(outdir)

    write_text(os.path.join(outdir, "run.log"), "\n".join(LOG) + "\n")
    tgz = make_tarball(outdir)
    errors = sum(1 for line in LOG if line.startswith("ERROR") or "TABLE ERROR" in line)

    print()
    print(f"done: {errors} error(s) recorded in run.log")
    print(outdir)
    if tgz:
        print(tgz)


if __name__ == "__main__":
    main()
