#!/usr/bin/env python3
"""Decode the AppleGPUWrangler reply recorder (3bnd-ck, src/common/rb_wrangler.h).

The plugin records what AppleGPUWrangler's user client returns to the CoreDisplay
association builder for selectors 0xa0000001 and 0xa0000002, by routing AppleGraphicsDeviceControl::
filtered_doDeviceAttribute (the function every selector of that client passes through). It publishes
the blob RBWrangler from the refresh thread, and the counters wr_* in RBGPUDiag on every refresh.

    ioreg -l -w0 > ioreg.txt                     # one dump: the peer blob, RBGPUDiag, framebuffers
    python3 tools/re/wrangler_decode.py ioreg.txt
    python3 tools/re/wrangler_decode.py ioreg.txt --dump-b 0x200   # raw dwords of the slot B reply
    python3 tools/re/wrangler_decode.py --self-test

What it prints, in order:
  1. The route and call counters, and what each says about an absent blob (rule 14).
  2. Slot A (0xa0000001) and slot B (0xa0000002): Apple's return, the caller's capacity,
     the length Apple wrote, the bytes copied, and whether the copy was cut.
  3. Every registry ID of a framebuffer or accelerator (from the ioreg dump) found inside
     the slot B reply: a qword match is a full 64-bit ID; a dword match is only the low
     32 bits and is weak. The laptop's RBAMDFramebuffer is marked.
  4. The reply's device block read by the 3bnd-ci reading of the writer. That reading is
     NOT proven (3bnd-ci disagreed with the matcher about the entry base), so it is printed
     for comparison and labelled as such.

Nothing here writes. The reply is read from the blob only.
"""

import argparse
import re
import struct
import sys
import os

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import aux_decode  # noqa: E402  (blob(text, name) -> tuple of dwords, or None)

MAGIC = 0x52425752
VER = 1
HDR_DW = 32
REPLY_MAX = 0x23bc
SLOT_A = 8
SLOT_B = 18
SLOT_N = 10
FIELDS = ["hits", "rc", "cap", "len", "in", "copied", "cut", "badptr", "outhi", "api"]
ROUTE = {
    0: "off (not wanted: no -rbgpudalbind, or -rbgpunowranglerlog)",
    1: "ON: recorder-only route on filtered_doDeviceAttribute",
    2: "ON: the AGDC bridge's own route (-rbgpuagdc)",
    8: "WAIT: wanted, but the AGDC kext-load callback has not routed it",
    9: "AGDC path entered (-rbgpuagdc), route not made (see agdc_error)",
    10: "NOSYM: filtered_doDeviceAttribute did not resolve",
    11: "PROLOGUE: bytes at filtered_doDeviceAttribute differ from the measured prologue",
    12: "FAILED: routeMultiple refused",
}
FB_LINE = re.compile(r"\+-o (?P<name>.+?)\s+<class (?P<cls>\w+), id (?P<id>0x[0-9a-fA-F]+)")
FB_CLASS = re.compile(r"Framebuffer|Accelerator|Wrangler|Presentment", re.I)
DIAG_KEY = re.compile(r'"(wr_\w+)"=(-?\d+)')


def registry_ids(text):
    """-> [(name, class, id)] for framebuffers, accelerators and the wrangler, from an ioreg dump."""
    out = []
    seen = set()
    for line in text.splitlines():
        m = FB_LINE.search(line)
        if not m or not FB_CLASS.search(m.group("cls")):
            continue
        key = (m.group("cls"), int(m.group("id"), 16))
        if key in seen:
            continue
        seen.add(key)
        out.append((m.group("name").strip(), m.group("cls"), int(m.group("id"), 16)))
    return out


def diag(text):
    d = {}
    m = re.search(r'"RBGPUDiag" = \{[^\n]*', text)
    src = m.group(0) if m else text
    for k, v in DIAG_KEY.findall(src):
        d[k] = int(v)
    return d


