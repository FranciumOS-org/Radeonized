#!/usr/bin/env python3
"""Decode the DisplayPort training log recorded with -rbgpudal* (3bnd-w, 3bnd-y).

The plugin publishes two ioreg blobs from src/common/rb_trainlog.h:
RBTrainFirst (the first entries, in order) and RBTrainLast (the newest entries,
a ring). Each entry is one completed native DPCD transaction from the filter
in rb_trainlog.h (writes 0x100..0x111, 0x600, 0xF0000..0xF00FF; reads 0x200..
0x207, 0x2201, 0x200C..0x200E). Writes to 0x102/0x103 and reads of 0x200/0x202
also carry a DCN 3.1.2 register snapshot.

    ioreg -rl -c RembrandtGPUPeer -w0 > peer.txt
    python3 tools/re/train_decode.py peer.txt
    python3 tools/re/train_decode.py --self-test

One line per entry, in sequence order, with the registers named. Flags:
  INC     the transaction was closed before its reply was complete (a GO came first)
  LENMIS  a write's payload length disagrees with its header
  TRUNC   more than 16 data bytes (only the first 16 are kept)
  NOSNAP  a snapshot was wanted and not taken
  EXTRA   the DAL read one reply byte past the reply; the byte is shown as +XX

The header words are printed with each blob: total entries (ever), held,
events (raw AUX2 accesses offered), stray (reply reads with no reply setup),
badreq (a GO with a short or incomplete request), extra (reads past a reply).
Stray reads are real: the DAL reads SW_DATA once after GO, before the reply
setup. They are counted, never dropped.

Reply code is reply[0] >> 4 (ACK 0, NACK 1, DEFER 2), the convention of
tools/re/aux_decode.py. The raw first byte is shown beside it.

Entries are merged from both blobs by sequence number. A gap is printed, not
hidden (rule 14).

Layouts (rb_trainlog.h), chosen by the version word, word 7 of each blob:
  version 2: 13 snapshot dwords, 22 dwords per entry (boot 688 and earlier)
  version 3: 18 snapshot dwords, 27 dwords per entry (3bnd-y, adds DIG2 FIFO,
             clock/test pattern, RDPCSTX2 PHY_CNTL6, DIG0 BE_EN)
Any other version is refused, not misread (rule 15).
"""

import argparse
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import aux_decode  # noqa: E402  (blob() reads an ioreg hex blob by name)

HDR_DW = 9
# version -> (snapshot dwords, dwords per entry); the header is HDR_DW in both.
LAYOUTS = {2: (13, 22), 3: (18, 27)}
VER = 3
SNAP_N = LAYOUTS[VER][0]
ENT_DW = LAYOUTS[VER][1]
DATA_MAX = 16
CODE = {0: "ACK", 1: "NACK", 2: "DEFER", 0xFF: "none"}
FLAG_BITS = [(1 << 1, "INC"), (1 << 2, "LENMIS"), (1 << 3, "TRUNC"),
             (1 << 4, "NOSNAP"), (1 << 5, "EXTRA")]
FLAG_SNAP = 1 << 0

# DPCD addresses this log names. Anything else prints as hex.
DPCD = {
    0x100: "LINK_BW_SET", 0x101: "LANE_COUNT_SET", 0x102: "TRAINING_PATTERN_SET",
    0x103: "TRAINING_LANE0_SET", 0x104: "TRAINING_LANE1_SET",
    0x105: "TRAINING_LANE2_SET", 0x106: "TRAINING_LANE3_SET",
    0x107: "DOWNSPREAD_CTRL", 0x108: "MAIN_LINK_CHANNEL_CODING_SET",
    0x200: "SINK_COUNT", 0x201: "DEVICE_SERVICE_IRQ_VECTOR",
    0x202: "LANE0_1_STATUS", 0x203: "LANE2_3_STATUS",
    0x204: "LANE_ALIGN_STATUS_UPDATED", 0x205: "SINK_STATUS",
    0x206: "ADJUST_REQUEST_LANE0_1", 0x207: "ADJUST_REQUEST_LANE2_3",
    0x600: "SET_POWER", 0xF0000: "LTTPR_REV", 0xF0003: "PHY_REPEATER_MODE",
}

