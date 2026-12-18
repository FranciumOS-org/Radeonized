#!/usr/bin/env python3
"""Decode the PHY snapshots taken around DMCUB phyid-2 transmitter commands (3bnd-ac).

The plugin publishes one blob, RBPhySnap, from src/common/rb_physnap.h:
header, then the first records (in order), then the last records (a ring, slot
order). Each record is one passed transmitter walk: A taken before the DAL's WPTR
write reached the hardware, B taken at the next completed AUX2 DPCD 0x202 read.

    ioreg -rl -c RembrandtGPUPeer -w0 > peer.txt
    python3 tools/re/physnap_decode.py peer.txt          # only registers that differ
    python3 tools/re/physnap_decode.py peer.txt --all    # every register, A and B
    python3 tools/re/physnap_decode.py --self-test

Default output prints, per record, only the registers whose value differs between
A and B. A register not read in A or in B is shown as "not read" (rule 14), never
as a value. A record with no B (superseded, or still pending) is marked.
"""

import argparse
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import aux_decode  # noqa: E402  (blob() reads an ioreg hex blob by name)

VER = 2
HDR_DW = 12
CAP = 32
N = 29
REC_DW = 7 + 2 * N
UNREAD = 0xFFFFFFFF

# Same order as rb_physnap_tbl in src/common/rb_physnap.h: nine safe, then the
# RDPCSTX2 extra list (-rbgpuphyregs). PHY_CNTL6 is in the safe list only.
REGS = [
    ("RDPCSTX2_RDPCSTX_PHY_CNTL6", 0x5FB6),
    ("RDPCSPIPE0_RDPCSPIPE_PHY_CNTL6", 0x6233),
    ("RDPCSPIPE1_RDPCSPIPE_PHY_CNTL6", 0x630B),
    ("UNIPHYC_CHANNEL_XBAR_CNTL", 0x5D32),
    ("PHYCSYMCLK_CLOCK_CNTL", 0x3514),
    ("SYMCLKC_CLOCK_ENABLE", 0x0162),
    ("DIO_LINKC_CNTL", 0x53C6),
    ("DIG2_DIG_BE_CNTL", 0x5770),
    ("DIG2_DIG_BE_EN_CNTL", 0x5771),
    ("RDPCSTX2_RDPCSTX_CNTL", 0x5FA0),
    ("RDPCSTX2_RDPCSTX_CLOCK_CNTL", 0x5FA1),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL0", 0x5FB0),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL1", 0x5FB1),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL2", 0x5FB2),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL3", 0x5FB3),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL4", 0x5FB4),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL5", 0x5FB5),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL7", 0x5FB7),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL8", 0x5FB8),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL9", 0x5FB9),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL10", 0x5FBA),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL11", 0x5FBB),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL12", 0x5FBC),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL13", 0x5FBD),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL14", 0x5FBE),
    ("RDPCSTX2_RDPCSTX_PHY_FUSE0", 0x5FBF),
    ("RDPCSTX2_RDPCSTX_PHY_FUSE1", 0x5FC0),
    ("RDPCSTX2_RDPCSTX_PHY_FUSE2", 0x5FC1),
    ("RDPCSTX2_RDPCSTX_PHY_FUSE3", 0x5FC2),
]


def rec_of(w, base):
    """One record from dwords w[base : base + REC_DW]."""
    r = {
        "seq": w[base + 0],
        "passed": w[base + 1],
        "ms_a": w[base + 2],
        "ms_b": w[base + 3],
        "flags": w[base + 4],
        "amask": w[base + 5],
        "bmask": w[base + 6],
        "a": list(w[base + 7: base + 7 + N]),
        "b": list(w[base + 7 + N: base + 7 + 2 * N]),
    }
    return r


