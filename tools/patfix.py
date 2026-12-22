#!/usr/bin/env python3
"""3bnd-gk: make macOS's write-combined memory type work on this AMD CPU.

XNU puts write-combining in PAT entry 6. The Algrey/Zormeister "Fix PAT" CPU
patch writes a table with UC- there, so every write-combined mapping is
uncached (tools/wcspeed.m: 220 MB/s against 64000). This changes that one byte
of the patch's replacement: PA6 = 07 (UC-) becomes 01 (WC).

    patfix.py config.plist status|on|off

Run through `sudo tools/efi.sh patwc ...`, which backs the config up first.
"""
import os
import plistlib
import sys

STOCK = bytes.fromhex("89c0b806010700ba060107000f309090")
FIXED = bytes.fromhex("89c0b806010700ba060101000f309090")


def main():
    path, op = sys.argv[1], sys.argv[2]
    with open(path, "rb") as f:
        cfg = plistlib.load(f)
    hits = [p for p in cfg["Kernel"]["Patch"]
            if "_mtrr_update_action" in p.get("Comment", "") and p.get("Replace") in (STOCK, FIXED)
            and p.get("MinKernel", "").startswith("24.")]
    if len(hits) != 1 or not hits[0].get("Enabled"):
        sys.exit("patfix: expected exactly one enabled Algrey/Zormeister PAT patch, "
                 "found %d; nothing changed" % len(hits))
    patch = hits[0]
    have = "on" if patch["Replace"] == FIXED else "off"
    if op == "status":
        print("write-combine fix: %s (%s)" % (have, patch.get("Comment")))
        return
    if op not in ("on", "off"):
        sys.exit("usage: patfix.py config.plist status|on|off")
    if have == op:
        print("write-combine fix already %s" % op)
        return
    patch["Replace"] = FIXED if op == "on" else STOCK
    tmp = path + ".tmp"
    with open(tmp, "wb") as f:
        plistlib.dump(cfg, f, fmt=plistlib.FMT_XML, sort_keys=False)
        f.flush()
        os.fsync(f.fileno())
    with open(tmp, "rb") as f:
        if plistlib.load(f) != cfg:
            sys.exit("patfix: read-back differs; config.plist left alone")
    os.replace(tmp, path)
    print("write-combine fix now %s; takes effect at the next boot" % op)


if __name__ == "__main__":
    main()
