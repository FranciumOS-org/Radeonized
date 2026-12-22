#!/usr/bin/env python3
"""Generate the display-pipe write allowlist for pipes 1..3 (3bnd-t, -rbgpudalpipe).

The allowlist is the per-instance registers of display pipes 1, 2 and 3 of
DCN 3.1.2 (HUBP, HUBPREQ, HUBPRET, CNVC cursor, DPP CNVC/DSCL/CM, MPCC and
MPCC_OGAM, MPC output mux, OPP / FMT / DPG / OPPBUF, ODM, OTG, VTG), the power
gate DOMAIN1..3 blocks, and the DCCG clock registers that clock OTG1..3 and
UNIPHY_C (OTGn pixel rate and PHYPLL rate, DP DTO n, DPPCLKn DTO, SYMCLKC).

Selection is by NAME, as in dig2_allow_gen.py, not by address range:

  * a family name followed by an instance digit 1, 2 or 3 and then `_` or end
    (`HUBP2_DCSURF_*`); `HUBPREQ` and `HUBPRET` do not match `HUBP`.
  * a fixed list of DCCG names, generated per instance (`DP_DTO2_PHASE`).
  * DOMAIN1..3 PG_CONFIG / PG_STATUS. DOMAIN0 and DOMAIN16..18 never match.

Excluded on purpose (shared or instance 0; none of them is selected):
  DCCG_DISP_CNTL_REG, DCCG_GATE_DISABLE_CNTL2..4, DP_DTO_DBUF_EN,
  DPPCLK_DTO_CTRL, DSCCLK_DTO_CTRL, DTBCLK_DTO_DBUF_EN, SYMCLK_CGTT_BLK_CTRL_REG,
  SYMCLK32_*, DCCG_VSYNC_OTG*_LATCH_VALUE, DTBCLK_DTO*, ODM_MEM_PWR_CTRL3,
  MPC_RMU*, MPC_DWB*, DCHUBBUB_*, DCN_VM_*, ABM*, AZALIA_*, DC_GPIO_*, HPD*,
  DP_AUX*, DIG*, DP0..DP2, PHY, DMCUB_*, every *0_* / instance 0 name, and
  DOMAIN0 / DOMAIN16..18.

A selected entry that the existing source wall covers (rb_daw_wall_reason in
src/common/rb_dalwrite.h) is EXCLUDED here and listed by --report. The walls
still win; this only keeps the table honest, and tests/dig2-style checks in
tools/hosttest/pipe_test.c fail if the two ever disagree.

Instance numbering is checked against the header, not assumed: for every
family suffix present for instance 0 and 1..3, the four addresses must sit on
one uniform stride, and DOMAIN1..3 must be DOMAIN0 + 2n. A break in that
numbering fails the generator.

    python3 tools/re/pipe_allow_gen.py --out src/common/rb_pipe_allow.h
    python3 tools/re/pipe_allow_gen.py --check src/common/rb_pipe_allow.h
    python3 tools/re/pipe_allow_gen.py --report

--check regenerates in memory and exits 1 on any byte difference.
"""

import argparse
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import dcn_remap_gen as g  # noqa: E402

NEW_HDR = "third_party/linux-ref/dcn_3_1_2_offset.h"
PIPES = (1, 2, 3)

# Per-instance families: NAME + instance digit + (`_` or end).
FAMILIES = (
    "HUBP", "HUBPREQ", "HUBPRET",
    "CNVC_CFG", "CNVC_CUR", "DPP_TOP", "DSCL", "CM",
    # 3bnd-gl: the HUBP half of the cursor, CURSOR0_<pipe>_*. Without it the
    # DAL's pointer on the external display was dropped: CNVC on, no image.
    "CURSOR0_",
    "MPCC", "MPCC_OGAM", "MPC_OUT",
    "OPP_PIPE", "FMT", "DPG", "OPPBUF",
    "ODM", "OTG", "VTG",
)

