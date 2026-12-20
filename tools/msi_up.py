#!/usr/bin/env python3
"""tools/msi_up.py - put the USB-C monitor's own desktop on pipe 1 (journal 3bnd-de).

    sudo -v && python3 -I tools/msi_up.py        # repo root, live armed boot

1 shows build/out/msipattern on the monitor, 2 reads 64 KB every 2 MB of VRAM: any pattern pixel gives the surface
base, 3 runs tools/pipe1_up.sh without its mirror step,
4 points HUBP1 at it (10-bit, linear, pitch 1280).
"""
import collections, os, struct, subprocess, sys, tempfile, time

W, H, PITCH = 1280, 720, 1280 * 4
CHUNK, STEP, LO, HI = 0x10000, 0x200000, 0x1000000, 0x20000000


def bases(buf, off):
    """Surface bases voted for by the 10-bit pattern pixels in buf (read at off)."""
    votes = collections.Counter()
    for i, v in enumerate(struct.unpack('<%dI' % (len(buf) // 4), buf)):
        if v >> 30 != 3:
            continue
        r, g, b = v >> 22 & 255, v >> 12 & 255, v >> 2 & 255
        x, y = r | (b & 15) << 8, g | (b >> 4) << 8
        if x < W and y < H:
            votes[off + i * 4 - (y * PITCH + x * 4)] += 1
    return votes


def main():
    if subprocess.run(['sudo', '-n', 'true']).returncode:
        sys.exit('run "sudo -v" first')
    env = {k: v for k, v in os.environ.items() if not k.startswith('DYLD_')}
    pat = subprocess.Popen(['build/out/msipattern'], env=env, stdout=subprocess.DEVNULL)
    votes = collections.Counter()
    try:
        time.sleep(2)
        with tempfile.TemporaryDirectory() as d:
            f = os.path.join(d, 'c.bin')
            for off in range(LO, HI, STEP):
                r = subprocess.run(['sudo', '-n', 'build/out/rbvram', hex(off), hex(CHUNK), f],
                                   capture_output=True)
                if r.returncode:
                    continue
                with open(f, 'rb') as fh:
                    votes += bases(fh.read(), off)
    finally:
        pat.kill()
    # A real surface is page aligned and collects thousands of agreeing pixels.
    found = sorted(b for b, n in votes.items() if n >= 4000 and b % 0x1000 == 0)
    if not found:
        sys.exit('no surface found (is the monitor listed in Displays?)')
    print('surfaces:', ' '.join(hex(b) for b in found))
    # Bring the pipe up only now, without the mirror step, so nothing wrong is shown.
    subprocess.run(['sh', 'tools/pipe1_up.sh'], env=dict(env, RB_NOMIRROR='1'),
                   stdout=subprocess.DEVNULL, check=True)
    # macOS draws into one of two buffers; the other can keep the test pattern.
    # Read each again now the pattern is gone and take the one with least of it.
    time.sleep(1)
    with tempfile.TemporaryDirectory() as d:
        f = os.path.join(d, 'c.bin')

        def score(b):
            # A live desktop is opaque (A = 3 in ARGB2101010) and no longer holds
            # the pattern; a freed, reused buffer is mostly not opaque.
            off = (b + CHUNK - 1) // CHUNK * CHUNK
            r = subprocess.run(['sudo', '-n', 'build/out/rbvram', hex(off), hex(CHUNK), f],
                               capture_output=True)
            if r.returncode:
                return -CHUNK
            with open(f, 'rb') as fh:
                data = fh.read()
            opaque = sum(1 for i in range(3, len(data), 4) if data[i] >= 0xc0)
            return opaque - bases(data, off)[b]
        a = max(found, key=score)
    subprocess.run(['sudo', '-n', 'build/out/rbpoke', 'w', '0x42fa', '0xa', '0x3b81', '0xa',
                    '0x3ba3', '0x4ff', '0x3ba7', '0xf4', '0x3ba6', hex(a)], check=True)
    print('monitor now reads', hex(a))


if __name__ == '__main__':
    main()
