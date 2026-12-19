#!/usr/bin/env python3
"""Write the captured AppleGPUWrangler replies (RBWrangler blob) to raw files for
tools/re/presentment_replay.c (3bnd-cm).

    python3 tools/re/wrangler_reply_extract.py logs/ioreg-3bnd-cl.txt replyA.bin replyB.bin

Refuses a blob whose Apple rc is non-zero, that was cut, or whose copy is not
complete: a replay of a partial reply proves nothing. Reads only.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import aux_decode  # noqa: E402
import wrangler_decode  # noqa: E402


def main(argv):
    if len(argv) != 4:
        sys.stderr.write(__doc__)
        return 2
    src, out_a, out_b = argv[1:]
    text = open(src, errors="replace").read()
    w = aux_decode.blob(text, "RBWrangler")
    if w is None:
        sys.stderr.write("no RBWrangler blob in %s\n" % src)
        return 1
    res = wrangler_decode.payload_bytes(w)
    if res is None:
        sys.stderr.write("blob is not a v%d recorder blob\n" % wrangler_decode.VER)
        return 1
    _hdr, slots, a, b = res
    sa, sb = slots[0], slots[1]
    if sa["rc"] or sb["rc"] or sa["cut"] or sb["cut"]:
        sys.stderr.write("refused: rc A %#x B %#x, cut A %d B %d\n" % (sa["rc"], sb["rc"], sa["cut"], sb["cut"]))
        return 1
    if sa["copied"] != sa["len"] or sb["copied"] != sb["len"]:
        sys.stderr.write("refused: copy incomplete\n")
        return 1
    with open(out_a, "wb") as f:
        f.write(a[: sa["copied"]])
    with open(out_b, "wb") as f:
        f.write(b[: sb["copied"]])
    print("wrote %d and %d bytes" % (sa["copied"], sb["copied"]))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
