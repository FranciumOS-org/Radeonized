#!/usr/bin/env python3
"""Decode RBSurfRec (3bnd-dh, src/common/rb_surfrec.h): the record of IOAccelSharedUserClient2::
new_resource calls, published by the plugin under -rbgpupipe1.

    ioreg -l -w0 > ioreg.txt
    python3 tools/re/surfrec_decode.py ioreg.txt                      # summary + matched calls
    python3 tools/re/surfrec_decode.py ioreg.txt --find 0x10c10000    # where that dword appears
    python3 tools/re/surfrec_decode.py ioreg.txt --all                # every valid entry
    python3 tools/re/surfrec_decode.py --self-test

--find searches the raw args and return dwords of every valid entry, both rings, for the
value (the low dword of a VRAM address). It also reports the pair (lo, 0x000000f4) when the
high dword follows the low one, since the MC address is 0xf4_<lo>. A hit names the call
index, the caller pid and the dword offset; the offset is the field to name next.

Entries with seq 0 were not finished when the blob was copied (a torn copy); they are skipped
and counted. The 1280x720 pair flag is only a ring filter; --find is the exact search.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import aux_decode  # noqa: E402

MAGIC = 0x31524353          # "SCR1"
HDR = 8
ARGS = 24
RET = 16
ENTRY = 4 + ARGS + RET      # seq, pid, ret, flags, args, ret
N = 48
M = 16
F_MATCH, F_PTRBAD, F_RETBAD = 0x1, 0x2, 0x4
WHY = {0: "ok", 1: "disarmed", 2: "no symbol", 3: "prologue", 4: "route refused"}


def entries(w):
    """Yield (ring, slot, entry-dwords) for every entry in both rings."""
    base = HDR
    for ring, count in (("ring", N), ("match", M)):
        for s in range(count):
            off = base + s * ENTRY
            yield ring, s, w[off:off + ENTRY]
        base += count * ENTRY


def summary(w, out):
    if len(w) < HDR or w[0] != MAGIC:
        out("no RBSurfRec blob (magic %s)" % (hex(w[0]) if w else "none"))
        return None
    total, routed, why, matched, esz, gcount, mcount = w[1], w[2], w[3], w[4], w[5], w[6], w[7]
    out("RBSurfRec: total=%d matched=%d routed=%d why=%d (%s) entry=%d dwords ring=%d match=%d"
        % (total, matched, routed, why, WHY.get(why, "?"), esz, gcount, mcount))
    if esz != ENTRY:
        out("  entry size %d differs from this decoder (%d): refused" % (esz, ENTRY))
        return None
    torn = 0
    valid = []
    for ring, s, e in entries(w):
        if e[0] == 0:
            continue
        valid.append((ring, s, e))
    out("  valid entries %d (seq 0 skipped)" % len(valid))
    return valid


def show(ring, s, e, out):
    flags = e[3]
    out("  %s[%2d] seq=%d pid=%d ret=%d flags=0x%x%s%s%s"
        % (ring, s, e[0], e[1], e[2] if e[2] < 0x80000000 else e[2] - 0x100000000, flags,
           " MATCH" if flags & F_MATCH else "",
           " PTRBAD" if flags & F_PTRBAD else "",
           " RETBAD" if flags & F_RETBAD else ""))
    out("     args: " + " ".join("%08x" % v for v in e[4:4 + ARGS]))
    out("     ret : " + " ".join("%08x" % v for v in e[4 + ARGS:4 + ARGS + RET]))


def find(valid, value, out):
    hits = 0
    for ring, s, e in valid:
        fields = [("args", i, e[4 + i]) for i in range(ARGS)] + \
                 [("ret", i, e[4 + ARGS + i]) for i in range(RET)]
        for idx, (kind, i, v) in enumerate(fields):
            if v != value:
                continue
            hits += 1
            nxt = fields[idx + 1][2] if idx + 1 < len(fields) else None
            pair = " pair (lo,0xf4) with the next dword" if nxt == 0xf4 else ""
            out("  HIT %s[%2d] seq=%d pid=%d %s dword %d (offset 0x%x)%s"
                % (ring, s, e[0], e[1], kind, i, i * 4, pair))
    out("find 0x%08x: %d hit(s) in %d valid entries" % (value, hits, len(valid)))
    return hits


def main(argv):
    if argv and argv[0] == "--self-test":
        return self_test()
    if not argv:
        print(__doc__)
        return 2
    text = open(argv[0], errors="replace").read()
    w = aux_decode.blob(text, "RBSurfRec")
    if w is None:
        print("no \"RBSurfRec\" blob in this dump (is -rbgpupipe1 armed and the refresh published?)")
        return 1
    lines = []
    out = lines.append
    valid = summary(list(w), out)
    if valid is None:
        print("\n".join(lines))
        return 1
    if "--find" in argv:
        value = int(argv[argv.index("--find") + 1], 0)
        find(valid, value, out)
    elif "--all" in argv:
        for ring, s, e in valid:
            show(ring, s, e, out)
    else:
        for ring, s, e in valid:
            if e[3] & F_MATCH:
                show(ring, s, e, out)
    print("\n".join(lines))
    return 0


def self_test():
    import struct
    w = [0] * (HDR + (N + M) * ENTRY)
    w[0], w[1], w[2], w[3], w[4], w[5], w[6], w[7] = MAGIC, 3, 1, 0, 1, ENTRY, 3, 1
    def put(slot_base, s, seq, pid, r, flags, args, ret):
        b = slot_base + s * ENTRY
        w[b:b + ENTRY] = [seq, pid, r, flags] + args + ret
    args = [0] * ARGS
    args[5], args[9] = 1280, 720
    ret = [0] * RET
    ret[3] = 0x10c10000
    ret[4] = 0xf4
    put(HDR, 0, 1, 99, 0, 0, [0] * ARGS, [0] * RET)
    put(HDR, 1, 2, 99, 0, F_MATCH, args, ret)
    put(HDR, 2, 3, 99, 0, 0, [7] * ARGS, [0] * RET)
    put(HDR + N * ENTRY, 0, 2, 99, 0, F_MATCH, args, ret)
    text = '"RBSurfRec" = <%s>\n' % bytes(struct.pack("<%dI" % len(w), *w)).hex()
    lines = []
    out = lines.append
    got = aux_decode.blob(text, "RBSurfRec")
    ok = list(got) == w
    valid = summary(list(got), out)
    ok = ok and valid is not None and len(valid) == 4
    hits = find(valid, 0x10c10000, out) if valid else -1
    ok = ok and hits == 2
    out_text = "\n".join(lines)
    ok = ok and "pair (lo,0xf4)" in out_text
    print("\n".join(lines))
    print("self-test: %s" % ("ok" if ok else "FAIL"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
