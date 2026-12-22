#!/usr/bin/env python3
# poke_gen.py - 3dpk: writes src/common/rb_poke_tbl.h, the name-derived tables that
# the runtime register dial (-rbgpudalpoke, tools/rbpoke.m) decides on.
#
#   rb_poke_inst0_tbl  dwords of display instance 0 (PHY0, DIG0, DP0, DOMAIN0, OTG0,
#                      HUBP0, pipe-0 DCCG and DPCS). Writes refused. Reads are not
#                      affected (the snapshot list reads DIG0/DP0 on purpose).
#   rb_poke_io_tbl     indirect or port registers: AUX, *_INDEX, *_DATA. Reads and
#                      writes refused.
#   rb_poke_rd_tbl     READ-ONLY additions (3bu): pipe-0 HUBP0_*, HUBPREQ0_*, HUBPRET0_*,
#                      MPCC0_*, CNVC_CFG0_*, DSCL0_*, VTG0_*, DCHUBBUB_DET0..3_*,
#                      DCHUBBUB_COMPBUF_*, DCHUBBUB_ARB_* (watermark and SAT names only),
#                      DCN_VM_*. Reads allowed, writes refused by the policy.
#   rb_poke_wr_tbl     the only WRITE additions: DCHUBBUB_DET1_CTRL, DCHUBBUB_COMPBUF_CTRL
#                      (3bu) and the DISPLAY hub's GART context 0 (3bnv): DCN_VM_CONTEXT0_CNTL
#                      and DCN_VM_CONTEXT0_PAGE_TABLE_{BASE,START,END}_ADDR_{HI32,LO32}, the
#                      seg-2 dwords 0x3a19..0x3a1f. Nothing else. None is instance 0 or IO.
#   GC_RD              READ-ONLY (3bnv): the graphics hub's GCVM_CONTEXT0 registers, the
#                      reference for the write above. Not in the 3.1.2 header; the raw
#                      offsets are the ones docs/JOURNAL.md (2do) recorded from gc_10_3_0,
#                      SEG0 0x1260, BASE_IDX 0. The MMHUB MMVM_CONTEXT0 names are not here:
#                      no offset header in this tree.
#   RB_POKE_DW_<NAME>  named dwords the hosttest uses, so the test needs no header parse.
#
# Source: third_party/linux-ref/dcn_3_1_2_offset.h. The absolute dword is
# base[BASE_IDX] + offset with the segment bases the other generators use
# (0=0x0012, 1=0x00c0, 2=0x34c0, 3=0x9000, 4=0x2403c00). Sorted, unique.
import re, sys, os

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
HDR = os.path.join(ROOT, "third_party", "linux-ref", "dcn_3_1_2_offset.h")
OUT = os.path.join(ROOT, "src", "common", "rb_poke_tbl.h")
BASES = {0: 0x12, 1: 0xc0, 2: 0x34c0, 3: 0x9000, 4: 0x2403c00}
BAR5_DW = 0x20000

INST0 = ("DIG0_", "DP0_", "DOMAIN0_", "OTG0_", "HUBP0_", "HUBPREQ0_", "HUBPRET0_",
         "DPP0_", "MPCC0_", "CURSOR0_0_", "DP_DTO0_", "DPPCLK0_", "SYMCLKA_",
         "DPCS0_", "RDPCS0_", "RDPCSTX0_", "OPP0_", "CM0_", "FMT0_", "AFMT0_",
         "DSCL0_", "DSCC0_", "ABM0_", "PHY")

RD_PREFIX = ("HUBP0_", "HUBPREQ0_", "HUBPRET0_", "MPCC0_", "CNVC_CFG0_", "DSCL0_",
             "VTG0_", "DCHUBBUB_DET0_", "DCHUBBUB_DET1_", "DCHUBBUB_DET2_",
             "DCHUBBUB_DET3_", "DCHUBBUB_COMPBUF_", "DCN_VM_")
RD_ARB_PREFIX = "DCHUBBUB_ARB_"
RD_ARB_KEYS = ("WATERMARK", "SAT")
CTX0_WR = ("DCN_VM_CONTEXT0_CNTL",
           "DCN_VM_CONTEXT0_PAGE_TABLE_BASE_ADDR_HI32",
           "DCN_VM_CONTEXT0_PAGE_TABLE_BASE_ADDR_LO32",
           "DCN_VM_CONTEXT0_PAGE_TABLE_START_ADDR_HI32",
           "DCN_VM_CONTEXT0_PAGE_TABLE_START_ADDR_LO32",
           "DCN_VM_CONTEXT0_PAGE_TABLE_END_ADDR_HI32",
           "DCN_VM_CONTEXT0_PAGE_TABLE_END_ADDR_LO32")
