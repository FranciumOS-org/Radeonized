#!/usr/bin/env python3
"""Decode RBSurfInfo (3bnd-es, src/common/rb_surfinfo.h): the plane update that Apple's presenter
hands AMDRadeonX6000_AmdDalHelper::updateSurfaceInfo, recorded by the plugin under -rbgpuflipprobe.

    ioreg -rl -c RembrandtGPUPeer -w0 > peer.txt        # the blob needs -rbgpudbgptr (withheld otherwise)
    python3 tools/re/surfinfo_decode.py peer.txt              # summary, per path slot
    python3 tools/re/surfinfo_decode.py peer.txt --find 0x1708b0000   # where a qword sits in each slot
    python3 tools/re/surfinfo_decode.py peer.txt --raw 0      # every MC-like qword of slot 0, with offsets
    python3 tools/re/surfinfo_decode.py --self-test

WHAT IS READ, AND WHAT IS INFERRED (say which when quoting a result):
  * The plane bytes are copied by the plugin before the call (non-faulting), 0x100 bytes.
  * updateSurfaceInfo itself reads only the plane pointer (disassembly, 0xbf9e190); the plane
    fields below are what the presenter STORES there (3bnd-er d, CODE), and the DAL core reads
    them. Reading them here is INFERRED to match the DAL core's reads.
  * "addr" candidates: every 8-byte offset 0x00..0xf8 whose high dword is 0x01..0xff and whose
    low 12 bits are zero. That is a shape test, not proof of the flip address.
  * Path slot N is the Nth distinct path pointer seen (first-seen order). It is NOT the DAL's
    display index.

Entries are only as fresh as the copy: each slot carries raw_at (the call count at its last
capture). A slot whose raw_at is far below its calls was not captured recently.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import aux_decode  # noqa: E402

MAGIC = 0x52425349          # "RBSI"
NP = 4
HDR = 18                    # magic ver seq[2] other[2] bad nocopy copy_ok npath path_key[8]
SLOT = 89                   # valid calls[2] path[2] plane[2] ok addr60[2] ring_n ring_val[8] ring_off[4] raw_at[2] raw[64]
RAW_B = 0x100
RING = 4
KEY = "RBSurfInfo"


def q(w, i):
    return w[i] | (w[i + 1] << 32)


def mc_like(v):
    hi = v >> 32
    return 1 <= hi <= 0xFF and (v & 0xFFF) == 0


def parse(w):
    """-> (header dict, [slot dict]) or raise ValueError."""
    if len(w) < HDR + NP * SLOT:
        raise ValueError("blob too short: %d dwords, need %d" % (len(w), HDR + NP * SLOT))
    if w[0] != MAGIC:
        raise ValueError("magic 0x%08x is not RBSI" % w[0])
    h = {
        "ver": w[1], "seq": q(w, 2), "other": q(w, 4), "bad": w[6], "nocopy": w[7],
        "copy_ok": w[8], "npath": w[9],
        "path_key": [q(w, 10 + 2 * i) for i in range(NP)],
    }
    slots = []
    for i in range(NP):
        b = HDR + i * SLOT
        s = {
            "i": i, "valid": w[b], "calls": q(w, b + 1), "path": q(w, b + 3),
            "plane": q(w, b + 5), "ok": w[b + 7], "addr60": q(w, b + 8),
            "ring_n": w[b + 10],
            "ring_val": [q(w, b + 11 + 2 * j) for j in range(RING)],
            "ring_off": [w[b + 19 + j] for j in range(RING)],
            "raw_at": q(w, b + 23),
            "raw": bytes(_dw_bytes(w[b + 25:b + 25 + RAW_B // 4])),
        }
        slots.append(s)
    return h, slots


def _dw_bytes(dws):
    out = bytearray()
    for d in dws:
        out += d.to_bytes(4, "little")
    return out


def qword_at(raw, off):
    return int.from_bytes(raw[off:off + 8], "little")


def mc_list(raw):
    """Every (offset, value) in ascending offset order that passes the shape test."""
    res = []
    for off in range(0, RAW_B - 8 + 1, 8):
        v = qword_at(raw, off)
        if mc_like(v):
            res.append((off, v))
    return res


def ring_check(s):
    """The ring should hold the newest distinct MC-like values. Report whether the ring is
    consistent with the raw bytes: every ring value must be one of the raw MC-like qwords at its
    recorded offset."""
    bad = []
    for j in range(min(s["ring_n"], RING)):
        off = s["ring_off"][j]
        v = s["ring_val"][j]
        if off + 8 > RAW_B or qword_at(s["raw"], off) != v:
            bad.append(j)
    return bad


def summary(h, slots, out):
    out("RBSurfInfo: ver=%d seq=%d other=%d bad_ptr=%d nocopy=%d copy_ok=%d npath=%d"
        % (h["ver"], h["seq"], h["other"], h["bad"], h["nocopy"], h["copy_ok"], h["npath"]))
    if h["nocopy"] or h["bad"]:
        out("  copy faults present: a slot with raw_at far below calls was not captured")
    for s in slots:
        if not s["valid"]:
            out("slot %d: not seen" % s["i"])
            continue
        out("slot %d: calls=%d path=0x%x plane=0x%x ok=%d raw_at=%d" %
            (s["i"], s["calls"], s["path"], s["plane"], s["ok"], s["raw_at"]))
        raw = s["raw"]
        if s["ok"] & 1:
            out("  plane+0x58 byte=0x%02x  +0x59 byte=0x%02x  +0x70 dword=0x%08x" %
                (raw[0x58], raw[0x59], int.from_bytes(raw[0x70:0x74], "little")))
            out("  plane+0x60 qword (presenter store, INFERRED read) = 0x%x" % qword_at(raw, 0x60))
            out("  plane+0x68 pair: lo=0x%08x hi=0x%08x (pitch/size pair, INFERRED)" %
                (int.from_bytes(raw[0x68:0x6c], "little"), int.from_bytes(raw[0x6c:0x70], "little")))
            if s["addr60"] != qword_at(raw, 0x60):
                out("  NOTE addr60 %#x differs from the raw 0x60 qword" % s["addr60"])
            in_ring = any(v == s["addr60"] for v in s["ring_val"][:s["ring_n"]])
            out("  addr60 in the MC ring: %s" % ("yes" if in_ring else "no"))
            for j in range(min(s["ring_n"], RING)):
                out("  ring[%d] = 0x%x at plane+0x%x" % (j, s["ring_val"][j], s["ring_off"][j]))
            bad = ring_check(s)
            if bad:
                out("  RING INCONSISTENT with raw bytes at entries %s (torn copy or decoder error)" % bad)
        else:
            out("  no plane copy this slot (ok=0): raw and addr60 are zero, counts only")


def show_raw(s, out):
    out("slot %d MC-like qwords (ascending offset):" % s["i"])
    for off, v in mc_list(s["raw"]):
        out("  +0x%02x = 0x%x" % (off, v))


def find(slots, value, out):
    hits = 0
    for s in slots:
        if not s["valid"]:
            continue
        for off in range(0, RAW_B - 8 + 1, 8):
            if qword_at(s["raw"], off) == value:
                hits += 1
                out("  HIT slot %d raw plus+0x%02x" % (s["i"], off))
        for j in range(min(s["ring_n"], RING)):
            if s["ring_val"][j] == value:
                hits += 1
                out("  HIT slot %d ring[%d] (plane+0x%x)" % (s["i"], j, s["ring_off"][j]))
        if s["addr60"] == value:
            hits += 1
            out("  HIT slot %d addr60" % s["i"])
    out("find 0x%x: %d hit(s)" % (value, hits))
    return hits


def main(argv):
    if argv and argv[0] == "--self-test":
        return self_test()
    if not argv:
        print(__doc__)
        return 2
    text = open(argv[0], errors="replace").read()
    raw_w = aux_decode.blob(text, KEY)
    if raw_w is None:
        print('no "RBSurfInfo" blob in this dump (is -rbgpuflipprobe armed, the refresh run, and '
              '-rbgpudbgptr set? the blob is withheld without it)')
        return 1
    try:
        h, slots = parse(list(raw_w))
    except ValueError as e:
        print("refused: %s" % e)
        return 1
    lines = []
    out = lines.append
    summary(h, slots, out)
    if "--find" in argv:
        find(slots, int(argv[argv.index("--find") + 1], 0), out)
    if "--raw" in argv:
        i = int(argv[argv.index("--raw") + 1])
        show_raw(slots[i], out)
    print("\n".join(lines))
    return 0


def self_test():
    import struct
    w = [0] * (HDR + NP * SLOT)
    w[0], w[1] = MAGIC, 1
    w[2], w[4], w[6], w[7], w[8], w[9] = 5, 0, 0, 0, 1, 1
    w[10] = 0xffffff80
    b = HDR
    w[b] = 1                                   # valid
    w[b + 1] = 5                               # calls lo
    w[b + 3] = 0x12345678
    w[b + 7] = 1                               # ok
    raw = bytearray(RAW_B)
    raw[0x58] = 1
    raw[0x59] = 0x5a
    raw[0x60:0x68] = (0x00000001708B0000).to_bytes(8, "little")
    raw[0x68:0x70] = (0x0000078000000780).to_bytes(8, "little")
    raw[0x70:0x74] = (7).to_bytes(4, "little")
    raw[0x20:0x28] = (0x00000001AA000000).to_bytes(8, "little")
    raw[0x30:0x38] = (0xFFFFFF8000123000).to_bytes(8, "little")   # kernel pointer: not MC-like
    dw = [int.from_bytes(raw[i:i + 4], "little") for i in range(0, RAW_B, 4)]
    w[b + 8], w[b + 9] = 0x00000001708B0000 & 0xFFFFFFFF, 0x00000001708B0000 >> 32   # addr60
    w[b + 10] = 2                              # ring_n
    w[b + 11], w[b + 12] = 0x00000001708B0000 & 0xFFFFFFFF, 1       # ring[0] = 0x60 value
    w[b + 13], w[b + 14] = 0x00000001AA000000 & 0xFFFFFFFF, 1       # ring[1] = 0x20 value
    w[b + 19], w[b + 20], w[b + 21], w[b + 22] = 0x60, 0x20, 0, 0   # ring_off
    w[b + 23], w[b + 24] = 5, 0                # raw_at
    w[b + 25:b + 25 + RAW_B // 4] = dw
    text = '"RBSurfInfo" = <%s>\n' % bytes(struct.pack("<%dI" % len(w), *w)).hex()
    got = aux_decode.blob(text, KEY)
    lines = []
    out = lines.append
    ok = got is not None and list(got) == w
    if ok:
        h, slots = parse(list(got))
        s0 = slots[0]
        ok = ok and h["npath"] == 1 and s0["valid"] == 1 and s0["calls"] == 5
        ok = ok and [o for o, _ in mc_list(s0["raw"])] == [0x20, 0x60]   # kernel excluded
        ok = ok and ring_check(s0) == []
        summary(h, slots, out)
        find(slots, 0x00000001708B0000, out)
        ok = ok and "HIT slot 0 raw plus+0x60" in "\n".join(lines)
        ok = ok and "addr60 in the MC ring: yes" in "\n".join(lines)
        # break-it: a wrong ring offset must be reported as inconsistent
        bad = list(w)
        bad[b + 19] = 0x40
        _, sb = parse(bad)
        ok = ok and ring_check(sb[0]) == [0]
    else:
        out("blob did not round-trip")
    print("\n".join(lines))
    print("surfinfo_decode self-test: %s" % ("ok" if ok else "FAILED"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
