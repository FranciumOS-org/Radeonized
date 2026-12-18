#!/usr/bin/env python3
"""Decode the AUX2 conversation recorded with the DAL path armed (-rbgpudal, 3bnd-t).

The plugin publishes two ioreg blobs, RBAux2First (the first runs, in order) and
RBAux2Last (the most recent runs, a ring), from src/common/rb_aux2rec.h. Each
run is (op, dword, value, repeat): op 1 = read, 2 = write; a run stands for
`repeat` identical consecutive AUX2 register accesses (status polls collapse).

    ioreg -rl -c RembrandtGPUPeer -w0 > peer.txt
    python3 tools/re/aux_decode.py peer.txt            # transactions
    python3 tools/re/aux_decode.py peer.txt --raw      # every run, in order
    python3 tools/re/aux_decode.py --self-test         # synthetic round trip

WHAT IS DECODED, AND ITS SOURCE. The AUX2 register dwords are DP_AUX2 at
BASE_IDX 2 (0x5448 + the offsets below, rb_aux.h / rb_dpcd.h). The field layout
is the one src/common/rb_dpcd.h transcribes from dce_aux.c:
    AUX_SW_DATA (0x544e)    write: RW bit 0, DATA bits 8..15, INDEX bits 16..20,
                            AUTOINCREMENT_DISABLE bit 31
                            read : reply byte in bits 8..15
    AUX_SW_CONTROL (0x5449) GO bit 0, WR_BYTES bits 16..20
    AUX_SW_STATUS (0x544c)  DONE bit 0 (polled)
A request is the SW_DATA writes with RW 0 (indexed bytes), then SW_CONTROL with
GO and WR_BYTES. Header: byte0 = action | addr[19:16], byte1 = addr[15:8],
byte2 = addr[7:0], byte3 = length-1 (when length is non-zero). A reply is a
SW_DATA write with RW 1, then SW_DATA reads: reply[0] >> 4 is the code (ACK 0,
NACK 1, DEFER 2), the rest is payload.

UNVERIFIED ON HARDWARE. dcn_3_1_2_sh_mask.h is not vendored, so these field
positions come from the transcription in rb_dpcd.h and have not been checked
against a DAL AUX2 recording. The --self-test proves the decoder agrees with the
encoding rb_dpcd.h defines, not that the DAL uses that encoding. A transaction
the decoder cannot place is printed as RAW, never dropped (rule 14).
"""

import argparse
import re
import struct
import sys

OP_READ, OP_WRITE = 1, 2
AUX2_BASE = 0x5448
SW_CONTROL = AUX2_BASE + 1
SW_STATUS = AUX2_BASE + 4
SW_DATA = AUX2_BASE + 6

ACTIONS = {
    0x90: "DPCD READ", 0x80: "DPCD WRITE",
    0x10: "I2C READ", 0x50: "I2C READ MOT",
    0x00: "I2C WRITE", 0x40: "I2C WRITE MOT",
}
REPLY = {0: "ACK", 1: "NACK", 2: "DEFER"}


