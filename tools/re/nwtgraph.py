#!/usr/bin/env python3
"""3nwt: static call graph below a root in AMDRadeonX6000Framebuffer.

    objdump -d --no-show-raw-insn build/re/AMDRadeonX6000Framebuffer > build/re/fb.dis
    python3 tools/re/nwtgraph.py build/re/fb.dis 0xbfb9fa6 0xc02b717 0xc02b779
    python3 tools/re/nwtgraph.py --loops build/re/fb.dis       # whole file (3nwt-c)

--loops walks EVERY function, not only the subtree of a root (3nwt-c). For each
counted delay loop (a backward branch whose span holds a delay call) it prints
the function, the loop, the register reads and writes inside, and the BOUND
the loop's compare tests: a constant, or the register's last writer before the
loop head (an entry argument when there is none). That is the classification
behind the 3nwt-c site table: a count from an argument or a field can be
clamped inside the poll; a constant count is a different (immediate) edit.

Reads an objdump listing, cuts it into functions at call targets and at
`push %rbp` entries that follow a terminator (ret, unconditional jmp, ud2),
and follows DIRECT calls and direct tail jumps out of each function. It
reports, for every reached function:

  - the counted delay loops: a backward branch whose span holds a call to a
    delay stub (DELAY_STUBS), with the register reads
    (direct call to 0xc064735, or memory-indirect `callq *N(%reg)`) and the
    register writes (the write wrappers listed in WRITE_CALLS, or an indirect
    call through the write slot 0x120) inside that span;
  - the INDIRECT calls it cannot resolve (listed, never followed);
  - the direct callers, and for each caller whether the caller READS eax after
    the call (before any write to eax, following a straight-line run of at
    most 12 instructions, and through a ret as a pass-through).

Nothing here decides a patch. It writes the report that the patch table in
src/common/rb_nowait.h is checked against. Function names are NOT taken from
the listing: objdump's <sym+off> annotations are the nearest exported symbol
and carry offsets of hundreds of kilobytes (rule 26), so they are dropped.
"""
import re
import sys
from collections import defaultdict

# Delay stubs, 25G342. 0xbfc1e99 is usdelay(us): us >= 1000 goes to the IOSleep
# stub 0x1002a, the remainder to the IODelay stub 0x10000 (build/re/
# 3ext-o-dal-powerup.md, section 1.4). 0xbfc1e8f is the IOSleep wrapper.
DELAY_STUBS = {0xbfc1e8f, 0xbfc1e99, 0x10000, 0x1002a}
READ_CALL = 0xc064735                          # direct register read wrapper
# Direct write wrappers: 0xc064ef8 (register write), 0xc0643b2 (variadic
# read-modify-write setter). The other ten are functions that CONTAIN a write,
# as listed by the 3nwt walk in rb_nowait.h; a call to one counts as a write
# call here, which is a proxy, not a proof.
WRITE_CALLS = {
    0xc064ef8, 0xc0643b2, 0xc031968, 0xc03d388, 0xc05dc61, 0xc065b0c,
    0xc066ad2, 0xc083fd2, 0xc08ae47, 0xc0d9040,
}
TERMINATORS = ("retq", "ret", "jmp", "ud2")

LINE = re.compile(r"^\s*([0-9a-f]+):\s*(.*)$")
HEX = re.compile(r"0x([0-9a-f]+)")


def parse(path):
    insns = {}          # addr -> (mnem, ops)
    order = []
    with open(path, "r", errors="replace") as fh:
        for raw in fh:
            m = LINE.match(raw.rstrip("\n"))
            if not m:
                continue
            addr = int(m.group(1), 16)
            body = m.group(2).strip()
            if not body:
                continue
            parts = body.split(None, 1)
            mnem = parts[0]
            ops = parts[1] if len(parts) > 1 else ""
            ops = ops.split("<", 1)[0].split("##", 1)[0].strip()
            insns[addr] = (mnem, ops)
            order.append(addr)
    order.sort()
    return insns, order