# Order of the snapshot in each entry (rb_trainlog.h, rb_train_snap_dw). The first
# 13 are the version 2 order; 3bnd-y appends the last five.
SNAP = [
    ("DP2_DP_DPHY_TRAINING_PATTERN_SEL", 0x57D8),
    ("DP2_DP_DPHY_CNTL", 0x57D7),
    ("DP2_DP_DPHY_SCRAM_CNTL", 0x57DE),
    ("DP2_DP_LINK_CNTL", 0x57C8),
    ("DP2_DP_DPHY_PRBS_CNTL", 0x57DD),
    ("DP2_DP_DPHY_INTERNAL_CTRL", 0x57CF),
    ("DP2_DP_LINK_FRAMING_CNTL", 0x57D3),
    ("DP2_DP_VID_STREAM_CNTL", 0x57CC),
    ("DIG2_DIG_FE_CNTL", 0x574B),
    ("DIG2_DIG_BE_CNTL", 0x5770),
    ("DIG2_DIG_BE_EN_CNTL", 0x5771),
    ("DP2_DP_DPHY_SYM0", 0x57D9),
    ("DP2_DP_CONFIG", 0x57CB),
    ("DIG2_DIG_FIFO_STATUS", 0x5751),
    ("DIG2_DIG_CLOCK_PATTERN", 0x574E),
    ("DIG2_DIG_TEST_PATTERN", 0x574F),
    ("RDPCSTX2_RDPCSTX_PHY_CNTL6", 0x5FB6),
    ("DIG0_DIG_BE_EN_CNTL", 0x5571),
]


def dpcd_name(addr):
    if addr in DPCD:
        return "%s(%#x)" % (DPCD[addr], addr)
    return "%#x" % addr


