#!/usr/bin/env python3
"""Decode RBLayers (3bnd-ey, src/common/rb_layers.h): every IOSurface resource the plugin
recorded under -rbgpupipe1 (any size, 'BGRA' or 'l10r'), with the VRAM address each one
resolves to. Read only.

    ioreg -l -w0 > ioreg.txt
    python3 tools/re/layers_decode.py ioreg.txt        # table, sorted by last_seq (oldest first)
    python3 tools/re/layers_decode.py --self-test

Columns: last (the last stage or complete that touched the entry, the sort key), size (w x h),
fmt, addr (0xHH_LLLLLLLL, the segment address when resolved is 1), ncomp (completes seen),
first (the stage that took the pointer), resolved (ok, pending, or the verdict that refused).

RBLayers is withheld without -rbgpudbgptr (it carries kernel pointers), so the blob is absent
from a normal dump: the message says so. The diag numbers ly_* (ly_n, ly_resolved, ly_sz_<w>x<h>)
are not withheld.

Entries whose resource pointer is 0 are free slots and are skipped.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import aux_decode  # noqa: E402

MAGIC = 0x594C4252          # "RBLY" (rb_layers.h, bytes 52 42 4c 59)
VER = 1
HDR = 6
ENT = 12
N = 32
BLOB_DW = HDR + N * ENT
FMT = {0x42475241: "BGRA", 0x6C313072: "l10r"}
# rb_layers.h RB_LY_R_*: the resolve verdict, and for a failure the chain step that stopped
RESOLVED = {0: "pending", 1: "ok", 2: "stale", 3: "res (object unreadable)", 4: "vt (vtable zero)",
            5: "p1 (p1 unreadable)", 6: "p2 (p2 unreadable)", 7: "seg (not 0xf4)"}


def decode(w):
    """-> dict(seq, valid, n, rows) for a valid RBLayers blob, or None (not one)."""
    if len(w) < HDR or w[0] != MAGIC or w[1] != VER:
        return None
    rows = []
    for i in range(min(w[5], N)):
        b = HDR + i * ENT
        if b + ENT > len(w):
            break
        e = w[b:b + ENT]
        res = e[0] | (e[1] << 32)
        if res == 0:
            continue
        rows.append({"res": res, "w": e[2], "h": e[3], "bpr": e[4], "fmt": e[5], "ncomp": e[6],
                     "first": e[7], "last": e[8], "lo": e[9], "hi": e[10], "resolved": e[11]})
    rows.sort(key=lambda r: r["last"])
    return {"seq": w[2] | (w[3] << 32), "valid": w[4], "n": w[5], "rows": rows}


def addr_text(r):
    if r["resolved"] != 1:
        return "-"
    return "0x%02x_%08x" % (r["hi"], r["lo"])


def table(d, out):
    """The header line and one row per entry, oldest last_seq first."""
    out("RBLayers: seq=%d valid=%d ring=%d (rows sorted by last_seq)" % (d["seq"], d["valid"], d["n"]))
    if not d["rows"]:
        out("  (no entries)")
        return
    out("  %6s  %-11s %-6s %-16s %6s %6s  %s" % ("last", "size", "fmt", "addr", "ncomp", "first", "step"))
    for r in d["rows"]:
        fmt = FMT.get(r["fmt"], "0x%08x" % r["fmt"])
        res = RESOLVED.get(r["resolved"], "code %d" % r["resolved"])   # the step name, or ok/stale/pending
        out("  %6d  %5d x %-4d %-6s %-16s %6d %6d  %s"
            % (r["last"], r["w"], r["h"], fmt, addr_text(r), r["ncomp"], r["first"], res))


def self_test():
    """Three entries: a 1920x984 BGRA at 0xf4_10385000 resolved, a 1920x30 l10r that failed at p1,
    and a 1920x1080 BGRA that was completed last. The free slots are zero. The table sorts by
    last_seq, prints the address form, and a blob without the magic is refused."""
    w = [0] * BLOB_DW
    w[0], w[1], w[2], w[3], w[4], w[5] = MAGIC, VER, 9, 0, 3, N
    rows = [
        # res, w, h, bpr, fmt, ncomp, first, last, lo, hi, resolved
        (0x10001000, 1920, 984, 7680, 0x42475241, 4, 2, 5, 0x10385000, 0xf4, 1),
        (0x10002000, 1920, 30, 7680, 0x6C313072, 0, 3, 3, 0, 0, 5),
        (0x10003000, 1920, 1080, 7680, 0x42475241, 9, 1, 8, 0, 0, 0),
    ]
    for i, (res, rw, rh, bpr, fmt, nc, first, last, lo, hi, rs) in enumerate(rows):
        b = HDR + i * ENT
        w[b:b + ENT] = [res & 0xFFFFFFFF, res >> 32, rw, rh, bpr, fmt, nc, first, last, lo, hi, rs]
    lines = []
    d = decode(w)
    ok = d is not None and len(d["rows"]) == 3 and d["valid"] == 3
    if ok:
        table(d, lines.append)
        order = [r["last"] for r in d["rows"]]
        ok = order == [3, 5, 8]
    text = "\n".join(lines)
    ok = ok and "1920 x 984" in text and "0xf4_10385000" in text and "p1 (p1 unreadable)" in text \
        and "1920 x 30" in text and "l10r" in text and "pending" in text
    ok = ok and decode([0] * BLOB_DW) is None and decode(w[:HDR - 1]) is None
    print(text)
    print("self-test: " + ("ok" if ok else "FAILED"))
    return 0 if ok else 1


def main(argv):
    if argv and argv[0] == "--self-test":
        return self_test()
    if not argv:
        print(__doc__)
        return 2
    text = open(argv[0], errors="replace").read()
    w = aux_decode.blob(text, "RBLayers")
    if w is None:
        print('no "RBLayers" blob in this dump (not armed by -rbgpupipe1, not published yet, '
              'or withheld without -rbgpudbgptr)')
        return 1
    d = decode(list(w))
    if d is None:
        print("RBLayers blob has no RBLY magic or version %d (magic %s)" % (VER, hex(w[0]) if w else "none"))
        return 1
    lines = []
    table(d, lines.append)
    print("\n".join(lines))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
