#!/usr/bin/env python3
"""Decode the pipe-1 register snapshot (3bnd-bn, src/common/rb_pipesnap.h).

The plugin publishes one blob, RBPipe1Snap, from the live tick and the refresh.
Layout (dwords) is in rb_pipesnap.h (version 2, 3bnd-bq): the header word indices
are read from that file at run time, then one value per table entry (0xffffffff
where the entry was not read in the latest snapshot).

    ioreg -rl -c RembrandtGPUPeer -w0 > peer.txt
    python3 tools/re/pipesnap_decode.py peer.txt              # every entry
    python3 tools/re/pipesnap_decode.py peer.txt --changed    # only entries that moved
    python3 tools/re/pipesnap_decode.py peer.txt --pairs      # DIG0/DP0 (panel) vs DIG2/DP2 (external)
    python3 tools/re/pipesnap_decode.py --self-test

Names are read from rb_pipesnap.h at run time, so the table is not copied here.
A register not read in the latest snapshot prints "not read" (rule 14), never a
value. OTG0 frame counter is the control: if it advances and OTG1's does not, the
fault is on pipe 1. The frame lines show first, last, changes, samples.

--pairs prints instance 0 (the working internal panel) and instance 2 (the external
USB-C link) side by side for every DIG*/DP* register in the table. Field names and
masks come from third_party/linux-ref/dcn_3_1_2_sh_mask.h. A row is marked DIFF when
the raw dwords differ; a field is marked "<>" when its value differs. Fields whose
value is 0 on both sides are left out unless --all-fields is given.
"""

import argparse
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import aux_decode  # noqa: E402  (blob() reads an ioreg hex blob by name)

UNREAD = 0xFFFFFFFF
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
HEADER = os.path.join(ROOT, "src", "common", "rb_pipesnap.h")
SH_MASK = os.path.join(ROOT, "third_party", "linux-ref", "dcn_3_1_2_sh_mask.h")
ENTRY = re.compile(r'\{\s*0x([0-9a-fA-F]+)u,\s*"([A-Za-z0-9_]+)"\s*\}')
DEFINE = re.compile(r'^#define (RB_PIPESNAP_[A-Z0-9_]+)\s+(0x[0-9a-fA-F]+|\d+)u?\b', re.M)
REQUIRED = ("VER", "N", "MASK_DW", "HDR_DW", "W_RMASK", "W_CMASK", "W_SKIPPED",
            "W_OTG1_FC", "W_OTG0_FC", "W_VIOL")


def consts():
    """-> dict of the RB_PIPESNAP_* layout constants from rb_pipesnap.h (suffix -> int)."""
    with open(HEADER) as f:
        text = f.read()
    out = {}
    for m in DEFINE.finditer(text):
        out[m.group(1)[len("RB_PIPESNAP_"):]] = int(m.group(2), 0)
    missing = [k for k in REQUIRED if k not in out]
    if missing:
        raise ValueError("rb_pipesnap.h lacks %s" % ", ".join(missing))
    return out


def table():
    """-> [(dw, name)] in table order, from rb_pipesnap.h."""
    with open(HEADER) as f:
        text = f.read()
    start = text.index("rb_pipesnap_tbl[RB_PIPESNAP_N]")
    body = text[start:text.index("};", start)]
    return [(int(m.group(1), 16), m.group(2)) for m in ENTRY.finditer(body)]


