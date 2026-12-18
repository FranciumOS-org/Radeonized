#!/usr/bin/env python3
"""Decode the display-mode validation log recorded under -rbgpudal (3bnd-bg, 3bi).

The plugin publishes one ioreg blob, RBModeLog, laid out by src/common/rb_modelog.h
(version 2): a 12-dword header, then the distinct records in first-seen order.
Two offers are one record when kind, fb, flags, ret and the 0x58 timing bytes all
match; the record counts them (count, first and last seq and uptime).

Every record keeps the RAW 0x58 bytes of the timing it was offered, read as
IODetailedTimingInformationV2 (third_party/MacKernelSDK/Headers/IOKit/graphics/
IOGraphicsTypes.h, struct at line 471). For DT with argument 0xcc the bytes start
at +0x2c of the first argument (IOFBDisplayModeDescription); the record already
holds them from there. For ATI the record also keeps the 0x18 bytes of
IODisplayModeInformation.

    ioreg -rl -c RembrandtGPUPeer -w0 > peer.txt
    python3 tools/re/modelog_decode.py peer.txt            # summary + every record
    python3 tools/re/modelog_decode.py peer.txt --summary  # summary only
    python3 tools/re/modelog_decode.py --self-test

Kinds: DT validateDetailedTiming, NTB validateNativeTimingBandwidth, ATI
addTimingInfo (accepted by the validate chain), SM validateTimingForSafeMode.
A record's `ret` is the hooked function's return value, shown as found. Nothing
here names what a code means (rule 13: read the code that sets it first).
"""

import argparse
import os
import struct
import sys
from collections import Counter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import aux_decode  # noqa: E402  (blob() reads an ioreg hex blob by name)

VER = 2
HDR_DW = 12
CAP = 224
RAW_DW = 22
INFO_DW = 6
REC_HDR_DW = 10                                  # meta ret count seq_first seq_last up_first up_last arg_lo arg_hi out
REC_DW = REC_HDR_DW + RAW_DW + INFO_DW           # 38
KIND = {1: "DT", 2: "NTB", 3: "ATI", 4: "SM"}
F_RAW, F_INFO, F_FB, F_LINK, F_REF = 1, 2, 4, 8, 16
FB_NONE = 0xFF
DT_CC_ARG = 0xCC
DT_CC_OFF = 0x2C


def rec_of(w, off):
    meta, ret, count, s0, s1, u0, u1, alo, ahi, out = w[off:off + REC_HDR_DW]
    raw = w[off + REC_HDR_DW:off + REC_HDR_DW + RAW_DW]
    info = w[off + REC_HDR_DW + RAW_DW:off + REC_DW]
    return {
        "kind": meta & 0xFF,
        "fb": (meta >> 8) & 0xFF,
        "flags": (meta >> 16) & 0xFFFF,
        "ret": ret,
        "count": count,
        "seq_first": s0,
        "seq_last": s1,
        "up_first": u0,
        "up_last": u1,
        "arg": (ahi << 32) | alo,
        "out": out,
        "raw": raw,
        "info": info,
    }


def timing_fields(raw):
    """IODetailedTimingInformationV2 prefix, read at its own offsets (SDK line 471)."""
    b = struct.pack("<%dI" % RAW_DW, *raw)
    u32 = lambda o: struct.unpack_from("<I", b, o)[0]
    pclk = struct.unpack_from("<Q", b, 0x28)[0]
    hact, hblk = u32(0x40), u32(0x44)
    vact, vblk = u32(0x50), u32(0x54)
    htot, vtot = hact + hblk, vact + vblk
    hz = round(pclk / (htot * vtot), 3) if htot and vtot else None
    return {
        "scaler_flags": u32(0x14),
        "hscaled": u32(0x18),
        "vscaled": u32(0x1C),
        "sig_config": u32(0x20),
        "hact": hact, "hblk": hblk,
        "vact": vact, "vblk": vblk,
        "pclk": pclk,
        "htot": htot, "vtot": vtot, "hz": hz,
    }


def info_fields(info):
    """IODisplayModeInformation as populateAndSave wrote it (+0x00..+0x13)."""
    b = struct.pack("<%dI" % INFO_DW, *info)
    size = struct.unpack_from("<Q", b, 0)[0]
    return {
        "size_h": size & 0xFFFFFFFF,
        "size_v": size >> 32,
        "rate_word": struct.unpack_from("<I", b, 0x8)[0],   # refresh << 16
        "h_byte": struct.unpack_from("<I", b, 0xC)[0],
        "flags10": b[0x10],
        "flags12": b[0x12],
    }


