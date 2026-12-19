# fields.py - 3bnd-bp: compare DCN 3.0.2 and 3.1.2 register field layouts.
# Run from the repo root: python3 -I tools/re/fields.py [--all]
#
# 1. Checks the allow-list names: each entry's comment name, resolved in the
#    3.1.2 offset header, must give seg[BASE_IDX] + offset == entry.
# 2. For every register named in the pipe and DIG2 allow lists, compares the
#    fields in the 3.0.2 and 3.1.2 sh_mask headers: moved (__SHIFT or _MASK
#    differ), gone (3.0.2 only) and new (3.1.2 only). Checks __SHIFT is the
#    lowest set bit of _MASK in both headers.
# --all also prints registers without differences.
import re, sys

TP = 'third_party/linux-ref/'
SEG = {0: 0x12, 1: 0xc0, 2: 0x34c0, 3: 0x9000, 4: 0x2403c00}


def offsets(path):
    d, bi = {}, {}
    for l in open(path):
        m = re.match(r'#define\s+reg(\w+?)\s+(0x[0-9a-fA-F]+)\s*$', l)
        if m:
            d[m.group(1)] = int(m.group(2), 16)
        m = re.match(r'#define\s+reg(\w+?)_BASE_IDX\s+(\d+)', l)
        if m:
            bi[m.group(1)] = int(m.group(2))
    return d, bi


def masks(path):
    d = {}
    for l in open(path):
        m = re.match(r'#define\s+(\w+?)__(\w+?)(__SHIFT|_MASK)\s+(0x[0-9a-fA-F]+)L?', l)
        if m:
            d.setdefault(m.group(1), {}).setdefault(m.group(2), {})[m.group(3)] = int(m.group(4), 16)
    return d


def allow(path):
    out = []
    for l in open(path):
        m = re.match(r'\s*0x([0-9a-f]+)u, /\* (\S+) \(BASE_IDX (\d)\) \*/', l)
        if m:
            out.append((int(m.group(1), 16), m.group(2), int(m.group(3))))
    return out


def lsb(m):
    return (m & -m).bit_length() - 1


def main():
    show_all = '--all' in sys.argv
    off31, _ = offsets(TP + 'dcn_3_1_2_offset.h')
    ma = masks(TP + 'dcn_3_0_2_sh_mask.h')
    mb = masks(TP + 'dcn_3_1_2_sh_mask.h')
    entries = allow('src/common/rb_pipe_allow.h') + allow('src/common/rb_dig2_allow.h')

    bad = 0
    names = set()
    for dw, name, bidx in entries:
        names.add(name)
        if name not in off31 or SEG.get(bidx, -1) + off31[name] != dw:
            bad += 1
            print('NAME-MISMATCH', name, hex(dw), bidx)
    print('allow entries %d, unique names %d, name/dword mismatches %d' % (len(entries), len(names), bad))

    for tag, m in (('3.0.2', ma), ('3.1.2', mb)):
        for r, fs in m.items():
            for f, v in fs.items():
                if '_MASK' in v and '__SHIFT' in v and v['__SHIFT'] != lsb(v['_MASK']):
                    print('SHIFT!=MASK', tag, r, f, hex(v['__SHIFT']), hex(v['_MASK']))

    nreg = moved_regs = gone_n = new_n = moved_n = 0
    for name in sorted(names):
        if name not in ma or name not in mb:
            if name not in ma and name not in mb:
                continue
            print('NO-FIELDS', name, 'in 3.0.2' if name in ma else 'in 3.1.2')
            continue
        nreg += 1
        a, b = ma[name], mb[name]
        mv, gn, nw = [], [], []
        for f in sorted(set(a) | set(b)):
            if f in a and f in b:
                if a[f].get('_MASK') != b[f].get('_MASK') or a[f].get('__SHIFT') != b[f].get('__SHIFT'):
                    mv.append((f, a[f].get('_MASK'), a[f].get('__SHIFT'), b[f].get('_MASK'), b[f].get('__SHIFT')))
            elif f in a:
                gn.append((f, a[f].get('_MASK'), a[f].get('__SHIFT')))
            else:
                nw.append((f, b[f].get('_MASK'), b[f].get('__SHIFT')))
        moved_n += len(mv)
        gone_n += len(gn)
        new_n += len(nw)
        if mv or gn or nw:
            moved_regs += 1
        if show_all or mv or gn or nw:
            print(name)
            for f, m1, s1, m2, s2 in mv:
                print('  MOVED %s 3.0.2 mask %s sh %s -> 3.1.2 mask %s sh %s' % (f, hex(m1), hex(s1), hex(m2), hex(s2)))
            for f, m1, s1 in gn:
                print('  GONE  %s 3.0.2 mask %s sh %s' % (f, hex(m1), hex(s1)))
            for f, m2, s2 in nw:
                print('  NEW   %s 3.1.2 mask %s sh %s' % (f, hex(m2), hex(s2)))
    print('registers compared %d, with differences %d, moved fields %d, gone %d, new %d'
          % (nreg, moved_regs, moved_n, gone_n, new_n))


main()
