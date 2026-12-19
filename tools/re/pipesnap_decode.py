#!/usr/bin/env python3
"""Decode the pipe-1 register snapshot (3bnd-bn, src/common/rb_pipesnap.h).

The plugin publishes one blob, RBPipe1Snap, from the live tick and the refresh.
Layout (dwords) is in rb_pipesnap.h: header 26 dwords, then one value per table
entry (0xffffffff where the entry was not read in the latest snapshot).

    ioreg -rl -c RembrandtGPUPeer -w0 > peer.txt
    python3 tools/re/pipesnap_decode.py peer.txt              # every entry
    python3 tools/re/pipesnap_decode.py peer.txt --changed    # only entries that moved
    python3 tools/re/pipesnap_decode.py --self-test

Names are read from rb_pipesnap.h at run time, so the table is not copied here.
A register not read in the latest snapshot prints "not read" (rule 14), never a
value. OTG0 frame counter is the control: if it advances and OTG1's does not, the
fault is on pipe 1. The frame lines show first, last, changes, samples.
"""

import argparse
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import aux_decode  # noqa: E402  (blob() reads an ioreg hex blob by name)

HDR_DW = 26
UNREAD = 0xFFFFFFFF
HEADER = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "src", "common", "rb_pipesnap.h")
ENTRY = re.compile(r'\{\s*0x([0-9a-fA-F]+)u,\s*"([A-Za-z0-9_]+)"\s*\}')


def table():
    """-> [(dw, name)] in table order, from rb_pipesnap.h."""
    with open(HEADER) as f:
        text = f.read()
    start = text.index("rb_pipesnap_tbl[RB_PIPESNAP_N]")
    body = text[start:text.index("};", start)]
    return [(int(m.group(1), 16), m.group(2)) for m in ENTRY.finditer(body)]


def decode(w, names):
    """w: tuple of dwords. -> dict with the header fields and per-entry rows."""
    if len(w) < HDR_DW + len(names):
        raise ValueError("blob too short: %d dwords for %d entries" % (len(w), len(names)))
    n = w[4]
    if n != len(names):
        raise ValueError("blob N %d != table %d (table and plugin disagree)" % (n, len(names)))

    def mask(base):
        bits = []
        for i in range(len(names)):
            bits.append((w[base + (i >> 5)] >> (i & 31)) & 1)
        return bits

    read = mask(6)
    changed = mask(10)
    rows = []
    for i, (dw, name) in enumerate(names):
        v = w[HDR_DW + i]
        rows.append({
            "i": i, "dw": dw, "name": name,
            "read": bool(read[i]), "value": v if read[i] else None,
            "changed": bool(changed[i]),
        })
    return {
        "version": w[0], "seq": w[1], "ms": w[2], "why": w[3], "n": n,
        "nolive": w[5], "skipped": w[14],
        "otg1": dict(zip(("first", "last", "changes", "samples"), w[15:19])),
        "otg0": dict(zip(("first", "last", "changes", "samples"), w[19:23])),
        "viol": w[23], "rows": rows,
    }


WHY = {0: "read", 1: "DAL self not live (nothing read)", 2: "DAL units unknown (nothing read)"}


def report(d, changed_only=False, out=sys.stdout):
    w = out.write
    w("RBPipe1Snap v%d  seq %d  at %d ms  why %s\n" % (d["version"], d["seq"], d["ms"], WHY.get(d["why"], d["why"])))
    w("entries %d  not read in latest %d  DAL-not-live refreshes %d  table violations at arm %d\n"
      % (d["n"], d["skipped"], d["nolive"], d["viol"]))
    for k, lab in (("otg1", "OTG1 frame (pipe 1)"), ("otg0", "OTG0 frame (panel, control)")):
        f = d[k]
        if f["samples"] == 0:
            w("%-28s not sampled\n" % lab)
        else:
            w("%-28s first %d  last %d  changes %d  samples %d  %s\n"
              % (lab, f["first"], f["last"], f["changes"], f["samples"],
                 "ADVANCING" if f["changes"] else "flat"))
    w("\n%4s %6s %-42s %s\n" % ("#", "dword", "name", "value"))
    for r in d["rows"]:
        if changed_only and not r["changed"]:
            continue
        if r["read"]:
            val = "0x%08x  %d%s" % (r["value"], r["value"], "  CHANGED" if r["changed"] else "")
        else:
            val = "not read"
        w("%4d 0x%05x %-42s %s\n" % (r["i"], r["dw"], r["name"], val))


def self_test():
    names = table()
    assert len(names) == 106, len(names)
    assert names[2][1] == "OTG1_OTG_STATUS_FRAME_COUNT" and names[2][0] == 0x508C
    assert names[105][1] == "OTG0_OTG_STATUS_FRAME_COUNT" and names[105][0] == 0x500C
    n = len(names)
    w = [0] * (HDR_DW + n)
    w[0], w[1], w[2], w[3], w[4] = 1, 7, 1234, 0, n
    w[6] = w[7] = w[8] = w[9] = 0
    for i in range(n):
        if i != 50:          # entry 50 is not read
            w[6 + (i >> 5)] |= 1 << (i & 31)
    w[10 + 0] = 1 << 10      # entry 10 moved
    w[14] = 1
    w[15], w[16], w[17], w[18] = 5, 7, 1, 4
    w[19], w[20], w[21], w[22] = 9, 9, 0, 4
    for i in range(n):
        w[HDR_DW + i] = UNREAD if i == 50 else 0x100 + i
    w[HDR_DW + 10] = 0x2000
    blob = struct.pack("<%dI" % len(w), *w)
    got = struct.unpack("<%dI" % (len(blob) // 4), blob)
    d = decode(got, names)
    assert d["rows"][50]["read"] is False and d["rows"][50]["value"] is None
    assert d["rows"][10]["changed"] is True and d["rows"][10]["value"] == 0x2000
    assert d["otg1"]["changes"] == 1 and d["otg0"]["changes"] == 0
    assert [r["name"] for r in d["rows"] if r["changed"]] == [names[10][1]]
    import io
    buf = io.StringIO()
    report(d, changed_only=False, out=buf)
    text = buf.getvalue()
    assert "not read" in text and "ADVANCING" in text and "OTG0 frame (panel, control)" in text
    # Break-it: a table that disagrees with N must be refused.
    try:
        decode(got[:4] + (105,) + got[5:], names)
        raise AssertionError("N mismatch was not refused")
    except ValueError:
        pass
    print("pipesnap_decode: self-test ok (%d entries)" % n)
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("ioreg", nargs="?", help="output of ioreg -rl -c RembrandtGPUPeer -w0")
    ap.add_argument("--changed", action="store_true", help="only entries whose value moved from its first read")
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args(argv)
    if a.self_test:
        return self_test()
    if not a.ioreg:
        ap.error("ioreg file required (or --self-test)")
    with open(a.ioreg, errors="replace") as f:
        text = f.read()
    w = aux_decode.blob(text, "RBPipe1Snap")
    if w is None:
        print("RBPipe1Snap not in %s (armed with -rbgpudalpipe and -rbgpudaldmub?)" % a.ioreg)
        return 1
    report(decode(w, table()), changed_only=a.changed)
    return 0


if __name__ == "__main__":
    sys.exit(main())
