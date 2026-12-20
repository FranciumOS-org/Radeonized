#!/usr/bin/env python3
"""Decode RBRangeLog (3bnd-eh): the validateTimingRange offers recorded under -rbgpu1080.

The plugin publishes one ioreg blob, RBRangeLog, laid out by src/common/rb_rangelog.h (version 1):
an 8-dword header, then the distinct offers in first-seen order. An offer is one record when
(active H, active V, pclk, result, third argument) match; the record counts the rest. Each record
keeps the RAW timing prefix (0x60 bytes) and range prefix (0x100 bytes) of its FIRST offer.

What the record says about the c7 (0xe00002c7) from validateDetailedTiming (0xbf9c2a6, 25G342):
  validateTimingRange returned 0 -> 0xbf9c67b jumps to the block at 0xbf9c538, which logs and
  returns c7. That block is also the target of the isTimingDownScaled rejection (0xbf9c52f), so a
  c7 with NO record here at 1920x1080 is the down-scale path or the interlaced path (0xbf9c3e5),
  not the range. A 1920x1080 record with result 0 confirms the range path.

REPLAY. The decoder re-runs validateTimingRange's compares, in the order the disassembly makes
them, on the recorded bytes, and names the first check that fails. It checks the replay against
the recorded result: a disagreement means the instrument or the reading is wrong (rule 16), and
the script says so rather than picking one. The replay is exact for the first offer of a key; a
later offer with the same key can differ only in the bytes the key does not hold.

    ioreg -rl -c RembrandtGPUPeer -w0 > peer.txt
    python3 tools/re/rangelog_decode.py peer.txt            # summary + every record
    python3 tools/re/rangelog_decode.py peer.txt --summary  # summary only
    python3 tools/re/rangelog_decode.py --self-test
"""

import argparse
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import aux_decode  # noqa: E402  (blob() reads an ioreg hex blob by name)

VER = 1
HDR_DW = 8
CAP = 16
TIMING_DW = 24
RANGE_DW = 64
REC_HDR_DW = 11
REC_DW = REC_HDR_DW + TIMING_DW + RANGE_DW          # 99
MASK64 = (1 << 64) - 1
MASK32 = (1 << 32) - 1
TGT = (1920, 1080)

# (timing offset, range hi offset, range lo offset): the order validateTimingRange compares them.
BOUNDS = [
    (0x40, 0x74, 0x70, "H active"),
    (0x44, 0x7c, 0x78, "+0x44"),
    (0x48, 0x84, 0x80, "+0x48"),
    (0x4c, 0x8c, 0x88, "+0x4c"),
    (0x50, 0x94, 0x90, "V active"),
    (0x54, 0x9c, 0x98, "+0x54"),
    (0x58, 0xa4, 0xa0, "+0x58"),
]


