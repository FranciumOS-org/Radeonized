#!/usr/bin/env python3
"""tools/re/desk_chain.py - follow a live 1280x720 l10r IOSurface resource to its VRAM address (journal 3bnd-dp).

    python3 -I tools/re/desk_chain.py 0xffffff9043b3f500 0xffffff9043b3fb00 [--png DIR]

Inputs are IOAccelResource2 pointers from RBSurfRes (`surfres_decode.py ioreg.txt`, the `res` field of a
MATCH entry). Read-only: dtrace tracemem (sudo -n, no -w) for the heap objects, build/out/rbvram for VRAM,
build/out/rbpoke r for HUBP1 (the scanout address). Chain (25G342, offsets are per OS):
  res +0x70 -> p1 (alloc size at p1 +0x40 must equal width*height*4)
  p1 +0x118 -> p2 ; p2 +0x20 = segment address 0xf4_xxxxxxxx (+0x28 = 0xfff)
Offsets were found by kpeek and checked against HUBP1 and against the desktop pixels (journal 3bnd-dp).
--png DIR also reads the 0x384000-byte frame at each address and writes DIR/buf_<addr>.png (1280x720 ARGB2101010).
"""
import os, re, struct, subprocess, sys, tempfile, zlib

W, H = 1280, 720
FRAME = W * H * 4
HERE = os.path.dirname(os.path.abspath(__file__))
RBVRAM = os.path.join(HERE, '..', '..', 'build', 'out', 'rbvram')
RBPOKE = os.path.join(HERE, '..', '..', 'build', 'out', 'rbpoke')


def dump(addr, n):
    d = 'BEGIN{tracemem((void*)0x%xULL, %d);}\nBEGIN{exit(0);}\n' % (addr, n)
    out = subprocess.run(['sudo', '-n', '/usr/sbin/dtrace', '-q', '-x', 'bufsize=16m', '-s', '/dev/stdin'],
                         input=d, capture_output=True, text=True).stdout
    b = bytearray()
    for line in out.splitlines():
        m = re.match(r'\s*([0-9a-f]+): ((?:[0-9a-f]{2} ){1,16})', line, re.I)
        if m:
            b += bytes.fromhex(m.group(2).replace(' ', ''))
    return bytes(b[:n])


def q(b, off):
    return struct.unpack_from('<Q', b, off)[0]


def chain(res):
    p1 = q(dump(res, 0x200), 0x70)
    c = dump(p1, 0x200)
    size, p2 = q(c, 0x40), q(c, 0x118)
    d = dump(p2, 0x100)
    return dict(p1=p1, size=size, p2=p2, seg=q(d, 0x20), mask=q(d, 0x28))


def vram(base):
    """Frame bytes at VRAM offset base (low dword of the MC address, carve-out high 0xf4)."""
    buf = bytearray()
    with tempfile.TemporaryDirectory() as d:
        f = os.path.join(d, 'c.bin')
        for i in range(0, FRAME, 0x10000):
            r = subprocess.run(['sudo', '-n', RBVRAM, hex(base + i), hex(min(0x10000, FRAME - i)), f],
                               capture_output=True)
            if r.returncode:
                raise SystemExit('rbvram failed at %x' % (base + i))
            buf += open(f, 'rb').read()
    return bytes(buf)


def png(frame, path):
    raw = bytearray()
    for y in range(H):
        raw.append(0)
        for x in range(W):
            v = struct.unpack_from('<I', frame, (y * W + x) * 4)[0]
            raw += bytes(((v >> 22) & 255, (v >> 12) & 255, (v >> 2) & 255))

    def chunk(t, d):
        return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    data = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', W, H, 8, 2, 0, 0, 0))
    data += chunk(b'IDAT', zlib.compress(bytes(raw), 6)) + chunk(b'IEND', b'')
    open(path, 'wb').write(data)


def main(argv):
    png_dir = None
    if '--png' in argv:
        i = argv.index('--png')
        png_dir = argv[i + 1]
        del argv[i:i + 2]
    hubp1 = subprocess.run(['sudo', '-n', RBPOKE, 'r', '0x3ba6', '0x3ba7'], capture_output=True, text=True).stdout
    lo = re.findall(r'value (0x[0-9a-f]+)', hubp1)
    print('HUBP1 scanout: lo=%s hi=%s' % (lo[0] if lo else '?', lo[1] if len(lo) > 1 else '?'))
    for arg in argv:
        res = int(arg, 16)
        c = chain(res)
        ok = c['size'] == FRAME and c['mask'] == 0xfff
        print('res %x: p1 %x size %x p2 %x seg 0x%x mask 0x%x %s' % (
            res, c['p1'], c['size'], c['p2'], c['seg'], c['mask'], 'OK' if ok else 'CHAIN MISMATCH'))
        if png_dir and ok:
            base = c['seg'] & 0xffffffff
            fr = vram(base)
            os.makedirs(png_dir, exist_ok=True)
            png(fr, os.path.join(png_dir, 'buf_%x.png' % base))
            print('  wrote buf_%x.png' % base)


if __name__ == '__main__':
    main(sys.argv[1:])