def parse(w):
    """-> (header dict, [records in first-seen order]). None if not this layout."""
    if w is None or len(w) < HDR_DW:
        return None
    if w[0] != VER:
        return None
    hdr = {
        "ver": w[0], "total": w[1], "n": w[2], "cap": w[3], "dropped": w[4],
        "n_dt": w[8], "n_ntb": w[9], "n_ati": w[10], "n_sm": w[11],
    }
    if hdr["n"] > CAP or len(w) < HDR_DW + hdr["n"] * REC_DW:
        return None
    recs = [rec_of(w, HDR_DW + i * REC_DW) for i in range(hdr["n"])]
    return hdr, recs


def describe(r, idx=0):
    kind = KIND.get(r["kind"], "?%d" % r["kind"])
    fb = "-" if r["fb"] == FB_NONE else str(r["fb"])
    fl = r["flags"]
    line = "#%-4d %-3s fb=%-2s flags=%#06x ret=%#010x count=%-6d seq %d..%d up %d..%d" % (
        idx, kind, fb, fl, r["ret"], r["count"], r["seq_first"], r["seq_last"],
        r["up_first"], r["up_last"])
    if r["kind"] == 1:
        line += "  DT arg=%#x (%s)" % (r["arg"], "timing at +0x2c" if r["arg"] == DT_CC_ARG else "timing at +0")
    elif r["kind"] == 4:
        line += "  idx=%d" % (r["arg"] & 0xFF)
    if r["flags"] & F_REF:
        line += "  out=%#x" % r["out"]
    if r["flags"] & F_RAW:
        t = timing_fields(r["raw"])
        line += ("\n      timing: active %dx%d  blank H%d V%d  total %dx%d  pclk %d  hz %s"
                 "  scaled %dx%d  scaler_flags %#x sig_config %#x") % (
            t["hact"], t["vact"], t["hblk"], t["vblk"], t["htot"], t["vtot"],
            t["pclk"], t["hz"], t["hscaled"], t["vscaled"], t["scaler_flags"], t["sig_config"])
    else:
        line += "\n      timing: NOT COPIED (flag clear)"
    if r["flags"] & F_INFO:
        i = info_fields(r["info"])
        line += "\n      info:   size %dx%d  rate_word %#x  h_byte %#x  flags10 %#x flags12 %#x" % (
            i["size_h"], i["size_v"], i["rate_word"], i["h_byte"], i["flags10"], i["flags12"])
    return line


def summary(hdr, recs):
    out = []
    out.append("total offers %d (DT %d, NTB %d, ATI %d, SM %d); distinct records %d of %d; "
               "distinct offers with no slot %d" % (
                   hdr["total"], hdr["n_dt"], hdr["n_ntb"], hdr["n_ati"], hdr["n_sm"],
                   hdr["n"], hdr["cap"], hdr["dropped"]))
    if hdr["dropped"]:
        out.append("  table full: records after the %d kept are not in this blob" % hdr["cap"])
    dt = [r for r in recs if r["kind"] == 1 and r["flags"] & F_RAW]
    ati = [r for r in recs if r["kind"] == 3 and r["flags"] & F_RAW]
    if dt:
        c = Counter()
        for r in dt:
            t = timing_fields(r["raw"])
            c[(t["hact"], t["vact"], t["hz"], r["ret"])] += r["count"]
        out.append("DT candidates by (active, hz, ret), offers:")
        for (h, v, hz, ret), n in sorted(c.items(), key=lambda kv: (-kv[0][0], -kv[0][1])):
            out.append("  %5dx%-5d %8s Hz  ret %#010x  x%d" % (h, v, hz, ret, n))
    if ati:
        c = Counter()
        for r in ati:
            t = timing_fields(r["raw"])
            c[(t["hact"], t["vact"], t["hz"], "linked" if r["flags"] & F_LINK else "unlinked")] += r["count"]
        out.append("ATI accepted (active, hz, link), offers:")
        for (h, v, hz, link), n in sorted(c.items(), key=lambda kv: (-kv[0][0], -kv[0][1])):
            out.append("  %5dx%-5d %8s Hz  %s  x%d" % (h, v, hz, link, n))
    sm = [r for r in recs if r["kind"] == 4]
    if sm:
        c = Counter()
        for r in sm:
            c[(r["arg"] & 0xFF, r["ret"] & 0xFF)] += r["count"]
        out.append("SM validateTimingForSafeMode (idx, ret&0xff), offers:")
        for (idx, ret), n in sorted(c.items()):
            out.append("  fb %d -> %#04x  x%d" % (idx, ret, n))
    return "\n".join(out)