# DCCG names generated per instance: NAME with {n} replaced by the instance.
DCCG_PER_INSTANCE = (
    "DP_DTO{n}_PHASE", "DP_DTO{n}_MODULO",
    "DPPCLK{n}_DTO_PARAM",
)
# OTG{n}_PIXEL_RATE_CNTL and OTG{n}_PHYPLL_PIXEL_RATE_CNTL are picked up by the
# OTG family above; they are listed here so a missing one is an error.
DCCG_OTG_PER_INSTANCE = ("OTG{n}_PIXEL_RATE_CNTL", "OTG{n}_PHYPLL_PIXEL_RATE_CNTL")
DCCG_SINGLE = ("SYMCLKC_CLOCK_ENABLE",)   # UNIPHY_C's symbol clock (DIG2)
# 3bnd-bq: DC_IP_REQUEST_CNTL (3.1.2 dword 0x3553, BASE_IDX 2). DAL writes it as
# 3.0.2 dword 0x3572; rb_dcn_remap.h maps that to 0x3553. It is a global
# register, not per instance: its write ungates DOMAIN1. Not walled; DOMAIN0 is
# not in this tuple and stays out of the table.
GLOBAL_SINGLE = ("DC_IP_REQUEST_CNTL",)
DOMAIN_PER_INSTANCE = ("DOMAIN{n}_PG_CONFIG", "DOMAIN{n}_PG_STATUS")
# 3bnd-u: per-pipe update locks (VUPDATE_LOCK_SET<n>, BASE_IDX 3). Instance 0
# is SET0 and is never taken; the regex families do not match these names.
LOCK_PER_INSTANCE = (
    "ADR_CFG_CUR_VUPDATE_LOCK_SET{n}", "ADR_CFG_VUPDATE_LOCK_SET{n}",
    "ADR_VUPDATE_LOCK_SET{n}", "CFG_VUPDATE_LOCK_SET{n}", "CUR_VUPDATE_LOCK_SET{n}",
)
# 3bnd-u: OTG1 H/V totals (in the pipe table; the source wall no longer covers
# them, but the pipe-only gate in rb_daw_decide_ext keeps them off every other arm).
OTG_PIPE_ONLY = ("OTG1_OTG_H_TOTAL", "OTG1_OTG_H_BLANK_START_END", "OTG1_OTG_H_SYNC_A",
                 "OTG1_OTG_H_SYNC_A_CNTL", "OTG1_OTG_H_TIMING_CNTL", "OTG1_OTG_V_TOTAL")

# Name prefixes that must never reach the table, even if a future family
# pattern would match them. Checked after selection (check_forbidden).
FORBIDDEN_PREFIX = (
    "DCHUBBUB", "DCN_VM", "DCCG_", "DCHUB", "ABM", "AZ", "DC_GPIO", "HPD",
    "DP_AUX", "DIG", "DP0", "DP1", "DP2_", "DPCS", "RDPCS", "PHY", "DMCUB",
    "DMU", "SMU", "PWRSEQ", "SYMCLK32", "DTBCLK", "DPPCLK_", "DSCCLK",
    "DOMAIN0_", "DOMAIN16", "DOMAIN17", "DOMAIN18", "MPC_RMU", "MPC_DWB",
    "ODM_MEM",
)

# The PANEL / PHY / DMCUB / SMU walls of src/common/rb_dalwrite.h, ported
# verbatim so the exclusion is decided here, in dwords. The C function stays
# the authority; the hosttest checks that no table entry is walled.
WALLS = (
    (0x5de8, 0x624e), (0x3638, 0x36ff),
    (0x5410, 0x542b), (0x4fea, 0x5062), (0x0140, 0x0143), (0x3aa0, 0x3b3f),
    (0x5540, 0x563f), (0x63d0, 0x63ef), (0x5d48, 0x5d4b), (0x5d90, 0x5d93),
)
WALL_POINTS = (0x16273, 0x16274, 0x1628a, 0x5dd6, 0x3616)   # 0x3616 = OTG0_INTERRUPT_DEST (3bnd-u)


def walled(dw):
    for lo, hi in WALLS:
        if lo <= dw <= hi:
            return True
    return dw in WALL_POINTS


def lock_instance(name):
    m = re.match(r"^(?:ADR_CFG_CUR|ADR_CFG|ADR|CFG|CUR)_VUPDATE_LOCK_SET([0-9])$", name)
    return int(m.group(1)) if m else None


def inst_of(name, family):
    m = re.match(r"^%s([0-9])(_|$)" % re.escape(family), name)
    return int(m.group(1)) if m else None


def select(regs):
    """-> {name: (abs dword, BASE_IDX, reason)} for the pipe allowlist."""
    out = {}
    stats = {}

    def take(name, why):
        off, bidx = regs[name]
        if bidx not in g.DEFAULT_BASES:
            sys.exit("error: %s has BASE_IDX %d with no known base" % (name, bidx))
        if name in out:            # already taken by a family; count once
            return
        out[name] = (g.DEFAULT_BASES[bidx] + off, bidx, why)
        stats[why] = stats.get(why, 0) + 1

    for fam in FAMILIES:
        for name in regs:
            if name.startswith(fam) and re.match(r"^%s[0-9](_|$)" % re.escape(fam), name):
                inst = inst_of(name, fam)
                if inst in PIPES:
                    take(name, fam)

    for tmpl in DCCG_PER_INSTANCE + DCCG_OTG_PER_INSTANCE:
        for n in PIPES:
            name = tmpl.format(n=n)
            if name not in regs:
                sys.exit("error: %s is not in %s" % (name, NEW_HDR))
            take(name, "DCCG")

    for tmpl in LOCK_PER_INSTANCE:
        for n in PIPES:
            name = tmpl.format(n=n)
            if name not in regs:
                sys.exit("error: %s is not in %s" % (name, NEW_HDR))
            take(name, "VUPDATE_LOCK")

    for name in GLOBAL_SINGLE:
        if name not in regs:
            sys.exit("error: %s is not in %s" % (name, NEW_HDR))
        take(name, "DCIP")

    for name in DCCG_SINGLE:
        if name not in regs:
            sys.exit("error: %s is not in %s" % (name, NEW_HDR))
        take(name, "DCCG")

    for tmpl in DOMAIN_PER_INSTANCE:
        for n in PIPES:
            name = tmpl.format(n=n)
            if name not in regs:
                sys.exit("error: %s is not in %s" % (name, NEW_HDR))
            take(name, "DOMAIN")

    return out, stats