def blob(text, name):
    m = re.search(r'"%s" = <([0-9a-fA-F]*)>' % re.escape(name), text)
    if not m:
        return None
    raw = bytes.fromhex(m.group(1))
    return struct.unpack("<%dI" % (len(raw) // 4), raw)


def runs_first(w):
    """-> (events, held, not_held, created, [(op, dw, val, rep)])."""
    events, held, over, created = w[0], w[1], w[2], w[3]
    out = []
    for i in range(held):
        b = 4 + 4 * i
        out.append((w[b], w[b + 1], w[b + 2], w[b + 3]))
    return events, held, over, created, out


def runs_last(w):
    """-> (events, held, created, [(op, dw, val, rep)] oldest first)."""
    events, held, head, created = w[0], w[1], w[2], w[3]
    cap = (len(w) - 4) // 4
    slots = []
    for i in range(held):
        b = 4 + 4 * i
        slots.append((w[b], w[b + 1], w[b + 2], w[b + 3]))
    start = head % cap if held == cap else 0
    ordered = [slots[(start + k) % cap] for k in range(held)]
    return events, held, created, ordered


def stream(first_w, last_w):
    """Chronological runs, with a GAP marker where neither log holds them."""
    events, fheld, fover, fcreated, first = runs_first(first_w)
    if last_w is None:
        return [("run", r) for r in first] + ([("gap", fover)] if fover else []), fcreated
    _, lheld, lcreated, last = runs_last(last_w)
    out = [("run", r) for r in first]
    # Absolute index of the ring's oldest run.
    ring_first_abs = lcreated - lheld
    gap = ring_first_abs - len(first)
    if gap > 0:
        out.append(("gap", gap))
    skip = max(0, len(first) - ring_first_abs)
    out.extend(("run", r) for r in last[skip:])
    return out, lcreated


def decode(items, verbose=False):
    """Walk the runs and group them into transactions."""
    txs = []
    req = {}
    cur = None
    reply_mode = False
    for kind, val in items:
        if kind == "gap":
            txs.append({"raw": "GAP: %d runs not recorded (neither log holds them)" % val})
            cur = None
            reply_mode = False
            continue
        op, dw, v, rep = val
        if dw == SW_DATA and op == OP_WRITE:
            if v & 1:                                   # RW 1: reply setup
                reply_mode = cur is not None
            else:
                idx = (v >> 16) & 0x1F
                req[idx] = (v >> 8) & 0xFF
            continue
        if dw == SW_DATA and op == OP_READ:
            if reply_mode and cur is not None:
                cur["reply"].extend([(v >> 8) & 0xFF] * rep)
            else:
                txs.append({"raw": "RAW read SW_DATA %#x x%d (no reply setup)" % (v, rep)})
            continue
        if dw == SW_CONTROL and op == OP_WRITE and (v & 1):
            n = (v >> 16) & 0x1F
            body = [req.get(i, None) for i in range(n)]
            missing = [i for i in range(n) if req.get(i) is None]
            req = {}
            reply_mode = False
            cur = {"polls": 0, "reply": [], "body": body}
            if missing or n < 3:
                cur["raw"] = "RAW request of %d bytes, missing index %s" % (
                    n, missing or "(under 3 bytes)")
            txs.append(cur)
            continue
        if dw == SW_STATUS and op == OP_READ:
            if cur is not None:
                cur["polls"] += rep
            continue
        if verbose:
            txs.append({"raw": "other dw %#x op %d val %#x x%d" % (dw, op, v, rep)})
    return txs


def describe(tx):
    if "raw" in tx:
        return tx["raw"]
    b = tx["body"]
    if None in b or len(b) < 3:
        return tx.get("raw", "RAW request")
    action = b[0] & 0xF0
    addr = ((b[0] & 0x0F) << 16) | (b[1] << 8) | b[2]
    length = (b[3] + 1) if len(b) >= 4 else 0
    name = ACTIONS.get(action, "action %#x" % action)
    payload = b[4:]
    reply = tx["reply"]
    code = (reply[0] >> 4) if reply else None
    data = reply[1:] if reply else []
    parts = ["%-14s addr %#x len %d" % (name, addr, length)]
    if payload and action in (0x80, 0x00, 0x40):
        parts.append("write %s" % " ".join("%02x" % x for x in payload))
    if reply:
        parts.append("reply %s" % REPLY.get(code, "code %d" % code))
        if data:
            parts.append("data %s" % " ".join("%02x" % x for x in data))
            if len(data) > 1 and len(set(data)) == 1:
                parts.append("SUSPECT: every reply byte identical (a stuck index?)")
    else:
        parts.append("no reply captured")
    parts.append("polls %d" % tx["polls"])
    return "  ".join(parts)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("ioreg", nargs="?", help="output of ioreg -rl -c RembrandtGPUPeer -w0")
    ap.add_argument("--raw", action="store_true", help="print every run in order")
    ap.add_argument("--self-test", action="store_true")
    args = ap.parse_args(argv)
    if args.self_test:
        return self_test()
    if not args.ioreg:
        ap.error("give an ioreg dump, or --self-test")
    text = open(args.ioreg, "r", errors="replace").read()
    first_w = blob(text, "RBAux2First")
    last_w = blob(text, "RBAux2Last")
    if first_w is None and last_w is None:
        print("no RBAux2First / RBAux2Last blob in %s" % args.ioreg)
        return 1
    if first_w is None:
        print("RBAux2First missing: only the ring is decoded")
        first_w = [0, 0, 0, 0]
    items, created = stream(first_w, last_w)
    print("runs created %d; events %d" % (created, first_w[0]))
    if args.raw:
        n = 0
        for kind, val in items:
            if kind == "gap":
                print("  GAP %d runs" % val)
                continue
            op, dw, v, rep = val
            print("  %6d %s dw %#x val %#010x x%d" % (
                n, "R" if op == OP_READ else "W", dw, v, rep))
            n += 1
        return 0
    for i, tx in enumerate(decode(items)):
        print("#%03d %s" % (i, describe(tx)))
    return 0


# ---- self test -------------------------------------------------------------

def encode_dpcd_read(addr, length):
    """The request as rb_aux_request_bytes writes it, for the synthetic test."""
    return [0x90 | ((addr >> 16) & 0x0F), (addr >> 8) & 0xFF, addr & 0xFF, length - 1]


def synth_dpcd_read(addr, data):
    """Runs a DPCD read would produce: request bytes, GO, polls, reply."""
    runs = []
    for i, b in enumerate(encode_dpcd_read(addr, len(data))):
        runs.append((OP_WRITE, SW_DATA, (i << 16) | (b << 8), 1))        # RW 0
    runs.append((OP_WRITE, SW_CONTROL, (4 << 16) | 1, 1))               # GO, 4 bytes
    runs.append((OP_READ, SW_STATUS, 0x0, 40))                          # polls
    runs.append((OP_READ, SW_STATUS, 0x1, 1))                           # DONE
    runs.append((OP_WRITE, SW_DATA, 0x80000001, 1))                     # RW 1 setup
    runs.append((OP_READ, SW_DATA, 0x0, 1))                             # reply code ACK
    for b in data:
        runs.append((OP_READ, SW_DATA, b << 8, 1))
    return runs


def pack_last(runs, cap=4096):
    """Pack runs as the ring would hold them (newest `cap`)."""
    held = runs[-cap:]
    head = len(runs) % cap if len(runs) >= cap else len(held)
    w = [0] * (4 + 4 * cap)
    w[0] = sum(r[3] for r in runs)
    w[1] = len(held)
    w[2] = head
    w[3] = len(runs)
    slot = [None] * cap
    for k, r in enumerate(held):
        abs_idx = len(runs) - len(held) + k
        slot[abs_idx % cap] = r
    for s, r in enumerate(slot):
        if r is None:
            continue
        b = 4 + 4 * s
        w[b:b + 4] = list(r)
    return w


def pack_first(runs, cap=1024):
    held = runs[:cap]
    w = [0] * (4 + 4 * cap)
    w[0] = sum(r[3] for r in runs)
    w[1] = len(held)
    w[2] = max(0, len(runs) - cap)
    w[3] = len(runs)
    for i, r in enumerate(held):
        b = 4 + 4 * i
        w[b:b + 4] = list(r)
    return w


def collapse(accesses):
    out = []
    for a in accesses:
        if out and out[-1][:3] == a[:3]:
            out[-1] = (a[0], a[1], a[2], out[-1][3] + a[3])
        else:
            out.append((a[0], a[1], a[2], a[3]))
    return out


def self_test():
    fails = 0

    def ck(cond, what):
        nonlocal fails
        if not cond:
            print("FAIL aux_decode: %s" % what)
            fails += 1

    data = [0x41, 0x00, 0x01, 0x00, 0x80, 0x00, 0x0c, 0x00]
    accesses = synth_dpcd_read(0x200, data)
    runs = collapse(accesses)
    ck(sum(r[3] for r in runs) == sum(a[3] for a in accesses), "collapse keeps every access")
    ck(any(r[3] == 40 for r in runs), "the 40 status polls collapse to one run")
    first_w = pack_first(runs)
    last_w = pack_last(runs)
    items, created = stream(first_w, last_w)
    txs = decode(items)
    ck(len(txs) == 1, "one transaction in the stream")
    if txs:
        tx = txs[0]
        ck("raw" not in tx, "the transaction is decoded, not RAW")
        text = describe(tx)
        ck("DPCD READ" in text and "addr 0x200" in text and "len 8" in text,
           "DPCD READ, address 0x200, length 8")
        ck("reply ACK" in text, "reply ACK")
        ck("41 00 01 00 80 00 0c 00" in text, "payload bytes in order")
        ck("polls 41" in text, "status polls kept as a count (40 + DONE)")
    # A ring that has wrapped: many transactions, the oldest are gone, the first
    # log still holds the beginning, and a GAP marker says what is missing.
    many = []
    for i in range(3000):
        many.extend(synth_dpcd_read(0x200 + i, [i & 0xFF]))
    runs = collapse(many)
    first_w = pack_first(runs)
    last_w = pack_last(runs)
    items, created = stream(first_w, last_w)
    gaps = [v for k, v in items if k == "gap"]
    ck(created == len(runs), "created counts every run")
    ck(gaps and gaps[0] > 0, "a wrapped ring shows a GAP between first and last")
    txs = decode(items)
    ck(txs and "DPCD READ" in describe(txs[0]), "the first transaction is the first read")
    ck(len([t for t in txs if "raw" not in t]) > 0, "transactions decode after the gap")
    # Break-it sanity: a stream with the reply setup missing reports RAW.
    broken = [a for a in accesses if not (a[1] == SW_DATA and a[2] == 0x80000001)]
    items2, _ = stream(pack_first(collapse(broken)), None)
    ck(any("raw" in t or "no reply" in describe(t) for t in decode(items2)),
       "a transaction with no reply setup is reported, not dropped")
    print("aux_decode: %s (%d failures)" % ("ok" if fails == 0 else "FAILED", fails))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