def decode_entry(w, base, snap_n=SNAP_N):
    """One entry from dwords w[base : base + 9 + snap_n]."""
    e = {}
    e["seq"] = w[base + 0]
    e["addr"] = w[base + 1]
    e["rw"] = w[base + 2] & 0xFF
    e["len"] = (w[base + 2] >> 8) & 0xFF
    e["flags"] = (w[base + 2] >> 16) & 0xFF
    e["extra"] = (w[base + 2] >> 24) & 0xFF
    e["ms"] = w[base + 3]
    e["code"] = w[base + 4] & 0xFF
    e["raw0"] = (w[base + 4] >> 8) & 0xFF
    e["nreply"] = (w[base + 4] >> 16) & 0xFF
    e["ndata"] = (w[base + 4] >> 24) & 0xFF
    data = []
    for k in range(DATA_MAX // 4):
        d = w[base + 5 + k]
        data += [(d >> (8 * j)) & 0xFF for j in range(4)]
    e["data"] = data[:e["ndata"]]
    e["snap"] = list(w[base + 9: base + 9 + snap_n])
    return e


def layout_of(w):
    """(snapshot dwords, dwords per entry) for a blob; refuses an unknown version."""
    if w is None or len(w) < HDR_DW:
        raise ValueError("blob shorter than its header")
    if w[7] not in LAYOUTS:
        raise ValueError("version word %d, decoder reads %s"
                         % (w[7], "/".join(str(v) for v in sorted(LAYOUTS))))
    return LAYOUTS[w[7]]


def header(w):
    """The header words of one blob, after the version check (rule 15)."""
    layout_of(w)
    return w


def entries_of(w, held, start=None):
    """Entries in order from a blob. The ring starts at `start` (slot order)."""
    snap_n, ent_dw = layout_of(w)
    cap = w[6]
    out = []
    order = range(held) if start is None else [(start + k) % cap for k in range(held)]
    for slot in order:
        base = HDR_DW + ent_dw * slot
        if base + ent_dw > len(w):
            break
        e = decode_entry(w, base, snap_n)
        if e["seq"] != 0:          # an empty slot (never written) has seq 0
            out.append(e)
    return out


def fmt_flags(f, extra):
    names = [n for bit, n in FLAG_BITS if f & bit]
    if f & FLAG_SNAP:
        names.append("SNAP")
    if "EXTRA" in names:
        names[names.index("EXTRA")] = "EXTRA(+%02x)" % extra
    return " ".join(names) if names else "-"


def fmt_entry(e):
    rw = "W" if e["rw"] == 2 else "R" if e["rw"] == 1 else "?"
    code = CODE.get(e["code"], "%#x" % e["code"])
    data = " ".join("%02x" % b for b in e["data"])
    parts = ["#%05d" % e["seq"], "t=%8dms" % e["ms"], rw,
             dpcd_name(e["addr"]),
             "len %d" % e["len"], "reply %s/%02x" % (code, e["raw0"]),
             "data [%s]" % data, "flags " + fmt_flags(e["flags"], e["extra"])]
    line = "  ".join(parts)
    if e["flags"] & FLAG_SNAP:
        regs = ["%s=%08x" % (n, v) for (n, _), v in zip(SNAP, e["snap"])]
        line += "\n        " + " ".join(regs)
    return line


def summarize(name, w):
    if w is None:
        return "%s: missing" % name
    if name.endswith("First"):
        tail = "not held %d" % w[2]
    else:
        tail = "next slot %d" % w[2]
    return ("%s: v%d total %d held %d %s events %d stray %d badreq %d extra %d"
            % (name, w[7], w[0], w[1], tail, w[3], w[4], w[5], w[8]))


def decode_text(text):
    """-> (lines, ok). Merges First and Last by sequence number."""
    first_raw = aux_decode.blob(text, "RBTrainFirst")
    last_raw = aux_decode.blob(text, "RBTrainLast")
    lines = []
    if first_raw is None and last_raw is None:
        return ["no RBTrainFirst / RBTrainLast blob"], False
    seen = {}
    first = header(first_raw) if first_raw else None
    last = header(last_raw) if last_raw else None
    lines.append(summarize("RBTrainFirst", first))
    lines.append(summarize("RBTrainLast", last))
    if first is not None:
        for e in entries_of(first, min(first[1], first[6])):
            seen[e["seq"]] = e
    if last is not None:
        held = min(last[1], last[6])
        start = (last[2] % last[6]) if held == last[6] else 0
        for e in entries_of(last, held, start):
            seen.setdefault(e["seq"], e)
    if not seen:
        lines.append("no entries")
        return lines, True
    prev = None
    for seq in sorted(seen):
        if prev is not None and seq != prev + 1:
            lines.append("GAP: entries %d..%d are in neither blob" % (prev + 1, seq - 1))
        lines.append(fmt_entry(seen[seq]))
        prev = seq
    return lines, True


# ---- self test -------------------------------------------------------------

def pack_entry(e, snap_n=SNAP_N, ent_dw=ENT_DW):
    """The packing rb_train_pack_ent does, in Python, for the synthetic blobs."""
    w = [0] * ent_dw
    w[0] = e["seq"]
    w[1] = e["addr"]
    w[2] = (e["rw"] & 0xFF) | ((e["len"] & 0xFF) << 8) | ((e["flags"] & 0xFF) << 16) | \
        ((e.get("extra", 0) & 0xFF) << 24)
    w[3] = e["ms"]
    w[4] = (e["code"] & 0xFF) | ((e["raw0"] & 0xFF) << 8) | ((e["nreply"] & 0xFF) << 16) | \
        ((len(e["data"]) & 0xFF) << 24)
    d = list(e["data"]) + [0] * (DATA_MAX - len(e["data"]))
    for k in range(DATA_MAX // 4):
        w[5 + k] = d[4 * k] | (d[4 * k + 1] << 8) | (d[4 * k + 2] << 16) | (d[4 * k + 3] << 24)
    snap = e.get("snap", [0] * snap_n)
    for i in range(snap_n):
        w[9 + i] = snap[i]
    return w


def pack_blob(cap, held_entries, total, events, head, stray=0, badreq=0, extra=0,
              ver=VER):
    """The header and entries as rb_train_pack_first / _last write them."""
    snap_n, ent_dw = LAYOUTS[ver]
    w = [0] * (HDR_DW + cap * ent_dw)
    w[0] = total
    w[1] = len(held_entries)
    w[2] = head
    w[3] = events
    w[4] = stray
    w[5] = badreq
    w[6] = cap
    w[7] = ver
    w[8] = extra
    for i, e in enumerate(held_entries):
        base = HDR_DW + i * ent_dw
        w[base:base + ent_dw] = pack_entry(e, snap_n, ent_dw)
    return w


def as_ioreg(name, w):
    raw = b"".join(struct.pack("<I", v & 0xFFFFFFFF) for v in w)
    return '"%s" = <%s>' % (name, raw.hex())


def ent(seq, snap=None, **kw):
    e = {"seq": seq, "addr": 0x201, "rw": 1, "len": 1, "flags": 0, "ms": seq,
         "code": 0, "raw0": 0, "nreply": 2, "data": [seq & 0xFF]}
    e.update(kw)
    e["snap"] = snap if snap is not None else [0] * SNAP_N
    return e


def self_test():
    fails = 0

    def ck(cond, what):
        nonlocal fails
        if not cond:
            print("FAIL train_decode: %s" % what)
            fails += 1

    snap = [0x1000 + i for i in range(SNAP_N)]
    read = ent(1, snap, addr=0x200, rw=1, len=8, flags=1 | 32, extra=0x41, ms=1234,
               nreply=9, data=[0x41, 0x00, 0x01, 0x00, 0x80, 0x00, 0x0C, 0x00])
    write = ent(2, snap, addr=0x102, rw=2, len=1, flags=1, ms=1300, nreply=1, data=[0x21])
    nack = ent(3, None, addr=0x202, rw=1, len=1, ms=1400, code=1, raw0=0x10, nreply=1,
               data=[], flags=0)
    unnamed = ent(4, None, addr=0x111, rw=2, len=1, ms=1500, nreply=1, data=[0x00])
    w = pack_blob(4, [read, write, nack, unnamed], total=4, events=50, head=0)
    out, ok = decode_text(as_ioreg("RBTrainFirst", w) + "\n" + as_ioreg("RBTrainLast", w))
    joined = "\n".join(out)
    ck(ok, "small blobs are accepted")
    ck("RBTrainFirst: v3 total 4 held 4" in joined, "header total and held read back")
    ck(sum(1 for l in out if l.startswith("#")) == 4, "four entries, each once")
    ck("SINK_COUNT(0x200)" in joined and "TRAINING_PATTERN_SET(0x102)" in joined,
       "DPCD names")
    ck("0x111 " in joined.replace("\n", " ") and "0x111(0x111)" not in joined,
       "an unnamed address prints as hex once")
    ck("EXTRA(+41)" in joined, "EXTRA flag and its byte")
    ck("DP2_DP_DPHY_TRAINING_PATTERN_SEL=00001000" in joined, "snapshot names and values")
    ck("reply ACK/00" in joined, "ACK code and raw byte")
    ck("reply NACK/10" in joined, "NACK code from the high nibble")
    ck("data [41 00 01 00 80 00 0c 00]" in joined, "read data in order")
    ck("data [21]" in joined, "write payload")
    ck(not any(l.count("DP2_DP_") > 0 and "#00003" in l for l in out),
       "an entry with no snapshot prints no register line")

    # 3bnd-y: the four v3 registers print with their own names and values.
    ck("RDPCSTX2_RDPCSTX_PHY_CNTL6=00001010" in joined,
       "v3 RDPCSTX2 PHY_CNTL6 is named (slot 16)")
    ck("DIG0_DIG_BE_EN_CNTL=00001011" in joined, "v3 DIG0 BE_EN is named (slot 17)")
    ck("DIG2_DIG_BE_EN_CNTL=0000100a" in joined, "v3 DIG2 BE_EN keeps slot 10")

    # 3bnd-y: a version 2 blob (boot 688 and earlier) decodes with its 13 registers.
    snap2 = [0x2000 + i for i in range(13)]
    v2 = pack_blob(4, [ent(1, snap2, addr=0x102, rw=2, len=1, flags=1, nreply=1,
                           data=[0x21]),
                       ent(2, None, addr=0x201, rw=1, len=1, nreply=2, data=[0x05])],
                   total=2, events=10, head=2, ver=2)
    out_v2, ok_v2 = decode_text(as_ioreg("RBTrainFirst", v2) + "\n" +
                                as_ioreg("RBTrainLast", v2))
    j2 = "\n".join(out_v2)
    ck(ok_v2, "a version 2 blob is accepted")
    ck("RBTrainFirst: v2 total 2" in j2, "version 2 is read back as version 2")
    ck("DP2_DP_CONFIG=0000200c" in j2, "version 2 slot 12 is DP2_DP_CONFIG (0x2000+12)")
    ck("DIG2_DIG_FIFO_STATUS" not in j2, "version 2 does not invent the v3 registers")
    ck("#00001" in j2 and "#00002" in j2, "version 2 entries decode in order")

    # A wrapped ring: total 800, held 768, next slot 32. Seq k is in slot (k-1) % 768.
    cap = 768
    ring = [None] * cap
    for k in range(33, 801):
        ring[(k - 1) % cap] = ent(k, snap if k % 2 else None, ms=k)
    ring = [e if e is not None else ent(0) for e in ring]
    first = [ent(k, ms=k) for k in range(1, 129)]
    w2 = pack_blob(cap, ring, total=800, events=9000, head=800 % cap)
    f2 = pack_blob(128, first, total=800, events=9000, head=0)
    out2, ok2 = decode_text(as_ioreg("RBTrainFirst", f2) + "\n" + as_ioreg("RBTrainLast", w2))
    seqs = [int(m.group(1)) for m in (re.match(r"#(\d+)", l) for l in out2) if m]
    ck(ok2, "wrapped blobs accepted")
    ck(seqs == list(range(1, 801)), "merged, the overlap printed once: 1..800 in order")
    ck(not any(l.startswith("GAP") for l in out2), "no gap when the blobs cover every entry")

    # The same ring with entry 500 never written: the decoder says so.
    ring_cut = [e if (e["seq"] != 500) else ent(0) for e in ring]
    f_cut = [ent(k, ms=k) for k in range(1, 129) if k != 500]
    w3 = pack_blob(cap, ring_cut, total=800, events=9000, head=800 % cap)
    f3 = pack_blob(128, f_cut, total=800, events=9000, head=0)
    out3, _ = decode_text(as_ioreg("RBTrainFirst", f3) + "\n" + as_ioreg("RBTrainLast", w3))
    ck("GAP: entries 500..500 are in neither blob" in out3,
       "a missing entry is a GAP line, not silence")
    ck(not any(l.startswith("#00500 ") for l in out3), "entry 500 is not invented")

    # A blob of an unknown layout version is refused, not misread.
    bad = list(w)
    bad[7] = 4
    refused = False
    try:
        header(bad)
    except ValueError:
        refused = True
    ck(refused, "version 4 blob refused")
    print("train_decode: %s (%d failures)" % ("ok" if fails == 0 else "FAILED", fails))
    return 1 if fails else 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("ioreg", nargs="?", help="output of ioreg -rl -c RembrandtGPUPeer -w0")
    ap.add_argument("--self-test", action="store_true")
    args = ap.parse_args(argv)
    if args.self_test:
        return self_test()
    if not args.ioreg:
        ap.error("give an ioreg dump, or --self-test")
    text = open(args.ioreg, "r", errors="replace").read()
    lines, ok = decode_text(text)
    print("\n".join(lines))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