def u32_at(dw, off):
    return dw[off // 4]


def u64_at(dw, off):
    return dw[off // 4] | (dw[off // 4 + 1] << 32)


def replay(rec):
    """Re-run validateTimingRange on the recorded prefixes. Returns (ret, first failing check)."""
    t, r = rec["timing"], rec["range"]
    n = 1 if rec["n3"] == 0 else rec["n3"]          # cmp $1,%edx; adc $0,%edx
    pclk = u64_at(t, 0x28)
    if pclk > (u64_at(r, 0x28) * n) & MASK64:
        return 0, "pclk > max*n"
    if pclk < (u64_at(r, 0x20) * n) & MASK64:
        return 0, "pclk < min*n"
    for toff, hi, lo, name in BOUNDS:
        v = u32_at(t, toff)
        if v > u32_at(r, hi):
            return 0, "%s > hi (r+%#x)" % (name, hi)
        if v < u32_at(r, lo):
            return 0, "%s < lo (r+%#x)" % (name, lo)
    hact = u32_at(t, 0x40)
    vact = u32_at(t, 0x50)
    hmask = ((r[0x60 // 4] >> (8 * (0x60 % 4))) & 0xFF) - 1 & MASK32
    if hact & hmask:
        return 0, "H granularity (byte +0x60)"
    vmask = ((r[0x64 // 4] >> (8 * (0x64 % 4))) & 0xFF) - 1 & MASK32
    return (1 if (vact & vmask) == 0 else 0), ("V granularity (byte +0x64)" if (vact & vmask) else "none")


def rec_of(w, off):
    meta_hact, meta_vact, ret, n3, plo, phi, count, s0, s1, u0, u1 = w[off:off + REC_HDR_DW]
    timing = w[off + REC_HDR_DW:off + REC_HDR_DW + TIMING_DW]
    rng = w[off + REC_HDR_DW + TIMING_DW:off + REC_DW]
    return {
        "hact": meta_hact, "vact": meta_vact, "ret": ret, "n3": n3,
        "pclk": plo | (phi << 32), "count": count,
        "seq_first": s0, "seq_last": s1, "up_first": u0, "up_last": u1,
        "timing": timing, "range": rng,
    }


def decode_text(w, show_records=True):
    if len(w) < HDR_DW or w[0] != VER:
        return "RBRangeLog: not version %d (got %r)" % (VER, w[0] if w else None)
    total, kept, dropped, calls_1080, fail_1080, cap, rec_dw = w[1], w[2], w[3], w[4], w[5], w[6], w[7]
    if rec_dw != REC_DW or cap != CAP:
        return "RBRangeLog: layout %d/%d does not match this decoder (%d/%d)" % (cap, rec_dw, CAP, REC_DW)
    out = []
    out.append("RBRangeLog v%d: offers %d, distinct kept %d, dropped %d" % (VER, total, kept, dropped))
    out.append("1920x1080 offers %d, of which returned 0 (range fail) %d" % (calls_1080, fail_1080))
    if calls_1080 == 0:
        out.append("  no 1080p offer reached validateTimingRange: the c7 is not the range path "
                   "(down-scale 0xbf9c52f or interlaced 0xbf9c3e5 path, rule 14: check diag rng_calls)")
    elif fail_1080:
        out.append("  a 1080p offer failed the range: the range path (0xbf9c67b -> 0xbf9c538) is CONFIRMED")
    else:
        out.append("  1080p offers reached the range and passed: the range path is RULED OUT for these offers")
    if not show_records:
        return "\n".join(out)
    for i in range(kept):
        rec = rec_of(w, HDR_DW + i * REC_DW)
        rep_ret, first = replay(rec)
        hz = rec["pclk"]
        out.append("")
        out.append("#%d %dx%d pclk %d (%.3f MHz) n=%d ret=%d count=%d seq %d..%d up %d..%d ms" % (
            i, rec["hact"], rec["vact"], hz, hz / 1e6, rec["n3"], rec["ret"], rec["count"],
            rec["seq_first"], rec["seq_last"], rec["up_first"], rec["up_last"]))
        r = rec["range"]
        out.append("  range: min pclk %d, max pclk %d (x n); H lo/hi %d/%d (+0x70/+0x74); "
                   "V lo/hi %d/%d (+0x90/+0x94); gran H byte %d V byte %d" % (
                       u64_at(r, 0x20), u64_at(r, 0x28), u32_at(r, 0x70), u32_at(r, 0x74),
                       u32_at(r, 0x90), u32_at(r, 0x94),
                       (r[0x60 // 4] >> 0) & 0xFF, (r[0x64 // 4] >> 0) & 0xFF))
        if rep_ret == rec["ret"]:
            out.append("  replay ret=%d agrees; first failing check: %s" % (rep_ret, first))
        else:
            out.append("  replay ret=%d DISAGREES with recorded ret=%d (first check: %s): "
                       "suspect the instrument or the bytes (rule 16)" % (rep_ret, rec["ret"], first))
        out.append("  raw range (dwords):")
        for k in range(0, RANGE_DW, 8):
            out.append("    +%#05x  " % (4 * k) + " ".join("%08x" % v for v in r[k:k + 8]))
    return "\n".join(out)


def self_test():
    w = [0] * (HDR_DW + CAP * REC_DW)
    w[0], w[1], w[2], w[3], w[4], w[5], w[6], w[7] = VER, 3, 1, 0, 2, 1, CAP, REC_DW
    off = HDR_DW
    t = [0] * TIMING_DW
    t[0x40 // 4] = 1920
    t[0x50 // 4] = 1080
    t[0x28 // 4] = 148500000
    rng = [0] * RANGE_DW
    rng[0x20 // 4] = 25000000                       # min pclk
    rng[0x28 // 4] = 120000000                      # max pclk: 148.5 MHz is above it
    rng[0x70 // 4] = 640
    rng[0x74 // 4] = 1920                           # H hi: 1920 passes
    rng[0x78 // 4] = 0
    rng[0x7c // 4] = 4000
    rng[0x80 // 4] = 0
    rng[0x84 // 4] = 4000
    rng[0x88 // 4] = 0
    rng[0x8c // 4] = 4000
    rng[0x90 // 4] = 480
    rng[0x94 // 4] = 1200
    rng[0x98 // 4] = 0
    rng[0x9c // 4] = 4000
    rng[0xa0 // 4] = 0
    rng[0xa4 // 4] = 4000
    rng[0x60 // 4] = 1                              # H granularity 1: any H passes
    rng[0x64 // 4] = 1
    w[off:off + REC_DW] = [1920, 1080, 0, 1, 148500000 & MASK32, 0, 2, 5, 9, 100, 200] + t + rng
    rec = rec_of(w, off)
    ok = 1
    rep, first = replay(rec)
    if rep != 0 or "pclk > max" not in first:
        print("FAIL: replay should fail on pclk above max*n, got %d (%s)" % (rep, first))
        ok = 0
    rng[0x28 // 4] = 200000000                      # max now admits 148.5 MHz
    w[off + REC_HDR_DW + TIMING_DW:off + REC_DW] = rng
    rec = rec_of(w, off)
    rep, first = replay(rec)
    if rep != 1:
        print("FAIL: replay should pass with a wider pclk range, got %d (%s)" % (rep, first))
        ok = 0
    rec["n3"] = 2                                   # max*2 = 400 MHz, min*2 = 50 MHz: still passes
    rep, first = replay(rec)
    if rep != 1:
        print("FAIL: third argument 2 scales the range, got %d (%s)" % (rep, first))
        ok = 0
    t2 = list(t)
    t2[0x50 // 4] = 1081                            # 1081 & (1-1) == 0 still: granularity 1 passes
    rec["n3"] = 1
    rec["timing"] = t2
    rng2 = list(rng)
    rng2[0x64 // 4] = 8                             # V granularity 8: 1081 & 7 != 0 -> fail
    rec["range"] = rng2
    rep, first = replay(rec)
    if rep != 0 or "V granularity" not in first:
        print("FAIL: V granularity should fail 1081 at 8, got %d (%s)" % (rep, first))
        ok = 0
    text = decode_text(w)
    if "CONFIRMED" not in text and "RULED OUT" not in text and "no 1080p" not in text:
        print("FAIL: summary names neither confirmation nor ruling-out")
        ok = 0
    if "DISAGREES" not in decode_text(w):
        print("FAIL: a recorded ret that the replay contradicts must be flagged")
        ok = 0
    print("rangelog_decode self-test: %s" % ("ok" if ok else "FAILED"))
    return 0 if ok else 1


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("peer", nargs="?", help="ioreg dump of RembrandtGPUPeer")
    ap.add_argument("--summary", action="store_true", help="summary only, no records")
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args(argv)
    if a.self_test:
        return self_test()
    if not a.peer:
        ap.error("give the ioreg dump, or --self-test")
    with open(a.peer, "r", errors="replace") as f:
        text = f.read()
    w = aux_decode.blob(text, "RBRangeLog")
    if w is None:
        print("RBRangeLog not found in %s (rule 14: no blob is not a result; check rng_armed / rng_routed)" % a.peer)
        return 1
    print(decode_text(w, show_records=not a.summary))
    return 0


if __name__ == "__main__":
    sys.exit(main())
