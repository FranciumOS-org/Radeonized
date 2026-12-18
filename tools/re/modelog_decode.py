#!/usr/bin/env python3
"""Decode the display-mode validation log recorded under -rbgpudal (3bnd-bg).

The plugin publishes one ioreg blob, RBModeLog, laid out by src/common/rb_modelog.h:
a 12-dword header, the first records in order, then the last records as a ring
(slot order; last_head is the next slot written, so the oldest kept record is at
last_head when the ring is full).

Every record keeps the RAW 0x58 bytes of the AmdDetailedTimingInformation it was
offered and, for ATI, the 0x18 bytes of IODisplayModeInformation. The fields
below are read from those raw bytes with the offsets named in rb_modelog.h, so a
wrong offset here can be fixed without a boot.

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

VER = 1
HDR_DW = 12
FIRST_CAP = 128
LAST_CAP = 128
RAW_DW = 22
INFO_DW = 6
REC_HDR_DW = 7
REC_DW = REC_HDR_DW + RAW_DW + INFO_DW          # 35
KIND = {1: "DT", 2: "NTB", 3: "ATI", 4: "SM"}
F_RAW, F_INFO, F_FB, F_LINK, F_REF = 1, 2, 4, 8, 16
FB_NONE = 0xFF


def rec_of(w, off):
    meta, seq, ret, up, alo, ahi, out = w[off:off + REC_HDR_DW]
    raw = w[off + REC_HDR_DW:off + REC_HDR_DW + RAW_DW]
    info = w[off + REC_HDR_DW + RAW_DW:off + REC_DW]
    return {
        "kind": meta & 0xFF,
        "fb": (meta >> 8) & 0xFF,
        "flags": (meta >> 16) & 0xFFFF,
        "seq": seq,
        "ret": ret,
        "uptime": up,
        "arg": (ahi << 32) | alo,
        "out": out,
        "raw": raw,
        "info": info,
    }


def timing_fields(raw):
    """AmdDetailedTimingInformation, read at the offsets in rb_modelog.h."""
    b = struct.pack("<%dI" % RAW_DW, *raw)
    u32 = lambda o: struct.unpack_from("<I", b, o)[0]
    pclk = struct.unpack_from("<Q", b, 0x28)[0]
    halt, hblk, valt, vblk = u32(0x40), u32(0x44), u32(0x50), u32(0x54)
    htot, vtot = halt + hblk, valt + vblk
    hz = round(pclk / (htot * vtot), 3) if htot and vtot else None
    return {
        "flags14": u32(0x14),
        "hact": u32(0x18),
        "vact": u32(0x1C),
        "bits20": b[0x20],
        "pclk": pclk,
        "halt": halt, "hblk": hblk, "valt": valt, "vblk": vblk,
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


def ring_order(last_n, last_head):
    if last_n < LAST_CAP:
        return list(range(last_n))
    return [(last_head + k) % LAST_CAP for k in range(LAST_CAP)]


def parse(w):
    """-> (header dict, [records in order]). None if the blob is not this layout."""
    if w is None or len(w) < HDR_DW + (FIRST_CAP + LAST_CAP) * REC_DW:
        return None
    if w[0] != VER:
        return None
    hdr = {
        "ver": w[0], "total": w[1], "first_n": w[2], "last_n": w[3],
        "last_head": w[4], "dropped": w[5], "cap_first": w[6], "cap_last": w[7],
        "n_dt": w[8], "n_ntb": w[9], "n_ati": w[10], "n_sm": w[11],
    }
    recs = []
    for i in range(hdr["first_n"]):
        recs.append(("F", rec_of(w, HDR_DW + i * REC_DW)))
    base = HDR_DW + FIRST_CAP * REC_DW
    for slot in ring_order(hdr["last_n"], hdr["last_head"]):
        recs.append(("L", rec_of(w, base + slot * REC_DW)))
    return hdr, recs


def describe(tag, r):
    kind = KIND.get(r["kind"], "?%d" % r["kind"])
    fb = "-" if r["fb"] == FB_NONE else str(r["fb"])
    fl = r["flags"]
    line = "%s #%-5d %-3s fb=%-2s flags=%#06x ret=%#010x up=%-7d arg=%#x" % (
        tag, r["seq"], kind, fb, fl, r["ret"], r["uptime"], r["arg"])
    if r["kind"] == 4:
        line += " idx=%d" % (r["arg"] & 0xFF)
    if fl & F_REF:
        line += " out=%#x" % r["out"]
    if fl & F_RAW:
        t = timing_fields(r["raw"])
        line += "\n      timing: active %dx%d  alt %dx%d  blank H%d V%d  total %dx%d  pclk %d  hz %s  flags14 %#x bits20 %#x" % (
            t["hact"], t["vact"], t["halt"], t["valt"], t["hblk"], t["vblk"],
            t["htot"], t["vtot"], t["pclk"], t["hz"], t["flags14"], t["bits20"])
    else:
        line += "\n      timing: NOT COPIED (flag clear)"
    if fl & F_INFO:
        i = info_fields(r["info"])
        line += "\n      info:   size %dx%d  rate_word %#x  h_byte %#x  flags10 %#x flags12 %#x" % (
            i["size_h"], i["size_v"], i["rate_word"], i["h_byte"], i["flags10"], i["flags12"])
    return line


def summary(hdr, recs):
    out = []
    out.append("total offers %d (DT %d, NTB %d, ATI %d, SM %d); kept %d; dropped %d" % (
        hdr["total"], hdr["n_dt"], hdr["n_ntb"], hdr["n_ati"], hdr["n_sm"],
        len(recs), hdr["dropped"]))
    if hdr["dropped"]:
        out.append("  ring overflowed: the first %d and the newest %d are kept; the middle is gone"
                   % (hdr["first_n"], hdr["last_n"]))
    dt = [r for t, r in recs if r["kind"] == 1 and r["flags"] & F_RAW]
    ati = [r for t, r in recs if r["kind"] == 3 and r["flags"] & F_RAW]
    if dt:
        c = Counter()
        for r in dt:
            t = timing_fields(r["raw"])
            c[(t["hact"], t["vact"], t["hz"], r["ret"])] += 1
        out.append("DT candidates by (active, hz, ret):")
        for (h, v, hz, ret), n in sorted(c.items(), key=lambda kv: (-kv[0][0], -kv[0][1])):
            out.append("  %5dx%-5d %8s Hz  ret %#010x  x%d" % (h, v, hz, ret, n))
    if ati:
        c = Counter()
        for r in ati:
            t = timing_fields(r["raw"])
            c[(t["hact"], t["vact"], t["hz"], r["flags"] & F_LINK and "linked" or "unlinked")] += 1
        out.append("ATI accepted (active, hz, link):")
        for (h, v, hz, link), n in sorted(c.items(), key=lambda kv: (-kv[0][0], -kv[0][1])):
            out.append("  %5dx%-5d %8s Hz  %s  x%d" % (h, v, hz, link, n))
    sm = [r for t, r in recs if r["kind"] == 4]
    if sm:
        c = Counter((r["arg"] & 0xFF, r["ret"] & 0xFF) for r in sm)
        out.append("SM validateTimingForSafeMode (idx, ret&0xff):")
        for (idx, ret), n in sorted(c.items()):
            out.append("  fb %d -> %#04x  x%d" % (idx, ret, n))
    return "\n".join(out)


def self_test():
    w = [0] * (HDR_DW + (FIRST_CAP + LAST_CAP) * REC_DW)
    w[0], w[1], w[2], w[3], w[4], w[5] = VER, 3, 2, 1, 1, 0
    w[6], w[7] = FIRST_CAP, LAST_CAP
    w[8], w[9], w[10], w[11] = 2, 0, 1, 0

    def put(off, kind, fb, flags, ret, seq, raw=None, info=None, sm_idx=0):
        w[off + 0] = kind | (fb << 8) | (flags << 16)
        w[off + 1] = seq
        w[off + 2] = ret
        w[off + 3] = 1000
        w[off + 4] = sm_idx
        w[off + 5] = 0
        w[off + 6] = 0
        for i in range(RAW_DW):
            w[off + REC_HDR_DW + i] = raw[i] if raw else 0
        for i in range(INFO_DW):
            w[off + REC_HDR_DW + RAW_DW + i] = info[i] if info else 0

    def timing_dw(h, v, ht, vt, pclk):
        b = bytearray(RAW_DW * 4)
        struct.pack_into("<I", b, 0x18, h)
        struct.pack_into("<I", b, 0x1C, v)
        struct.pack_into("<I", b, 0x40, h)
        struct.pack_into("<I", b, 0x44, ht - h)
        struct.pack_into("<I", b, 0x50, v)
        struct.pack_into("<I", b, 0x54, vt - v)
        struct.pack_into("<Q", b, 0x28, pclk)
        return list(struct.unpack("<%dI" % RAW_DW, bytes(b)))

    t720 = timing_dw(720, 576, 864, 625, 27000000)
    t800 = timing_dw(800, 600, 1056, 628, 40000000)
    put(HDR_DW + 0 * REC_DW, 1, 1, F_RAW | F_FB, 0xE00002C7, 1, t720)
    put(HDR_DW + 1 * REC_DW, 1, 1, F_RAW | F_FB, 0xE00002C7, 2, t800)
    base = HDR_DW + FIRST_CAP * REC_DW
    put(base + 0 * REC_DW, 3, 1, F_RAW | F_INFO | F_LINK, 0, 3, t720,
        [0x240, 576, 0x12345678, 0, 0, 0])   # size is a u64: H low, V high)

    hdr, recs = parse(w)
    ck = []
    ck.append(hdr["total"] == 3 and len(recs) == 3)
    ck.append(recs[0][1]["kind"] == 1 and recs[0][1]["fb"] == 1)
    tf = timing_fields(recs[0][1]["raw"])
    ck.append(tf["hact"] == 720 and tf["vact"] == 576 and tf["htot"] == 864 and tf["vtot"] == 625)
    ck.append(tf["hz"] == 50.0)
    ck.append(timing_fields(recs[1][1]["raw"])["hz"] == round(40000000 / (1056 * 628), 3))
    ck.append(recs[2][1]["kind"] == 3 and recs[2][1]["flags"] & F_LINK)
    inf = info_fields(recs[2][1]["info"])
    ck.append(inf["size_h"] == 0x240 and inf["size_v"] == 576 and inf["h_byte"] == 0 and inf["rate_word"] == 0x12345678)
    # ring order: with last_n < cap the slots are read in order
    ck.append(ring_order(1, 1) == [0])
    ck.append(ring_order(LAST_CAP, 5)[:2] == [5, 6] and ring_order(LAST_CAP, 5)[-1] == 4)
    text = summary(hdr, recs)
    ck.append("DT candidates" in text and "ATI accepted" in text)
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
        print("no RBModeLog blob (or not this layout): the route did not run, or the boot was not armed")
        return 1
    hdr, recs = parsed
    print(summary(hdr, recs))
    if not a.summary:
        print()
        for tag, r in recs:
            print(describe(tag, r))
    return 0


if __name__ == "__main__":
    sys.exit(main())