def decode(w, names, c=None):
    """w: tuple of dwords. -> dict with the header fields and per-entry rows."""
    c = c or consts()
    hdr = c["HDR_DW"]
    if len(w) < hdr + len(names):
        raise ValueError("blob too short: %d dwords for %d entries" % (len(w), len(names)))
    if w[0] != c["VER"]:
        raise ValueError("blob version %d != header %d (decoder and plugin disagree)" % (w[0], c["VER"]))
    n = w[4]
    if n != len(names):
        raise ValueError("blob N %d != table %d (table and plugin disagree)" % (n, len(names)))

    def mask(base):
        return [(w[base + (i >> 5)] >> (i & 31)) & 1 for i in range(len(names))]

    read = mask(c["W_RMASK"])
    changed = mask(c["W_CMASK"])
    rows = []
    for i, (dw, name) in enumerate(names):
        v = w[hdr + i]
        rows.append({
            "i": i, "dw": dw, "name": name,
            "read": bool(read[i]), "value": v if read[i] else None,
            "changed": bool(changed[i]),
        })
    o1, o0 = c["W_OTG1_FC"], c["W_OTG0_FC"]
    return {
        "version": w[0], "seq": w[1], "ms": w[2], "why": w[3], "n": n,
        "nolive": w[5], "skipped": w[c["W_SKIPPED"]],
        "otg1": dict(zip(("first", "last", "changes", "samples"), w[o1:o1 + 4])),
        "otg0": dict(zip(("first", "last", "changes", "samples"), w[o0:o0 + 4])),
        "viol": w[c["W_VIOL"]], "rows": rows,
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


# --- 3bnd-bq: field names from the sh_mask header -----------------------------

SHIFT_RE = re.compile(r'^#define ([A-Z0-9_]+?)__([A-Z0-9_]+)__SHIFT\s+0x([0-9a-fA-F]+)', re.M)
MASK_RE = re.compile(r'^#define ([A-Z0-9_]+?)__([A-Z0-9_]+)_MASK\s+0x([0-9a-fA-F]+)L', re.M)


def sh_fields(path=SH_MASK, regs=None):
    """-> {reg: [(field, mask, shift)]} for the registers in `regs` (a set of names),
    in header order. A field needs both its _MASK and its __SHIFT line."""
    with open(path) as f:
        text = f.read()
    masks, shifts, order = {}, {}, {}
    for m in MASK_RE.finditer(text):
        reg, fld = m.group(1), m.group(2)
        if regs is not None and reg not in regs:
            continue
        masks[(reg, fld)] = int(m.group(3), 16)
        order.setdefault(reg, [])
        if fld not in order[reg]:
            order[reg].append(fld)
    for m in SHIFT_RE.finditer(text):
        reg, fld = m.group(1), m.group(2)
        if (reg, fld) in masks:
            shifts[(reg, fld)] = int(m.group(3), 16)
    return {reg: [(f, masks[(reg, f)], shifts[(reg, f)]) for f in flds if (reg, f) in shifts]
            for reg, flds in order.items()}


def twin_name(name):
    """DIG0_x -> DIG2_x and DP0_x -> DP2_x; None for anything else."""
    if name.startswith("DIG0_"):
        return "DIG2_" + name[5:]
    if name.startswith("DP0_"):
        return "DP2_" + name[4:]
    return None


def pairs_rows(d):
    """-> [(panel_row, external_row)] for every DIG0/DP0 entry with its DIG2/DP2 twin."""
    by = {r["name"]: r for r in d["rows"]}
    out = []
    for r in d["rows"]:
        t = twin_name(r["name"])
        if t is not None and t in by:
            out.append((r, by[t]))
    return out


def report_pairs(d, out=sys.stdout, all_fields=False):
    w = out.write
    pr = pairs_rows(d)
    regs = set(r["name"] for r, _ in pr)
    fields = sh_fields(regs=regs | set(twin_name(x) for x in regs))
    w("RBPipe1Snap pairs (instance 0 = panel, instance 2 = external)  seq %d  at %d ms\n"
      % (d["seq"], d["ms"]))
    w("pairs %d  rows marked DIFF differ in raw dword; '<>' marks a field whose value differs\n\n" % len(pr))
    ndiff = 0
    nread = 0
    for p0, p2 in pr:
        reg0 = p0["name"]
        reg2 = p2["name"]
        if not p0["read"] or not p2["read"]:
            w("%s / %s  %s\n" % (reg0, reg2, "not read (panel)" if not p0["read"] else "not read (ext)"))
            continue
        nread += 1
        v0, v2 = p0["value"], p2["value"]
        diff = v0 != v2
        ndiff += 1 if diff else 0
        w("%s / %s  0x%08x / 0x%08x%s\n" % (reg0, reg2, v0, v2, "  DIFF" if diff else ""))
        for fld, mask, shift in fields.get(reg0, []):
            a = (v0 & mask) >> shift
            b = (v2 & mask) >> shift
            if a == 0 and b == 0 and not all_fields:
                continue
            w("    %-44s %6s %6s%s\n" % (fld, "0x%x" % a, "0x%x" % b, "  <>" if a != b else ""))
    w("\n%d of %d read pairs differ\n" % (ndiff, nread))


def self_test():
    names = table()
    c = consts()
    n = len(names)
    assert n == 175, n
    assert c["N"] == n and c["VER"] == 2 and c["HDR_DW"] == 34, c
    assert names[2][1] == "OTG1_OTG_STATUS_FRAME_COUNT" and names[2][0] == 0x508C
    assert names[105][1] == "OTG0_OTG_STATUS_FRAME_COUNT" and names[105][0] == 0x500C
    hdr = c["HDR_DW"]
    w = [0] * (hdr + n)
    w[0], w[1], w[2], w[3], w[4] = c["VER"], 7, 1234, 0, n
    for i in range(n):
        if i != 50:          # entry 50 is not read
            w[c["W_RMASK"] + (i >> 5)] |= 1 << (i & 31)
    w[c["W_CMASK"] + 0] = 1 << 10      # entry 10 moved
    w[c["W_SKIPPED"]] = 1
    w[c["W_OTG1_FC"]:c["W_OTG1_FC"] + 4] = [5, 7, 1, 4]
    w[c["W_OTG0_FC"]:c["W_OTG0_FC"] + 4] = [9, 9, 0, 4]
    for i in range(n):
        w[hdr + i] = UNREAD if i == 50 else 0x100 + i
    w[hdr + 10] = 0x2000
    # Every panel/external twin gets the same value, except one pair: DIG0_DIG_FE_CNTL
    # source select 0 vs DIG2 select 3. So exactly one pair must be reported DIFF.
    idx = {nm: i for i, (_, nm) in enumerate(names)}
    for nm, i0 in idx.items():
        t = twin_name(nm)
        if t is not None and t in idx:
            w[hdr + idx[t]] = w[hdr + i0]
    ix0, ix2 = idx["DIG0_DIG_FE_CNTL"], idx["DIG2_DIG_FE_CNTL"]
    w[hdr + ix0] = 0x0
    w[hdr + ix2] = 0x3
    # Pairs with both sides read (entry 50 is not read, so its pair is "not read", not counted).
    n_pairs = len([nm for nm in idx if twin_name(nm) in idx and idx[nm] != 50 and idx[twin_name(nm)] != 50])
    blob = struct.pack("<%dI" % len(w), *w)
    got = struct.unpack("<%dI" % (len(blob) // 4), blob)
    d = decode(got, names, c)
    assert d["rows"][50]["read"] is False and d["rows"][50]["value"] is None
    assert d["rows"][10]["changed"] is True and d["rows"][10]["value"] == 0x2000
    assert d["otg1"]["changes"] == 1 and d["otg0"]["changes"] == 0 and d["otg1"]["samples"] == 4
    assert d["skipped"] == 1
    assert [r["name"] for r in d["rows"] if r["changed"]] == [names[10][1]]
    import io
    buf = io.StringIO()
    report(d, changed_only=False, out=buf)
    text = buf.getvalue()
    assert "not read" in text and "ADVANCING" in text and "OTG0 frame (panel, control)" in text
    # 3bnd-bq: the field table comes from the sh_mask header, and the pair report marks the diff.
    f = sh_fields(regs={"DIG0_DIG_FE_CNTL"})
    assert ("DIG_SOURCE_SELECT", 0x7, 0x0) in f["DIG0_DIG_FE_CNTL"], f.get("DIG0_DIG_FE_CNTL", [])[:3]
    buf = io.StringIO()
    report_pairs(d, out=buf)
    pt = buf.getvalue()
    assert "DIG0_DIG_FE_CNTL / DIG2_DIG_FE_CNTL" in pt and "DIFF" in pt
    assert "DIG_SOURCE_SELECT" in pt and "<>" in pt
    assert "1 of %d read pairs differ" % n_pairs in pt, (n_pairs, pt[-200:])
    # Break-it: a table that disagrees with N must be refused.
    try:
        decode(got[:4] + (105,) + got[5:], names, c)
        raise AssertionError("N mismatch was not refused")
    except ValueError:
        pass
    # Break-it: a version-1 blob must be refused.
    try:
        decode((1,) + got[1:], names, c)
        raise AssertionError("version mismatch was not refused")
    except ValueError:
        pass
    print("pipesnap_decode: self-test ok (%d entries, header %d dwords)" % (n, hdr))
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("ioreg", nargs="?", help="output of ioreg -rl -c RembrandtGPUPeer -w0")
    ap.add_argument("--changed", action="store_true", help="only entries whose value moved from its first read")
    ap.add_argument("--pairs", action="store_true", help="instance 0 vs instance 2 side by side, with field names")
    ap.add_argument("--all-fields", action="store_true", help="with --pairs: also print fields that are 0 on both sides")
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
    d = decode(w, table())
    if a.pairs:
        report_pairs(d, all_fields=a.all_fields)
    else:
        report(d, changed_only=a.changed)
    return 0


if __name__ == "__main__":
    sys.exit(main())