def decode_blob(text):
    """-> (header dict, [records in seq order]); raises on another version."""
    raw = aux_decode.blob(text, "RBPhySnap")
    if raw is None:
        raise ValueError("no RBPhySnap blob")
    w = raw
    if len(w) < HDR_DW or w[8] != VER:
        raise ValueError("RBPhySnap version %s, decoder reads %d" % (w[8] if len(w) > 8 else "?", VER))
    if w[9] != N or w[10] != CAP or w[11] != REC_DW:
        raise ValueError("RBPhySnap layout N=%d cap=%d rec=%d, decoder reads %d/%d/%d"
                         % (w[9], w[10], w[11], N, CAP, REC_DW))
    hdr = {"walks": w[0], "snaps_a": w[1], "snaps_b": w[2], "orphan_b": w[3],
           "dup": w[4], "first_n": w[5], "last_held": w[6], "last_head": w[7]}
    recs = []
    for i in range(hdr["first_n"]):
        recs.append(rec_of(w, HDR_DW + i * REC_DW))
    last_base = HDR_DW + CAP * REC_DW
    held = hdr["last_held"]
    start = hdr["last_head"] % CAP if held == CAP else 0
    for k in range(held):
        slot = (start + k) % CAP
        recs.append(rec_of(w, last_base + slot * REC_DW))
    seen = {}
    for r in recs:
        if r["seq"] != 0:
            seen.setdefault(r["seq"], r)     # the first block and the ring overlap
    return hdr, [seen[s] for s in sorted(seen)]


def fmt_reg(i, a, b):
    name = REGS[i][0]
    if a == UNREAD and b == UNREAD:
        return "%s: not read" % name
    fa = "not read" if a == UNREAD else "%08x" % a
    fb = "not read" if b == UNREAD else "%08x" % b
    return "%s: A=%s B=%s" % (name, fa, fb)


def fmt_record(r, show_all):
    flags = []
    if r["flags"] & 1:
        flags.append("A")
    if r["flags"] & 2:
        flags.append("B")
    head = "#%05d passed=%d A@%dms B@%s flags=%s" % (
        r["seq"], r["passed"], r["ms_a"],
        ("%dms" % r["ms_b"]) if r["flags"] & 2 else "-",
        "".join(flags) or "-")
    lines = [head]
    if not (r["flags"] & 2):
        lines.append("    no B: superseded or still pending")
        return "\n".join(lines)
    diff = 0
    for i in range(N):
        a, b = r["a"][i], r["b"][i]
        if a != b or show_all or (a == UNREAD) != (b == UNREAD):
            lines.append("    " + fmt_reg(i, a, b))
            if a != b:
                diff += 1
    if diff == 0 and not show_all:
        lines.append("    no register differs between A and B")
    return "\n".join(lines)


def decode_text(text, show_all=False):
    hdr, recs = decode_blob(text)
    out = ["RBPhySnap: v%d walks %d A %d B %d orphan_b %d dup %d first %d last %d"
           % (VER, hdr["walks"], hdr["snaps_a"], hdr["snaps_b"], hdr["orphan_b"],
              hdr["dup"], hdr["first_n"], hdr["last_held"])]
    if hdr["walks"] == 0:
        out.append("no walks: -rbgpudmubwin must be in force for the filter walk to run")
    for r in recs:
        out.append(fmt_record(r, show_all))
    return out


# ---- self test -------------------------------------------------------------

def pack_record(r):
    """The layout rb_physnap_pack writes, in Python, for the synthetic blob."""
    w = [0] * REC_DW
    w[0] = r["seq"]
    w[1] = r["passed"]
    w[2] = r["ms_a"]
    w[3] = r["ms_b"]
    w[4] = r["flags"]
    w[5] = r["amask"]
    w[6] = r["bmask"]
    for i in range(N):
        w[7 + i] = r["a"][i]
        w[7 + N + i] = r["b"][i]
    return w


def pack_blob(first, last, last_head, walks, snaps_a, snaps_b):
    w = [0] * (HDR_DW + 2 * CAP * REC_DW)
    w[0] = walks
    w[1] = snaps_a
    w[2] = snaps_b
    w[5] = len(first)
    w[6] = len(last)
    w[7] = last_head
    w[8] = VER
    w[9] = N
    w[10] = CAP
    w[11] = REC_DW
    for i, r in enumerate(first):
        w[HDR_DW + i * REC_DW: HDR_DW + (i + 1) * REC_DW] = pack_record(r)
    base = HDR_DW + CAP * REC_DW
    for slot, r in enumerate(last):
        w[base + slot * REC_DW: base + (slot + 1) * REC_DW] = pack_record(r)
    return w


def as_ioreg(name, w):
    raw = b"".join(struct.pack("<I", v & 0xFFFFFFFF) for v in w)
    return '"%s" = <%s>' % (name, raw.hex())