def payload_bytes(w):
    """Blob dwords -> (header dict, slot dicts, A bytes, B bytes) or None."""
    if len(w) < HDR_DW + 1 + REPLY_MAX // 4 or w[0] != MAGIC:
        return None
    raw = struct.pack("<%dI" % len(w), *w)
    hdr = {"ver": w[1], "seq": w[2], "route": w[3], "calls": w[4], "dropped": w[5]}
    slots = []
    for base in (SLOT_A, SLOT_B):
        slots.append({f: w[base + i] for i, f in enumerate(FIELDS)})
    a = raw[HDR_DW * 4:HDR_DW * 4 + 4]
    b = raw[(HDR_DW + 1) * 4:(HDR_DW + 1) * 4 + REPLY_MAX]
    return hdr, slots, a, b


def find_ids(b, copied, fbs):
    """-> {id: ([qword offsets], [dword-low offsets])} over the copied part of slot B."""
    res = {}
    n = min(copied, len(b))
    for name, cls, fid in fbs:
        q = [off for off in range(0, max(0, n - 7), 4)
             if struct.unpack_from("<Q", b, off)[0] == fid]
        lo = [off for off in range(0, max(0, n - 3), 4)
              if struct.unpack_from("<I", b, off)[0] == (fid & 0xffffffff)]
        res[fid] = (q, lo)
    return res


def report(text, dump_b=0, out=sys.stdout):
    w = aux_decode.blob(text, "RBWrangler")
    d = diag(text)
    fbs = registry_ids(text)

    def p(s=""):
        out.write(s + "\n")

    p("== counters (RBGPUDiag, refreshed every refresh)")
    if not d:
        p("  RBGPUDiag has no wr_* keys: the plugin did not run this recorder (no -rbgpudalbind, "
          "or an older build).")
    else:
        route = d.get("wr_route")
        p("  route %s: %s" % (route, ROUTE.get(route, "unknown")))
        p("  filter() entries while routed (wr_calls)  %s" % d.get("wr_calls"))
        p("  hits: 0xa0000001 %s   0xa0000002 %s   dropped %s   badptr %s" % (
            d.get("wr_hit_a"), d.get("wr_hit_b"), d.get("wr_dropped"), d.get("wr_badptr")))
        p("  Apple's rc: A 0x%x   B 0x%x" % (d.get("wr_rc_a", 0) & 0xffffffff,
                                           d.get("wr_rc_b", 0) & 0xffffffff))
        p("  A: len %s   B: cap %s  len %s  copied %s  cut %s  outhi 0x%x" % (
            d.get("wr_len_a"), d.get("wr_cap_b"), d.get("wr_len_b"), d.get("wr_copied_b"),
            d.get("wr_cut_b"), d.get("wr_outhi_b", 0) & 0xffffffff))
        p("  reading the counters:")
        if route in (1, 2) and not d.get("wr_calls"):
            p("    route is on but filter() was never entered: AppleGraphicsDeviceControl's "
              "filtered path did not run this boot (no AGDC user client was opened).")
        elif route in (1, 2) and d.get("wr_calls") and not (d.get("wr_hit_a") or d.get("wr_hit_b")):
            p("    filter() ran, but not with 0xa0000001/0xa0000002: the wrangler's client answers "
              "those selectors on another path. Route the next function (not proven).")
        elif route in (1, 2) and d.get("wr_hit_b") and w is None:
            p("    slot B was hit but no RBWrangler blob is in this dump: read a later dump "
              "(the publish runs on the refresh).")
        elif route in (8, 9, 10, 11, 12):
            p("    the route was not made: see the route line above and agdc_error / wr_fn in RBGPUDiag.")
        elif route == 0:
            p("    recorder off: a boot without -rbgpudalbind, or with -rbgpunowranglerlog.")

    p("")
    p("== blob RBWrangler")
    if w is None:
        p("  not in this dump. Absence is explained by the counters above (rule 14).")
        return 1
    parsed = payload_bytes(w)
    if parsed is None:
        p("  present but not a v%d recorder blob (magic/length): refusing to read it." % VER)
        return 1
    hdr, slots, a, b = parsed
    if hdr["ver"] != VER:
        p("  blob version %d, decoder knows %d: refusing to read it." % (hdr["ver"], VER))
        return 1
    p("  seq %d (even = a consistent snapshot)   calls %d   dropped %d   route %d" % (
        hdr["seq"], hdr["calls"], hdr["dropped"], hdr["route"]))
    for name, s in (("A 0xa0000001", slots[0]), ("B 0xa0000002", slots[1])):
        p("  slot %s: hits %d  rc 0x%08x  cap %d  len %d  in %d  copied %d  cut %d  badptr %d  "
          "outhi 0x%08x  api %d" % (name, s["hits"], s["rc"], s["cap"], s["len"], s["in"],
                                    s["copied"], s["cut"], s["badptr"], s["outhi"], s["api"]))
    if slots[0]["copied"]:
        p("  A bytes: %s   dword 0x%08x" % (a[:slots[0]["copied"]].hex(),
                                             struct.unpack("<I", a)[0]))
    copied = slots[1]["copied"]
    if not copied:
        p("  B: nothing copied (hits %d). Read the route and the counters above." % slots[1]["hits"])
        return 0

    p("")
    p("== registry IDs inside the slot B reply (%d copied bytes)" % copied)
    if not fbs:
        p("  no framebuffer or accelerator IDs in this dump: include a full `ioreg -l -w0` dump.")
    else:
        found = find_ids(b, copied, fbs)
        for name, cls, fid in fbs:
            q, lo = found[fid]
            mark = "  <== laptop" if name.startswith("RBAMD") or cls.startswith("RBAMD") else ""
            if name.startswith("ATY,Belknap"):
                mark = "  <== Belknap"
            if q:
                p("  %-34s %-28s 0x%09x  qword at %s%s" % (name[:34], cls[:28], fid,
                                                           ", ".join("0x%x" % o for o in q), mark))
            elif lo:
                p("  %-34s %-28s 0x%09x  low dword only (weak) at %s%s" % (
                    name[:34], cls[:28], fid, ", ".join("0x%x" % o for o in lo), mark))
            else:
                p("  %-34s %-28s 0x%09x  not in the copied reply%s" % (name[:34], cls[:28], fid, mark))

    p("")
    p("== device block, 3bnd-ci reading (NOT proven; compare, do not trust)")
    n = struct.unpack_from("<I", b, 0)[0]
    p("  dword0 (device count) = %d   cap 16" % n)
    for k in range(min(n, 16)):
        base = 0x3c + 0x238 * k
        if base + 0x28 > copied:
            p("  device %d: block at 0x%x is past the copied bytes" % (k, base))
            break
        subs = struct.unpack_from("<I", b, base + 0x18)[0]
        c8 = struct.unpack_from("<Q", b, base + 0x08)[0] if base + 0x10 <= copied else 0
        c220 = struct.unpack_from("<Q", b, base + 0x220)[0] if base + 0x228 <= copied else 0
        p("  device %d @0x%x: subs %d   +0x08 0x%x   +0x220 0x%x" % (k, base, subs, c8, c220))
        for j in range(min(subs, 8)):
            xo = base + 0x20 + 16 * j
            yo = base + 0x28 + 16 * j
            if yo + 8 > copied:
                break
            X = struct.unpack_from("<Q", b, xo)[0]
            Y = struct.unpack_from("<Q", b, yo)[0]
            p("    sub %d: X 0x%x  Y 0x%x" % (j, X, Y))

    if dump_b:
        p("")
        p("== first %d bytes of slot B as dwords (offset: value)" % dump_b)
        for off in range(0, min(dump_b, copied), 4):
            p("  0x%04x: 0x%08x" % (off, struct.unpack_from("<I", b, off)[0]))
    return 0