def target_of(mnem, ops):
    """Direct branch target, or None. Indirect (`*...`) is not a target."""
    if not (mnem.startswith("call") or mnem.startswith("j")):
        return None
    if ops.startswith("*"):
        return None
    m = HEX.search(ops)
    return int(m.group(1), 16) if m else None


def is_indirect(mnem, ops):
    return (mnem.startswith("call") or mnem.startswith("jmp")) and ops.startswith("*")


def build_functions(insns, order):
    idx = {a: i for i, a in enumerate(order)}
    starts = set()
    for a in order:
        mnem, ops = insns[a]
        t = target_of(mnem, ops)
        if t is not None and mnem.startswith("call") and t in insns:
            starts.add(t)
    for i, a in enumerate(order):
        mnem, ops = insns[a]
        if mnem == "pushq" and ops == "%rbp" and i > 0:
            pm = insns[order[i - 1]][0]
            if pm.startswith(TERMINATORS) or pm in ("nop", "nopl", "nopw", "int3", "ud2"):
                starts.add(a)
    if order:
        starts.add(order[0])
    starts = sorted(starts)
    # region of each start: [start, next start)
    region = {}
    for k, s in enumerate(starts):
        end = starts[k + 1] if k + 1 < len(starts) else order[-1] + 1
        region[s] = (s, end)
    return starts, region


def func_of(addr, starts):
    """The start whose region holds addr (binary search)."""
    lo, hi = 0, len(starts) - 1
    best = None
    while lo <= hi:
        mid = (lo + hi) // 2
        if starts[mid] <= addr:
            best = starts[mid]
            lo = mid + 1
        else:
            hi = mid - 1
    return best


def insns_in(lo, hi, order):
    import bisect
    i = bisect.bisect_left(order, lo)
    j = bisect.bisect_left(order, hi)
    return order[i:j]


def reachable(root, insns, order, starts, region):
    seen = {root}
    todo = [root]
    edges = defaultdict(set)
    indirect = defaultdict(list)
    while todo:
        f = todo.pop()
        if f not in region:
            continue
        lo, hi = region[f]
        for a in insns_in(lo, hi, order):
            mnem, ops = insns[a]
            if is_indirect(mnem, ops):
                indirect[f].append(a)
            t = target_of(mnem, ops)
            if t is None or t not in insns:
                continue
            if mnem.startswith("call"):
                edges[f].add(t)
            elif mnem.startswith("j") and not (lo <= t < hi):
                edges[f].add(t)          # direct tail jump out of the region
            else:
                continue
            tf = func_of(t, starts)
            if tf is not None and tf == t and t not in seen:
                seen.add(t)
                todo.append(t)
    return seen, edges, indirect


def loops_in(f, region, insns, order):
    """Backward branches within f whose span holds a delay call."""
    lo, hi = region[f]
    body = insns_in(lo, hi, order)
    out = []
    for a in body:
        mnem, ops = insns[a]
        if not mnem.startswith("j"):
            continue
        t = target_of(mnem, ops)
        if t is None or not (lo <= t <= a):
            continue
        span = [b for b in body if t <= b <= a]
        delays = []
        reads_direct = 0
        reads_ind = 0
        writes = []
        for b in span:
            bm, bo = insns[b]
            tb = target_of(bm, bo)
            if bm.startswith("call") and tb in DELAY_STUBS:
                delays.append(b)
            if bm.startswith("call") and tb == READ_CALL:
                reads_direct += 1
            if is_indirect(bm, bo) and bm.startswith("call"):
                reads_ind += 1
            if bm.startswith("call") and tb in WRITE_CALLS:
                writes.append(b)
        if delays:
            out.append({
                "back": a, "head": t, "mnem": mnem,
                "delays": delays, "read_direct": reads_direct,
                "read_ind": reads_ind, "writes": writes,
            })
    return out


def transitive_delay(seen, edges, insns, order, region, starts):
    """Functions in `seen` that reach a delay stub through DIRECT calls only.
    Indirect calls are not followed, so a delay reached only through a
    function pointer is NOT in this set (and is listed as unresolved)."""
    delays = set()
    for f in seen:
        lo, hi = region[f]
        for a in insns_in(lo, hi, order):
            mnem, ops = insns[a]
            if mnem.startswith("call") and target_of(mnem, ops) in DELAY_STUBS:
                delays.add(f)
                break
    changed = True
    while changed:
        changed = False
        for f in seen:
            if f in delays:
                continue
            if any(t in delays for t in edges.get(f, ())):
                delays.add(f)
                changed = True
    return delays