def self_test():
    fails = 0

    def ck(cond, what):
        nonlocal fails
        if not cond:
            print("FAIL physnap_decode: %s" % what)
            fails += 1

    a = [0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99] + [0x1000 + i for i in range(N - 9)]
    b = [0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x9A] + [0x1000 + i for i in range(N - 9)]   # only reg 8 differs
    rec1 = {"seq": 1, "passed": 2, "ms_a": 100, "ms_b": 200, "flags": 3,
            "amask": 0x1FF, "bmask": 0x1FF, "a": a, "b": b}
    # Record 2: register 2 not read in B, register 0 differs.
    a2 = [0x40, 0x0, 0x0] + [0] * (N - 3)
    b2 = [0x41, UNREAD, 0x0] + [0] * (N - 3)
    rec2 = {"seq": 2, "passed": 1, "ms_a": 300, "ms_b": 400, "flags": 3,
            "amask": 0x1, "bmask": 0x5, "a": a2, "b": b2}
    rec3 = {"seq": 3, "passed": 1, "ms_a": 500, "ms_b": 0, "flags": 1,
            "amask": (1 << N) - 1, "bmask": 0, "a": a, "b": [UNREAD] * N}
    w = pack_blob([rec1, rec2], [rec1, rec2, rec3], last_head=3, walks=3,
                  snaps_a=3, snaps_b=2)
    text = as_ioreg("RBPhySnap", w)
    out = decode_text(text)
    joined = "\n".join(out)
    ck(out[0].startswith("RBPhySnap: v2 walks 3 A 3 B 2"), "header counts read back")
    ck("#00001" in joined and "#00002" in joined and "#00003" in joined,
       "three records, each once")
    ck("DIG2_DIG_BE_EN_CNTL: A=00000099 B=0000009a" in joined,
       "only the differing register is printed (reg 8)")
    ck("RDPCSTX2_RDPCSTX_PHY_CNTL6: A=00000011" not in joined,
       "record 1: an unchanged register (0x11 in A and B) is not printed")
    ck("RDPCSTX2_RDPCSTX_PHY_CNTL6: A=00000040 B=00000041" in joined,
       "record 2: the changed register is printed")
    ck("RDPCSPIPE0_RDPCSPIPE_PHY_CNTL6: A=00000000 B=not read" in joined,
       "record 2: a register read in A but not in B is printed, as not read in B")
    ck("RDPCSTX2_RDPCSTX_PHY_CNTL14: not read" not in joined,
       "record 2: a register not read in either is not printed")
    ck("RDPCSTX2_RDPCSTX_CNTL" not in joined,
       "record 2: an extra register not read in either and not changed is not printed")
    ck("no B: superseded or still pending" in joined, "record 3 without B is marked")
    ck(any("RDPCSTX2_RDPCSTX_PHY_CNTL6: A=00000040" in l for l in
           decode_text(text, show_all=True)), "--all prints every register")
    # The ring: last holds 3 with head 3, so slot order is 0,1,2 and seq 1..3.
    seqs = [int(l[1:6]) for l in out if l.startswith("#")]
    ck(seqs == [1, 2, 3], "records in seq order")
    # A blob of another layout is refused.
    bad = list(w)
    bad[8] = 1
    refused = False
    try:
        decode_blob(as_ioreg("RBPhySnap", bad))
    except ValueError:
        refused = True
    ck(refused, "version 1 blob refused")
    print("physnap_decode: %s (%d failures)" % ("ok" if fails == 0 else "FAILED", fails))
    return 1 if fails else 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("ioreg", nargs="?", help="output of ioreg -rl -c RembrandtGPUPeer -w0")
    ap.add_argument("--all", action="store_true", help="print every register, not only differences")
    ap.add_argument("--self-test", action="store_true")
    args = ap.parse_args(argv)
    if args.self_test:
        return self_test()
    if not args.ioreg:
        ap.error("give an ioreg dump, or --self-test")
    text = open(args.ioreg, "r", errors="replace").read()
    try:
        lines = decode_text(text, show_all=args.all)
    except ValueError as e:
        print("refused: %s" % e)
        return 1
    print("\n".join(lines))
    return 0


if __name__ == "__main__":
    sys.exit(main())