def instance_digit(name):
    """The instance digit a selected name carries, or None."""
    lk = lock_instance(name)
    if lk is not None:
        return lk
    m = re.match(r"^(?:%s)([0-9])(_|$)" % "|".join(re.escape(f) for f in FAMILIES), name)
    if not m:
        m = re.match(r"^(DP_DTO|DPPCLK|OTG|DOMAIN)([0-9])(_|$)", name)
        if m:
            return int(m.group(2))
        return None
    return int(m.group(1))


def check_forbidden(sel):
    """Every selected name is instance 1..3 (or the one named DCCG single), and
    none starts with a global or instance-0 prefix. Fails the generator, so a
    broadened pattern cannot put instance 0 or a shared register in the table."""
    for name in sel:
        if name in DCCG_SINGLE or name in GLOBAL_SINGLE:
            continue
        digit = instance_digit(name)
        if digit == 0:
            sys.exit("error: %s is instance 0 (the internal panel) and is refused by name" % name)
        if digit not in PIPES:
            sys.exit("error: %s is selected but its instance is %r, not 1..3" % (name, digit))
        for p in FORBIDDEN_PREFIX:
            if name.startswith(p):
                sys.exit("error: %s is selected and starts with forbidden %s" % (name, p))


def verify_numbering(regs):
    """Each family suffix present for instance 0..3 sits on one uniform stride,
    and DOMAIN n = DOMAIN0 + 2n. Returns the number of suffixes checked."""
    checked = 0
    for fam in FAMILIES:
        suffixes = {}
        for name, (off, bidx) in regs.items():
            if re.match(r"^%s[0-3](_|$)" % re.escape(fam), name):
                inst = inst_of(name, fam)
                suf = name[len(fam) + 1:]
                suffixes.setdefault(suf, {})[inst] = g.DEFAULT_BASES[bidx] + off
        for suf, d in suffixes.items():
            if len(d) != 4:
                continue
            deltas = set(d[i + 1] - d[i] for i in range(3))
            if len(deltas) != 1:
                sys.exit("error: %s%s_%s has non-uniform instance stride %s - "
                         "instance numbering is not what this generator assumes"
                         % (fam, "{n}", suf, sorted(deltas)))
            checked += 1
    # Pipe update locks: the five names of each instance sit on one stride (SET0..3).
    for tmpl in LOCK_PER_INSTANCE:
        d = {}
        for n in range(4):
            name = tmpl.format(n=n)
            if name not in regs:
                sys.exit("error: %s missing" % name)
            off, bidx = regs[name]
            d[n] = g.DEFAULT_BASES[bidx] + off
        deltas = set(d[i + 1] - d[i] for i in range(3))
        if len(deltas) != 1:
            sys.exit("error: %s has non-uniform instance stride %s" % (tmpl, sorted(deltas)))
        checked += 1
    for base in ("DOMAIN_PG_CONFIG", "DOMAIN_PG_STATUS"):
        d = {}
        for n in range(4):
            name = "DOMAIN%d_%s" % (n, base.split("_", 1)[1])
            if name not in regs:
                sys.exit("error: %s missing" % name)
            off, bidx = regs[name]
            d[n] = g.DEFAULT_BASES[bidx] + off
        if d[2] - d[1] != 2 or d[3] - d[2] != 2 or d[1] - d[0] != 2:
            sys.exit("error: DOMAIN stride is not 2 per domain: %s" % d)
        checked += 1
    return checked


def verify_wall(regs, sel):
    """3bnd-u: the source wall covers every OTG0 register (every named OTG0_
    entry lies in one walled range), and the OTG1 H/V totals are NOT source-walled
    (they are pipe-only, gated in rb_daw_decide_ext). A miss fails the generator."""
    for name, (off, bidx) in regs.items():
        if name.startswith("OTG0_"):
            ab = g.DEFAULT_BASES[bidx] + off
            if not walled(ab):
                sys.exit("error: %s (0x%05x) is an OTG0 register the PANEL wall does not cover" % (name, ab))
    for name in OTG_PIPE_ONLY:
        off, bidx = regs[name]
        ab = g.DEFAULT_BASES[bidx] + off
        if walled(ab):
            sys.exit("error: %s (0x%05x) is source-walled; it must be pipe-only, not walled" % (name, ab))
        if ab not in {v[0] for v in sel.values()}:
            sys.exit("error: %s (0x%05x) is not in the pipe table" % (name, ab))