def self_test():
    w = [0] * (HDR_DW + CAP * REC_DW)
    w[0], w[1], w[2], w[3], w[4] = VER, 7, 3, CAP, 2
    w[8], w[9], w[10], w[11] = 6, 0, 1, 0

    def put(i, kind, fb, flags, ret, count, s0, s1, raw=None, info=None, arg=0, out=0):
        off = HDR_DW + i * REC_DW
        w[off + 0] = kind | (fb << 8) | (flags << 16)
        w[off + 1] = ret
        w[off + 2] = count
        w[off + 3] = s0
        w[off + 4] = s1
        w[off + 5] = 100
        w[off + 6] = 200
        w[off + 7] = arg & 0xFFFFFFFF
        w[off + 8] = arg >> 32
        w[off + 9] = out
        for k in range(RAW_DW):
            w[off + REC_HDR_DW + k] = raw[k] if raw else 0
        for k in range(INFO_DW):
            w[off + REC_HDR_DW + RAW_DW + k] = info[k] if info else 0

    def timing_dw(h, v, ht, vt, pclk):
        b = bytearray(RAW_DW * 4)
        struct.pack_into("<I", b, 0x40, h)
        struct.pack_into("<I", b, 0x44, ht - h)
        struct.pack_into("<I", b, 0x50, v)
        struct.pack_into("<I", b, 0x54, vt - v)
        struct.pack_into("<Q", b, 0x28, pclk)
        struct.pack_into("<I", b, 0x18, h)      # scaled, equal here
        struct.pack_into("<I", b, 0x1C, v)
        return list(struct.unpack("<%dI" % RAW_DW, bytes(b)))

    t720 = timing_dw(720, 576, 864, 625, 27000000)
    t800 = timing_dw(800, 600, 1056, 628, 40000000)
    put(0, 1, 1, F_RAW | F_FB, 0xE00002E6, 5, 1, 9, t720, arg=0xCC)
    put(1, 1, 1, F_RAW | F_FB, 0xE00002E6, 1, 2, 2, t800, arg=0)
    put(2, 3, FB_NONE, F_RAW | F_INFO | F_LINK, 0, 2, 3, 8, t720,
        [0x240, 576, 0x12345678, 0, 0, 0])   # IODisplayModeInformation size is u64: H low, V high

    hdr, recs = parse(w)
    ck = []
    ck.append(hdr["total"] == 7 and hdr["n"] == 3 and len(recs) == 3)
    ck.append(recs[0]["count"] == 5 and recs[0]["seq_first"] == 1 and recs[0]["seq_last"] == 9)
    tf = timing_fields(recs[0]["raw"])
    ck.append(tf["hact"] == 720 and tf["vact"] == 576 and tf["htot"] == 864 and tf["vtot"] == 625)
    ck.append(tf["hz"] == 50.0 and tf["pclk"] == 27000000)
    ck.append(timing_fields(recs[1]["raw"])["hz"] == round(40000000 / (1056 * 628), 3))
    ck.append(recs[2]["kind"] == 3 and recs[2]["flags"] & F_LINK)
    inf = info_fields(recs[2]["info"])
    ck.append(inf["size_h"] == 0x240 and inf["size_v"] == 576 and inf["rate_word"] == 0x12345678)
    ck.append("DT candidates" in summary(hdr, recs) and "ATI accepted" in summary(hdr, recs))
    ck.append("x5" in summary(hdr, recs))             # the 720x576 record's count reaches the summary
    ck.append("timing at +0x2c" in describe(recs[0]))
    w[2] = CAP + 1
    ck.append(parse(w) is None)                       # a count past the cap is not this layout
    bad = [i for i, v in enumerate(ck) if not v]
    if bad:
        print("FAIL self-test: checks %s" % bad)
        return 1
    print("self-test: %d checks passed" % len(ck))
    return 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("ioreg_text", nargs="?", help="output of ioreg -rl -c RembrandtGPUPeer -w0")
    ap.add_argument("--summary", action="store_true", help="print the summary only")
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args()
    if a.self_test:
        return self_test()
    if not a.ioreg_text:
        ap.error("ioreg_text is required unless --self-test")
    with open(a.ioreg_text, "r", errors="replace") as f:
        text = f.read()
    words = aux_decode.blob(text, "RBModeLog")
    parsed = parse(words)
    if parsed is None:
        print("no RBModeLog blob (or not version %d): the route did not run, or the boot was not armed" % VER)
        return 1
    hdr, recs = parsed
    print(summary(hdr, recs))
    if not a.summary:
        print()
        for i, r in enumerate(recs):
            print(describe(r, i))
    return 0


if __name__ == "__main__":
    sys.exit(main())
