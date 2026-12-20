#!/usr/bin/env python3
"""Decode RBSurfRes (3bnd-dj, src/common/rb_surfres.h): the IOSurface resource record
published by the plugin under -rbgpupipe1.

    ioreg -l -w0 > ioreg.txt
    python3 tools/re/surfres_decode.py ioreg.txt                       # summary, sizes, matches, changes
    python3 tools/re/surfres_decode.py ioreg.txt --find 0x12c8d000     # where that low dword sits
    python3 tools/re/surfres_decode.py ioreg.txt --sizes               # RBSurfSizes (3bnd-en): distinct sizes
    python3 tools/re/surfres_decode.py --self-test

The external desktop's live address is 0xf4_<lo>: --find searches every valid entry (matches
and changes) for the low dword. A hit followed by 0x000000f4 in the next dword is reported as
a (lo, 0xf4) pair. For each hit the decoder also prints the candidate base: lo minus the
offset the AMD helper would add (kind 0 or 0x80: qword +0xf8; 0x82: dword +0xfc). The base is
the MC base of the mem object, which the recorder does not call (not proven), so a hit in the
mem or object region is the answer to name next.

Entries with seq 0 were not finished when the blob was copied; they are skipped and counted.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import aux_decode  # noqa: E402

MAGIC = 0x31535253          # "SRS1"
BLOB_HDR = 12
SIZE_N = 16
SIZE_DW = 4
MATCH_N = 16
CHG_N = 8
HDR = 16
RES = 128
MEM = 64
OBJ = 64
ENTRY = HDR + RES + MEM + OBJ
F = {0x1: "MATCH", 0x2: "CHANGE", 0x4: "GONE", 0x8: "MEM80", 0x10: "RESBAD",
     0x20: "MEMBAD", 0x40: "OBJBAD", 0x80: "PITCH"}
WHY = {0: "ok", 1: "disarmed", 2: "no symbol", 3: "prologue", 4: "route refused", 5: "no nofault copy"}
RES_OFF = {"kind": 0x14, "obj": 0x40, "mem80": 0x80, "mem88": 0x88, "off64": 0xf8, "off32": 0xfc}


def q(w, off):
    """Qword at byte offset off of a dword list (little-endian)."""
    i = off // 4
    return w[i] | (w[i + 1] << 32)


def offset_for(kind, w):
    """The AMD helper's offset for this kind (journal 3bnd-dj, flip helper disassembly)."""
    if kind in (0, 0x80):
        return q(w, RES_OFF["off64"]), "qword +0xf8"
    if kind == 0x82:
        return w[RES_OFF["off32"] // 4], "dword +0xfc"
    return 0, "no offset (kind 0x%x)" % kind


def valid_entries(w, out):
    """(ring, slot, dwords) for every valid entry in the match and change rings."""
    base = BLOB_HDR + SIZE_N * SIZE_DW
    found = []
    torn = 0
    for ring, count in (("match", MATCH_N), ("change", CHG_N)):
        for s in range(count):
            off = base + s * ENTRY
            e = w[off:off + ENTRY]
            if len(e) < ENTRY:
                continue
            if e[0] == 0:
                if any(e[1:]):
                    torn += 1
                continue
            found.append((ring, s, e))
        base += count * ENTRY
    out("  valid entries %d (seq 0 with data: %d torn, skipped)" % (len(found), torn))
    return found


def flags_text(f):
    return " ".join(name for bit, name in sorted(F.items()) if f & bit) or "-"


def show(ring, s, e, out):
    f = e[1]
    res = e[12] | (e[13] << 32)
    mem = e[14] | (e[15] << 32)
    out("  %s[%2d] seq=%d flags=0x%x [%s] slot=%d plane=%d a5=%d"
        % (ring, s, e[0], f, flags_text(f), e[11], e[9], e[10]))
    if ring == "match":
        alloc = e[7] | (e[8] << 32)
        out("     size %dx%d bpr=%d fmt=0x%x surface_id=0x%x alloc=0x%x"
            % (e[2], e[3], e[4], e[5], e[6], alloc))
    out("     res 0x%x  mem 0x%x" % (res, mem))
    res_w = e[HDR:HDR + RES]
    kind = res_w[RES_OFF["kind"] // 4] & 0xff
    off, how = offset_for(kind, res_w)
    out("     kind byte +0x14 = 0x%02x  offset %s = 0x%x  (lo = base + 0x%x)"
        % (kind, how, off, off))
    out("     res +0x88 0x%x  +0x80 0x%x  +0x40 0x%x  +0xfc 0x%08x"
        % (q(res_w, 0x88), q(res_w, 0x80), q(res_w, 0x40), res_w[RES_OFF["off32"] // 4]))


def find(valid, value, out):
    """Hits of the low dword value in the res, mem and object dwords, with the pair check."""
    hits = 0
    lo = value & 0xffffffff
    for ring, s, e in valid:
        kind = e[HDR + RES_OFF["kind"] // 4] & 0xff
        off, _ = offset_for(kind, e[HDR:HDR + RES])
        regions = (("res", HDR, RES), ("mem", HDR + RES, MEM), ("obj", HDR + RES + MEM, OBJ))
        for name, start, n in regions:
            seg = e[start:start + n]
            for i, v in enumerate(seg):
                if v != lo:
                    continue
                hits += 1
                nxt = seg[i + 1] if i + 1 < len(seg) else None
                pair = " PAIR (lo,0xf4)" if nxt == 0xf4 else ""
                cand = "" if not off else "  (if this is the live lo: base 0x%x)" % ((lo - off) & 0xffffffff)
                out("  HIT %s[%2d] seq=%d %s dword %d (offset 0x%x)%s%s"
                    % (ring, s, e[0], name, i, i * 4, pair, cand))
    out("find 0x%08x: %d hit(s) in %d valid entries" % (lo, hits, len(valid)))
    return hits


def summary(w, out):
    if len(w) < BLOB_HDR or w[0] != MAGIC:
        out("no RBSurfRes blob (magic %s)" % (hex(w[0]) if w else "none"))
        return None
    calls, matched, routed, why = w[1], w[2], w[3], w[4]
    want_w, want_h, tracked, chg, chg_over, gone, esz = w[5], w[6], w[7], w[8], w[9], w[10], w[11]
    out("RBSurfRes: calls=%d matched=%d routed=%d why=%d (%s) want=%dx%d tracked=%d"
        % (calls, matched, routed, why, WHY.get(why, "?"), want_w, want_h, tracked))
    out("  changes=%d refused=%d gone=%d entry=%d dwords" % (chg, chg_over, gone, esz))
    if esz != ENTRY:
        out("  entry size %d differs from this decoder (%d): refused" % (esz, ENTRY))
        return None
    out("  last sizes (w x h, bpr, fmt), newest last:")
    n = min(calls, SIZE_N)
    for k in range(n):
        slot = (calls - n + k) % SIZE_N
        b = BLOB_HDR + slot * SIZE_DW
        out("    %5d x %-5d bpr=%-6d fmt=0x%x" % (w[b], w[b + 1], w[b + 2], w[b + 3]))
    valid = valid_entries(w, out)
    for ring, s, e in valid:
        show(ring, s, e, out)
    return valid


SS_MAGIC = 0x315a5353       # "SSZ1" (3bnd-en, src/common/rb_surfsizes.h)
SS_HDR = 3
SS_N = 16
SS_DW = 5
L10R = 0x6c313072           # 'l10r'


def sizes_text(w, out):
    """RBSurfSizes (3bnd-en): distinct (w, h, bpr, fmt) tuples at any size, with counts.
    A 1920x1080 row is the 1080p calls; 'over' counts calls whose tuple was not kept."""
    if len(w) < SS_HDR or w[0] != SS_MAGIC:
        out("no RBSurfSizes blob (magic %s)" % (hex(w[0]) if w else "none"))
        return False
    n, over = w[1], w[2]
    out("RBSurfSizes: distinct=%d over=%d (calls whose tuple was not kept)" % (n, over))
    for i in range(min(n, SS_N)):
        b = SS_HDR + i * SS_DW
        tag = "  (l10r)" if w[b + 3] == L10R else ""
        out("  %5d x %-5d bpr=%-6d fmt=0x%08x count=%d%s"
            % (w[b], w[b + 1], w[b + 2], w[b + 3], w[b + 4], tag))
    return True


def self_test_sizes():
    words = [SS_MAGIC, 2, 3] + [0] * (SS_N * SS_DW)
    words[SS_HDR:SS_HDR + SS_DW] = [1920, 1080, 7680, L10R, 41]
    words[SS_HDR + SS_DW:SS_HDR + 2 * SS_DW] = [1280, 720, 5120, L10R, 7]
    lines = []
    ok = sizes_text(words, lines.append)
    text = "\n".join(lines)
    ok = ok and "distinct=2 over=3" in text and "1920 x 1080" in text and "(l10r)" in text and "count=41" in text
    print(text)
    return ok


def self_test():
    """A synthetic blob: one match, kind 0x82, offset 0x2a000, the live low dword at mem+0x10
    followed by 0xf4 (the pair), so --find reports PAIR and the candidate base 0x12c63000."""
    words = [0] * (BLOB_HDR + SIZE_N * SIZE_DW + (MATCH_N + CHG_N) * ENTRY)
    words[0], words[1], words[2], words[3], words[4] = MAGIC, 2, 1, 1, 0
    words[5], words[6], words[7], words[11] = 1280, 720, 1, ENTRY
    words[BLOB_HDR], words[BLOB_HDR + 1], words[BLOB_HDR + 2], words[BLOB_HDR + 3] = 1280, 720, 5120, 4
    base = BLOB_HDR + SIZE_N * SIZE_DW
    e = words[base:base + ENTRY]
    e[0], e[1], e[2], e[3], e[4], e[5] = 1, 0x81, 1280, 720, 5120, 0x2101010
    e[9], e[12], e[13], e[14], e[15] = 1, 0x0, 0xffffff80, 0x0, 0xffffff80
    e[HDR + RES_OFF["kind"] // 4] = 0x82
    e[HDR + RES_OFF["off32"] // 4] = 0x2a000
    e[HDR + 0x88 // 4] = 0x11110000
    e[HDR + RES + 4] = 0x12c8d000
    e[HDR + RES + 5] = 0xf4
    words[base:base + ENTRY] = e
    lines = []
    valid = summary(words, lines.append)
    ok = valid is not None and len(valid) == 1
    h = find(valid, 0x12c8d000, lines.append) if ok else 0
    text = "\n".join(lines)
    ok = ok and h == 1 and "PAIR (lo,0xf4)" in text and "base 0x12c63000" in text
    print(text)
    print("self-test: " + ("ok" if ok else "FAILED"))
    return 0 if ok else 1


def main(argv):
    if argv and argv[0] == "--self-test":
        ok_sizes = self_test_sizes()
        print("self-test sizes: " + ("ok" if ok_sizes else "FAILED"))
        return self_test() if ok_sizes else 1
    if not argv:
        print(__doc__)
        return 2
    if "--sizes" in argv:
        path = [a for a in argv if a != "--sizes"][0]
        text = open(path, errors="replace").read()
        w = aux_decode.blob(text, "RBSurfSizes")
        if w is None:
            print('no "RBSurfSizes" blob in this dump (is -rbgpupipe1 armed, and did the refresh publish?)')
            return 1
        lines = []
        sizes_text(list(w), lines.append)
        print("\n".join(lines))
        return 0
    find_value = None
    if len(argv) >= 3 and argv[1] == "--find":
        find_value = int(argv[2], 0)
    text = open(argv[0], errors="replace").read()
    w = aux_decode.blob(text, "RBSurfRes")
    if w is None:
        print('no "RBSurfRes" blob in this dump (is -rbgpupipe1 armed, and did the refresh publish?)')
        return 1
    lines = []
    valid = summary(list(w), lines.append)
    if valid is None:
        print("\n".join(lines))
        return 1
    if find_value is not None:
        find(valid, find_value, lines.append)
    print("\n".join(lines))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