# 3bnd-gw: the external port's hot-plug registers, to try the handshake live.
HPD2_WR = ("HPD2_DC_HPD_INT_CONTROL",)
HPD2_RD = ("HPD2_DC_HPD_INT_STATUS",)
WR_EXACT = ("DCHUBBUB_DET1_CTRL", "DCHUBBUB_COMPBUF_CTRL") + CTX0_WR + HPD2_WR
GC_SEG0 = 0x1260
GC_RD = (("GCVM_CONTEXT0_CNTL", 0x15fc),
         ("GCVM_CONTEXT0_PAGE_TABLE_BASE_ADDR_LO32", 0x1667),
         ("GCVM_CONTEXT0_PAGE_TABLE_BASE_ADDR_HI32", 0x1668),
         ("GCVM_CONTEXT0_PAGE_TABLE_START_ADDR_LO32", 0x1687),
         ("GCVM_CONTEXT0_PAGE_TABLE_START_ADDR_HI32", 0x1688),
         ("GCVM_CONTEXT0_PAGE_TABLE_END_ADDR_LO32", 0x16a7),
         ("GCVM_CONTEXT0_PAGE_TABLE_END_ADDR_HI32", 0x16a8))
TEST_NAMES = ("DCHUBBUB_DET0_CTRL", "DCHUBBUB_DET1_CTRL", "DCHUBBUB_COMPBUF_CTRL",
              "HUBP0_DCSURF_SURFACE_CONFIG", "MPCC0_MPCC_CONTROL", "VTG0_CONTROL") \
    + CTX0_WR + tuple(n for n, _ in GC_RD)

def is_io(name):
    return ("AUX" in name) or name.endswith("_INDEX") or name.endswith("_DATA") \
        or name.startswith("MM_") or name.startswith("PCIE_")

def is_rd(name):
    if name.startswith(RD_PREFIX):
        return True
    if name in HPD2_RD:
        return True
    return name.startswith(RD_ARB_PREFIX) and any(k in name for k in RD_ARB_KEYS)

def main():
    t = open(HDR).read()
    regs = dict((m.group(1), int(m.group(2), 16))
                for m in re.finditer(r'#define reg(\w+)\s+0x([0-9a-fA-F]+)\b', t))
    idx = dict((m.group(1), int(m.group(2)))
               for m in re.finditer(r'#define reg(\w+)_BASE_IDX\s+(\d+)', t))
    inst0, io, rd, wr = {}, {}, {}, {}
    dwof = {}
    for name, off in regs.items():
        if name not in idx or idx[name] not in BASES:
            continue
        dw = BASES[idx[name]] + off
        if dw == 0 or dw >= BAR5_DW:
            continue
        dwof[name] = dw
        if name.startswith(INST0):
            inst0.setdefault(dw, name)
        if is_io(name):
            io.setdefault(dw, name)
        elif is_rd(name):
            rd.setdefault(dw, name)
    for name, raw in GC_RD:
        dw = GC_SEG0 + raw
        dwof[name] = dw
        rd.setdefault(dw, name)
    for name in WR_EXACT:
        if name not in dwof:
            sys.exit("poke_gen: %s not in the 3.1.2 header" % name)
        wr.setdefault(dwof[name], name)
    for d, n in wr.items():
        if d in inst0 or d in io:
            sys.exit("poke_gen: write-list %s is instance 0 or IO" % n)
    for d, n in rd.items():
        if d in io:
            sys.exit("poke_gen: read-list %s is IO" % n)
    def emit(f, tname, d):
        keys = sorted(d)
        f.write("static const uint32_t %s[%d] = {\n" % (tname, len(keys)))
        for k in keys:
            f.write("    0x%05xu, /* %s */\n" % (k, d[k]))
        f.write("};\n")
        return len(keys)
    with open(OUT, "w") as f:
        f.write("/* SPDX-License-Identifier: MIT */\n")
        f.write("/* GENERATED by tools/re/poke_gen.py - DO NOT EDIT.\n")
        f.write(" * Name-derived dword tables for the runtime register dial (3dpk, 3bu).\n")
        f.write(" * Source: third_party/linux-ref/dcn_3_1_2_offset.h, and GC_RD (GCVM_CONTEXT0,\n * gc_10_3_0 seg0). Absolute BAR5 dwords.\n */\n")
        f.write("#ifndef RB_POKE_TBL_H\n#define RB_POKE_TBL_H\n\n#include <stdint.h>\n\n")
        n0 = emit(f, "rb_poke_inst0_tbl", inst0)
        f.write("#define RB_POKE_INST0_COUNT %du\n\n" % n0)
        n1 = emit(f, "rb_poke_io_tbl", io)
        f.write("#define RB_POKE_IO_COUNT %du\n\n" % n1)
        nr = emit(f, "rb_poke_rd_tbl", rd)
        f.write("#define RB_POKE_RD_COUNT %du\n\n" % nr)
        nw = emit(f, "rb_poke_wr_tbl", wr)
        f.write("#define RB_POKE_WR_COUNT %du\n\n" % nw)
        for name in TEST_NAMES:
            if name not in dwof:
                sys.exit("poke_gen: test name %s not in the 3.1.2 header" % name)
            f.write("#define RB_POKE_DW_%s 0x%05xu\n" % (name, dwof[name]))
        f.write("\n#endif /* RB_POKE_TBL_H */\n")
    print("inst0 %d io %d rd %d wr %d -> %s" % (len(inst0), len(io), len(rd), len(wr), OUT))

if __name__ == "__main__":
    sys.exit(main())