def eax_read_after(a, insns, order):
    """True when the next straight-line run reads eax/rax/al/ax before writing it."""
    i = order.index(a)
    names = ("%eax", "%rax", "%al", "%ax")
    for b in order[i + 1:i + 13]:
        mnem, ops = insns[b]
        if mnem.startswith(("ret", "retq")):
            return "PASS"          # return value passes to our caller
        if mnem.startswith("j") and not mnem.startswith("jmp"):
            return "UNKNOWN"       # branch: value flows to both sides, not followed
        if mnem.startswith("jmp"):
            return "UNKNOWN"
        if mnem.startswith("call"):
            return "CLOBBER"       # caller-saved eax is dead after this call
        if any(n in ops for n in names):
            # a pure write to eax (mov/xor with eax as destination) is not a read
            dst = ops.split(",")[-1].strip() if "," in ops else ""
            if mnem.startswith(("mov", "xor", "lea")) and dst in names and \
               (mnem.startswith("mov") or mnem.startswith("xor") or mnem.startswith("lea")) and \
               not ops.split(",")[0].strip() in names:
                return "WRITE"
            if mnem.startswith(("xor",)) and ops.split(",")[0].strip() == ops.split(",")[-1].strip() \
               and dst in names:
                return "WRITE"
            return "READ"
    return "NONE"


FAMILY = {}
for _fam, _names in {
    "a": ["%eax", "%rax", "%al", "%ax"], "b": ["%ebx", "%rbx", "%bl"],
    "c": ["%ecx", "%rcx", "%cl"], "d": ["%edx", "%rdx", "%dl"],
    "si": ["%esi", "%rsi", "%sil"], "di": ["%edi", "%rdi", "%dil"],
    "r8": ["%r8d", "%r8", "%r8b"], "r9": ["%r9d", "%r9", "%r9b"],
    "r12": ["%r12d", "%r12", "%r12b"], "r13": ["%r13d", "%r13", "%r13b"],
    "r14": ["%r14d", "%r14", "%r14b"], "r15": ["%r15d", "%r15", "%r15b"],
}.items():
    for _n in _names:
        FAMILY[_n] = _fam
ARG_FAMILIES = {"di", "si", "d", "c", "r8", "r9"}
WRITERS = ("mov", "xor", "lea", "add", "sub", "dec", "inc", "and", "or", "shl",
           "shr", "sar", "imul", "neg")


def bound_of(insns, order, f, L, region):
    """The register or constant that the loop's compare tests, and its last writer."""
    lo, _hi = region[f]
    i = order.index(L["back"])
    ctl = None
    prev = insns[order[i - 1]][0]
    if not prev.startswith(("dec", "inc")):      # a decl right before jne is the counter
        for b in order[max(0, i - 4):i]:
            m, o = insns[b]
            if m.startswith(("cmp", "test")):
                ctl = (m, o)
    if ctl is None:
        # decl/incl-counted loop: the counter is its own bound, its INITIAL
        # writer is the count (0xc0d62d5, 0xc0e6f33 in 3nwt-c)
        for b in order[max(0, i - 4):i]:
            m, o = insns[b]
            if m.startswith(("dec", "inc")):
                ctl = ("cmp", o)
        if ctl is None:
            return "no compare or counter before the back branch"
        ops = [x.strip() for x in ctl[1].split(",")]
        bound = ops[-1]
        if bound.startswith("%") is False:
            return "counter %s" % ctl[1]
        fam = FAMILY.get(bound)
        if fam is None:
            return "counter %s" % bound
        return "counter %s, initial value: %s" % (bound, _writer(insns, order, lo, L, fam))
    ops = [x.strip() for x in ctl[1].split(",")]
    if not ctl[0].startswith("cmp") or len(ops) != 2:
        return "counter only (%s %s)" % ctl
    bound = ops[0]                      # AT&T cmp src, dst: src is the bound
    if bound.startswith("$"):
        return "CONST %s" % bound
    if "(" in bound or bound.startswith("0x"):
        return "MEM %s" % bound
    fam = FAMILY.get(bound)
    if fam is None:
        return "? %s" % bound
    return "%s: %s" % (bound, _writer(insns, order, lo, L, fam))


