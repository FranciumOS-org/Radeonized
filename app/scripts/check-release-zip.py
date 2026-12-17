#!/usr/bin/env python3
# Checks a Radeonized release zip before make-app.sh embeds it. Run by make-app.sh as
#
#   python3 -I scripts/check-release-zip.py <Radeonized-X.Y.Z.zip>
#
# On success it prints three lines to stdout: the tag (v<version>), the zip's file
# name, and its SHA-256. On any refusal it prints one REFUSING line to stderr and
# exits 1. Nothing is written.
#
# The checks, in order:
#   1. the name is Radeonized-<version>.zip (the tag is v<version>);
#   2. a .sha256 sidecar sits beside the zip, and the zip hashes to it;
#   3. the archive is intact (every entry's CRC);
#   4. RembrandtGPU.kext and RBAMDFramebuffer.kext are both inside it;
#   5. no video BIOS is in it: no ATY,bin_image key and no plist data blob of
#      4 KB or more, no ATOMBIOS signature in either kext, no .rom or vfct.aml.
#
# Why check 5 exists: a build/ plugin contains this board's own VBIOS, which
# LICENSE.amdgpu does not cover (CLAUDE.md). A release carries no image; the driver
# reads the machine's own ACPI VFCT table at boot. Only release builds ship.
import hashlib
import os
import plistlib
import re
import sys
import zipfile

KEXTS = ("RembrandtGPU.kext", "RBAMDFramebuffer.kext")
BLOB_LIMIT = 4096  # the video BIOS is about 44 KB; no legitimate kext plist carries a blob this size


def refuse(message):
    print("make-app.sh: REFUSING - " + message, file=sys.stderr)
    print("  The app is not built, and nothing was copied.", file=sys.stderr)
    sys.exit(1)


def walk_plist(obj, entry, path=""):
    if isinstance(obj, dict):
        for key, value in obj.items():
            if key == "ATY,bin_image":
                refuse(f"{entry} carries the key ATY,bin_image at {path}/{key}: "
                       "a video BIOS image. It must not be shipped.")
            walk_plist(value, entry, f"{path}/{key}")
    elif isinstance(obj, list):
        for i, value in enumerate(obj):
            walk_plist(value, entry, f"{path}[{i}]")
    elif isinstance(obj, (bytes, bytearray)) and len(obj) >= BLOB_LIMIT:
        refuse(f"{entry} carries a {len(obj)}-byte data blob at {path or '/'}: "
               "as large as a video BIOS. It must not be shipped.")


def main():
    if len(sys.argv) != 2:
        print("usage: check-release-zip.py <Radeonized-X.Y.Z.zip>", file=sys.stderr)
        sys.exit(2)
    zip_path = sys.argv[1]
    name = os.path.basename(zip_path)
    sidecar = zip_path + ".sha256"

    # 1. The name.
    match = re.fullmatch(r"Radeonized-v?([0-9]+(?:\.[0-9]+)*(?:[-.][0-9A-Za-z]+)*)\.zip", name)
    if not match:
        refuse(f"'{name}' is not named Radeonized-<version>.zip, so it is not a release zip.")
    tag = "v" + match.group(1)

    # 2. The sidecar, and the zip against it.
    if not os.path.isfile(sidecar):
        refuse(f"there is no {name}.sha256 beside the zip. Make it with: "
               f"shasum -a 256 {name} > {name}.sha256")
    with open(sidecar, encoding="utf-8", errors="replace") as f:
        words = f.read().split()
    expected = words[0].lower() if words else ""
    if not re.fullmatch(r"[0-9a-f]{64}", expected):
        refuse(f"{name}.sha256 does not start with a SHA-256 checksum.")
    with open(zip_path, "rb") as f:
        digest = hashlib.sha256(f.read()).hexdigest()
    if digest != expected:
        refuse(f"{name} does not match its .sha256: the zip hashes to {digest}, "
               f"the sidecar says {expected}. Not a release to ship.")

    # 3. The archive.
    try:
        archive = zipfile.ZipFile(zip_path)
    except zipfile.BadZipFile as error:
        refuse(f"{name} is not a readable zip ({error}).")
    bad_entry = archive.testzip()
    if bad_entry is not None:
        refuse(f"{name} has a corrupt entry: {bad_entry}.")
    names = [info.filename for info in archive.infolist()]

    # 4. Both kexts, each with its Info.plist, at any depth. ReleaseFetcher finds them
    #    by name at any depth too, so the release may sit in a top-level folder.
    for kext in KEXTS:
        pattern = r"(^|/)" + re.escape(kext) + r"/Contents/Info\.plist$"
        if not any(re.search(pattern, n) for n in names):
            refuse(f"{name} does not contain {kext} (no {kext}/Contents/Info.plist).")

    # 5. No video BIOS, by file name first.
    for n in names:
        base = n.rsplit("/", 1)[-1].lower()
        if base.endswith(".rom") or base == "vfct.aml":
            refuse(f"{name} contains {n}: a video BIOS image file. It must not be shipped.")

    # 5 (continued): inside the two kexts, by plist content and by signature.
    for n in names:
        if n.endswith("/"):
            continue
        if not any(re.search(r"(^|/)" + re.escape(k) + r"/", n) for k in KEXTS):
            continue
        data = archive.read(n)
        if n.endswith(".plist"):
            try:
                tree = plistlib.loads(data)
            except Exception as error:
                refuse(f"{n} is not a readable property list ({error}).")
            walk_plist(tree, n)
        if b"ATOMBIOS" in data:
            refuse(f"{n} contains the AtomBIOS signature ATOMBIOS: a video BIOS is baked "
                   "into a kext. It must not be shipped.")

    print(tag)
    print(name)
    print(digest)


if __name__ == "__main__":
    main()