def build_blob(fb_ids, copied_b=0x200, ret_b=0, rc_a=0):
    """Synthetic v1 blob for the self test. fb_ids are written as qwords at known offsets."""
    raw_b = bytearray(REPLY_MAX)
    struct.pack_into("<I", raw_b, 0, 1)                    # device count
    for i, fid in enumerate(fb_ids):
        struct.pack_into("<Q", raw_b, 0x58 + 8 * i, fid)   # ids at 0x58, 0x60, ...
    w = [0] * (HDR_DW + 1 + REPLY_MAX // 4)
    w[0], w[1], w[2], w[3], w[4], w[5] = MAGIC, VER, 2, 1, 7, 0
    slot_a = [1, rc_a, 4, 4, 0, 4, 0, 0, 0xffffff80, 3]
    slot_b = [1, ret_b, REPLY_MAX, REPLY_MAX, 0x23bc, copied_b, 1 if copied_b < REPLY_MAX else 0,
              0, 0xffffff80, 3]
    for i, v in enumerate(slot_a):
        w[SLOT_A + i] = v
    for i, v in enumerate(slot_b):
        w[SLOT_B + i] = v
    raw = bytearray(struct.pack("<%dI" % len(w), *w))
    raw[HDR_DW * 4:HDR_DW * 4 + 4] = bytes([0x11, 0x22, 0x33, 0x44])
    raw[(HDR_DW + 1) * 4:(HDR_DW + 1) * 4 + REPLY_MAX] = raw_b
    return struct.unpack("<%dI" % (len(raw) // 4), bytes(raw))


def self_test():
    fails = 0

    def ck(cond, what):
        nonlocal fails
        if not cond:
            fails += 1
            print("FAIL wrangler_decode: %s" % what)

    laptop, belknap = 0x100000568, 0x1000005d1
    w = build_blob([laptop, belknap], copied_b=0x200)
    text = ('"RBWrangler" = <%s>\n'
            '+-o RBAMDFramebuffer  <class RBAMDFramebuffer, id 0x100000568, registered>\n'
            '+-o ATY,Belknap  <class IOFramebuffer, id 0x1000005d1, registered>\n'
            '+-o Other  <class IOFramebuffer, id 0x100000999, registered>\n'
            '"RBGPUDiag" = {"wr_route"=1,"wr_calls"=7,"wr_hit_a"=1,"wr_hit_b"=1,"wr_dropped"=0}\n'
            % bytes(struct.pack("<%dI" % len(w), *w)).hex())
    ck(aux_decode.blob(text, "RBWrangler") == w, "self test: blob round trip")
    ck(diag(text).get("wr_calls") == 7 and diag(text).get("wr_route") == 1, "self test: diag keys")
    fbs = registry_ids(text)
    ck(any(i == laptop for _, _, i in fbs) and any(i == belknap for _, _, i in fbs),
       "self test: framebuffer IDs parsed from ioreg lines")
    parsed = payload_bytes(w)
    ck(parsed is not None and parsed[0]["calls"] == 7, "self test: header")
    ck(parsed[2][:4] == bytes([0x11, 0x22, 0x33, 0x44]), "self test: slot A bytes")
    found = find_ids(parsed[3], 0x200, fbs)
    ck(found[laptop][0] == [0x58], "self test: laptop qword found at 0x58")
    ck(found[belknap][0] == [0x60], "self test: Belknap qword found at 0x60")
    ck(found[0x100000999][0] == [], "self test: an absent ID is not reported")
    # The copy stops at `copied`: an ID past it must not match.
    found2 = find_ids(parsed[3], 0x40, fbs)
    ck(found2[laptop][0] == [] and found2[belknap][0] == [], "self test: IDs past copied are not matched")
    # Guards: wrong magic, short blob, wrong version.
    bad = list(w)
    bad[0] = 0
    ck(payload_bytes(tuple(bad)) is None, "self test: wrong magic refused")
    ck(payload_bytes(w[:100]) is None, "self test: short blob refused")
    import io
    buf = io.StringIO()
    rc = report(text, out=buf)
    ck(rc == 0, "self test: report returns 0 on a good blob")
    s = buf.getvalue()
    ck("<== laptop" in s and "<== Belknap" in s, "self test: report marks laptop and Belknap")
    ck("qword at 0x58" in s and "qword at 0x60" in s, "self test: report prints the offsets")
    buf2 = io.StringIO()
    report('"RBGPUDiag" = {"wr_route"=8,"wr_calls"=0}\n', out=buf2)
    ck("not in this dump" in buf2.getvalue(), "self test: absent blob is explained by counters")
    print("wrangler_decode self-test: %s (%d failures)" % ("ok" if not fails else "FAILED", fails))
    return 1 if fails else 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("ioreg", nargs="?", help="output of ioreg -l -w0")
    ap.add_argument("--dump-b", type=lambda s: int(s, 0), default=0,
                    help="also print the first N bytes of slot B as dwords")
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args(argv)
    if a.self_test:
        return self_test()
    if not a.ioreg:
        ap.error("ioreg dump required (or --self-test)")
    with open(a.ioreg, errors="replace") as f:
        text = f.read()
    return report(text, dump_b=a.dump_b)


if __name__ == "__main__":
    sys.exit(main())