def render(sel):
    addrs = sorted(sel.items(), key=lambda kv: kv[1][0])
    lines = []
    lines.append("/* SPDX-License-Identifier: MIT */")
    lines.append("/* GENERATED by tools/re/pipe_allow_gen.py - DO NOT EDIT.")
    lines.append(" *")
    lines.append(" * Per-instance registers of display pipes 1..3 of DCN 3.1.2 (instance 0")
    lines.append(" * is the internal panel and is never listed), the DOMAIN1..3 power gates,")
    lines.append(" * and the DCCG clock registers of OTG1..3, DP DTO 1..3, DPPCLK1..3 and")
    lines.append(" * SYMCLKC, and DC_IP_REQUEST_CNTL (3bnd-bq). As ABSOLUTE BAR5 dword")
    lines.append(" * addresses (base[BASE_IDX] + offset).")
    lines.append(" * Source: %s" % NEW_HDR)
    lines.append(" * Segment bases: %s" % ", ".join(
        "%d=0x%04x" % (k, v) for k, v in sorted(g.DEFAULT_BASES.items())))
    lines.append(" * Entries that the existing source walls cover are left out (see the")
    lines.append(" * generator's report); the walls are not changed here.")
    lines.append(" */")
    lines.append("#ifndef RB_PIPE_ALLOW_H")
    lines.append("#define RB_PIPE_ALLOW_H")
    lines.append("")
    lines.append("#include <stdint.h>")
    lines.append("")
    lines.append("#define RB_PIPE_ALLOW_COUNT %du" % len(addrs))
    lines.append("#define RB_PIPE_ALLOW_LO    0x%04xu" % addrs[0][1][0])
    lines.append("#define RB_PIPE_ALLOW_HI    0x%04xu" % addrs[-1][1][0])
    lines.append("")
    lines.append("/* Sorted by address, unique, so a binary search is valid. */")
    lines.append("static const uint32_t rb_pipe_allow_tbl[RB_PIPE_ALLOW_COUNT] = {")
    for name, (ab, bidx, _why) in addrs:
        lines.append("    0x%04xu, /* %s (BASE_IDX %d) */" % (ab, name, bidx))
    lines.append("};")
    lines.append("")
    lines.append("#endif /* RB_PIPE_ALLOW_H */")
    return "\n".join(lines) + "\n"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--new", default=NEW_HDR)
    ap.add_argument("--out", help="write the header here")
    ap.add_argument("--check", metavar="HEADER",
                    help="fail unless HEADER equals the regenerated table")
    ap.add_argument("--report", action="store_true")
    args = ap.parse_args()

    regs = g.parse(args.new, "reg")
    if not regs:
        print("error: no registers parsed from %s" % args.new, file=sys.stderr)
        return 2

    nsuf = verify_numbering(regs)
    sel, stats = select(regs)
    check_forbidden(sel)
    verify_wall(regs, sel)

    excluded = {n: v for n, v in sel.items() if walled(v[0])}
    # verify_wall above also ran on the full selection.
    for n in excluded:
        del sel[n]
    dup = {}
    for n, v in sel.items():
        dup.setdefault(v[0], []).append(n)
    clash = {a: ns for a, ns in dup.items() if len(ns) > 1}
    if clash:
        sys.exit("error: two names share one address: %s" % clash)

    text = render(sel)

    if args.report:
        print("numbering: %d family suffixes on uniform stride, DOMAIN 2-dword stride" % nsuf)
        for k in sorted(stats):
            print("  %-10s %4d" % (k, stats[k]))
        print("selected: %d entries" % len(sel))
        print("excluded because a source wall covers them: %d" % len(excluded))
        for n, v in sorted(excluded.items(), key=lambda kv: kv[1][0]):
            print("  0x%05x %s" % (v[0], n))
    if args.check:
        have = open(args.check, "r").read()
        if have != text:
            print("error: %s differs from the regenerated allowlist (%d entries)"
                  % (args.check, len(sel)), file=sys.stderr)
            return 1
        print("ok: %s matches %s (%d entries)" % (args.check, args.new, len(sel)))
    if args.out:
        with open(args.out, "w") as fh:
            fh.write(text)
        print("wrote %s (%d entries)" % (args.out, len(sel)))
    if not (args.report or args.check or args.out):
        sys.stdout.write(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
