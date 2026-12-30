#!/usr/bin/env python3
"""vcn-p1: generate the embedded VCN 3.1 PSP image for the plugin.

Reads third_party/amd-fw/yellow_carp_vcn.bin (linux-firmware, fixed commit),
slices common_firmware_header's payload, checks the PSP image markers and
writes a small C source under build/.  A missing or unusable input is NOT a
build error: an empty stub is generated and the plugin refuses the injection
with its own code at run time.

This is a build-time helper; the parser the hosttest exercises lives in
src/common/rb_vcn_fw.h and applies the same checks.
"""
import os
import struct
import sys

HDR_LEN = 0x20
UCODE_SIZE_OFF = 0x14
UCODE_OFF_OFF = 0x18
PS1_OFF = 0x10
AMD_OFF = 0xA0
IMG_MIN = AMD_OFF + 4


def write_stub(path):
    with open(path, "w") as f:
        f.write("/* generated: no yellow_carp_vcn.bin at build time */\n")
        f.write("const unsigned char rb_vcn_fw_image[1] = { 0 };\n")
        f.write("const unsigned int rb_vcn_fw_image_len = 0;\n")


def write_image(path, img):
    with open(path, "w") as f:
        f.write("/* generated from third_party/amd-fw/yellow_carp_vcn.bin */\n")
        f.write("__attribute__((aligned(4096)))\n")
        f.write("const unsigned char rb_vcn_fw_image[] = {\n")
        for i in range(0, len(img), 16):
            chunk = img[i:i + 16]
            f.write("  " + ",".join("0x%02x" % b for b in chunk) + ",\n")
        f.write("};\n")
        f.write("const unsigned int rb_vcn_fw_image_len = %du;\n" % len(img))


def main():
    src = sys.argv[1]
    dst = sys.argv[2]
    nofw = "--nofw" in sys.argv[3:]
    os.makedirs(os.path.dirname(dst), exist_ok=True)

    if nofw or not os.path.isfile(src):
        print("  GEN  vcn fw: absent (%s) - empty stub" % src)
        write_stub(dst)
        return 0

    with open(src, "rb") as f:
        data = f.read()

    if len(data) < HDR_LEN:
        print("  GEN  vcn fw: %s too short - empty stub" % src)
        write_stub(dst)
        return 0

    hdr_len, = struct.unpack_from("<I", data, 0x04)
    size, = struct.unpack_from("<I", data, UCODE_SIZE_OFF)
    off, = struct.unpack_from("<I", data, UCODE_OFF_OFF)

    if hdr_len < HDR_LEN or hdr_len > len(data) or size == 0 or off < hdr_len \
            or off > 0xFFFFFFFF - size or off + size > len(data):
        print("  GEN  vcn fw: %s header out of range - empty stub" % src)
        write_stub(dst)
        return 0

    img = data[off:off + size]
    if len(img) < IMG_MIN or img[PS1_OFF:PS1_OFF + 4] != b"$PS1" \
            or img[AMD_OFF:AMD_OFF + 4] != b"AMD@":
        print("  GEN  vcn fw: %s PSP image markers missing - empty stub" % src)
        write_stub(dst)
        return 0

    write_image(dst, img)
    print("  GEN  vcn fw: %s off 0x%x size 0x%x (%d bytes)" % (src, off, size, len(img)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