def _writer(insns, order, lo, L, fam):
    """The last write to register family fam before the loop head, or the
    entry value when none (the argument families are named)."""
    writer = None
    for b in order:
        if b >= L["head"] or b < lo:
            continue
        m, o = insns[b]
        if not m.startswith(WRITERS):
            continue
        dst = o.split(",")[-1].strip() if "," in o else o.strip()
        if FAMILY.get(dst) == fam:
            writer = (b, m, o)
    if writer is None:
        return "entry value (%s)" % ("argument" if fam in ARG_FAMILIES else "not an argument")
    return "set at 0x%x %s %s" % (writer[0], writer[1], writer[2])


def loops_all(insns, order, starts, region):
    n = 0
    for f in starts:
        for L in loops_in(f, region, insns, order):
            n += 1
            lo, hi = region[f]
            span = [b for b in order if L["head"] <= b <= L["back"]]
            reads = []
            for b in span:
                m, o = insns[b]
                if m.startswith("call"):
                    t = target_of(m, o)
                    if t in DELAY_STUBS:
                        continue
                    if t == READ_CALL:
                        reads.append("direct")
                    elif t is None and o.startswith("*"):
                        reads.append("ind " + o)
            print("0x%x size %4d loop back 0x%x head 0x%x (%s) delays %d reads [%s] writes %d" % (
                f, hi - lo, L["back"], L["head"], L["mnem"], len(L["delays"]),
                ", ".join(reads), len(L["writes"])))
            print("        bound: " + bound_of(insns, order, f, L, region))
    print("delay loops: %d" % n)
    return 0


def main():
    if len(sys.argv) >= 3 and sys.argv[1] == "--loops":
        insns, order = parse(sys.argv[2])
        starts, region = build_functions(insns, order)
        return loops_all(insns, order, starts, region)
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    path = sys.argv[1]
    roots = [int(x, 16) for x in sys.argv[2:]]
    insns, order = parse(path)
    starts, region = build_functions(insns, order)
    print("instructions %d  functions %d" % (len(order), len(starts)))
    for root in roots:
        if root not in region:
            print("root 0x%x is not a function start" % root)
            continue
        seen, edges, indirect = reachable(root, insns, order, starts, region)
        print("\n== root 0x%x: %d functions reached by direct calls/tail jumps" % (root, len(seen)))
        n_ind = sum(len(v) for k, v in indirect.items() if k in seen)
        print("   indirect call sites in reached functions: %d (listed below, not followed)" % n_ind)
        tdel = transitive_delay(seen, edges, insns, order, region, starts)
        print("   functions that reach a delay by direct calls: %d" % len(tdel))
        cands = []
        for f in sorted(seen):
            lp = loops_in(f, region, insns, order)
            if lp:
                cands.append((f, lp))
        print("   functions with a delay loop: %d" % len(cands))
        for f, lp in cands:
            lo, hi = region[f]
            for L in lp:
                print("   0x%x size %4d loop back 0x%x head 0x%x (%s) delays %d reads direct %d "
                      "ind %d writes %d" % (f, hi - lo, L["back"], L["head"], L["mnem"],
                                           len(L["delays"]), L["read_direct"], L["read_ind"],
                                           len(L["writes"])))
            callers = [a for a in order if target_of(*insns[a]) == f and insns[a][0].startswith(("call", "j"))]
            for c in callers:
                print("        caller 0x%x in 0x%x: %s" % (c, func_of(c, starts), eax_read_after(c, insns, order)))
        print("   indirect sites (reached):")
        for f in sorted(seen):
            for a in indirect.get(f, []):
                print("        in 0x%x: %s %s" % (f, insns[a][0], insns[a][1]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
