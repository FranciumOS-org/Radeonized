#!/usr/bin/env python3
"""Read-only walk of kernel heap objects with DTrace (needs sudo -n).
usage: kpeek.py TARGET[,TARGET...] ROOT... ; TARGET = dword to find (hex)."""
import re, struct, subprocess, sys

SIZE = 0x400
HEAP = (0xffffff8b, 0xffffff90, 0xffffff99)   # only heaps already seen; never device maps

def read(addrs):
    d = ''.join('BEGIN{printf("@%%llx\\n", 0x%xULL); tracemem((void*)0x%xULL, %d);}\n' % (x, x, SIZE)
                for x in addrs) + 'BEGIN{exit(0);}\n'
    out = subprocess.run(['sudo', '-n', '/usr/sbin/dtrace', '-q', '-x', 'bufsize=16m', '-s', '/dev/stdin'],
                         input=d, capture_output=True, text=True).stdout
    mem, cur = {}, None
    for line in out.splitlines():
        if line.startswith('@'):
            cur = int(line[1:], 16); mem[cur] = bytearray()
        else:
            m = re.match(r'\s*([0-9a-f]+): ((?:[0-9a-f]{2} ){1,16})', line, re.I)
            if m and cur is not None:
                mem[cur] += bytes.fromhex(m.group(2).replace(' ', ''))
    return mem

targets = [int(x, 16) for x in sys.argv[1].split(',')]
forms = {}
for t in targets:
    forms[t] = 'lo %x' % t
    forms[t >> 12] = 'page %x' % t
    forms[t >> 8] = 'addr>>8 %x' % t
path = {int(a, 16): a for a in sys.argv[2:]}
todo, seen, hits, total = list(path), set(), [], 0
for depth in range(4):
    todo = [a for a in todo if a not in seen][:400]
    seen.update(todo)
    nxt = []
    for i in range(0, len(todo), 40):
        for a, b in read(todo[i:i + 40]).items():
            total += 1
            b = bytes(b[:SIZE])
            for off in range(0, len(b) - 3, 4):
                v = struct.unpack_from('<I', b, off)[0]
                if v in forms:
                    hits.append('%s +0x%x = %x (%s)' % (path[a], off, v, forms[v]))
                elif any(v & 0xfffffff == t & 0xfffffff for t in targets):
                    hits.append('%s +0x%x = %x (low 28 bits)' % (path[a], off, v))
            for off in range(0, len(b) - 7, 8):
                p = struct.unpack_from('<Q', b, off)[0]
                if p >> 32 in HEAP and not p & 7 and p not in path:
                    path[p] = '%s>+%x' % (path[a], off)
                    nxt.append(p)
    print('depth %d: %d objects read' % (depth, total))
    if hits:
        break
    todo = nxt
print('\n'.join(hits[:40]) or 'no hit')
