/* SPDX-License-Identifier: MIT */
/* rb_blobgate.h - 3bnd-ec: which published IORegistry blobs may carry kernel addresses
 * or raw kernel / VRAM bytes.
 *
 * An IORegistry property is readable by every local user. The plugin's publisher
 * withholds the blobs named here unless the debug boot-arg -rbgpudbgptr is present,
 * the same policy as RBVramBlob (3bnd-dz). The diag counters and the other blobs are
 * not affected. Pure: the peer calls rb_blob_sensitive() and nothing else decides it.
 *
 * Why each key is here:
 *   RBFlipRaw     raw copies of kernel object bytes and 64-bit heap/text pointers
 *                 (default-on instrument, -rbgpuflipprobe)
 *   RBWrangler    reply bytes with the reply pointer's high word (kernel VA)
 *   RBSurfRes     IOAccelResource2 object contents and pointers (-rbgpupipe1)
 *   RBSurfRec     kernel object pointers per new_resource call (-rbgpupipe1)
 *   RBTrainFirst  the byte read past a DAL reply (one byte of memory beyond the reply)
 *   RBTrainLast   the same, last-entries copy
 *   RBDMUBWVram   raw VRAM bytes at a caller-chosen offset (dial, 3bnd-o)
 *   RBSurfInfo    raw plane bytes and the plane/path pointers (3bnd-es, -rbgpuflipprobe)
 *   RBLayers      IOAccelResource2 pointers and the vtable of every recorded surface (3bnd-ey)
 *   RBVramBlob    raw VRAM bytes (3bnd-bz) */
#ifndef RB_BLOBGATE_H
#define RB_BLOBGATE_H

static inline int rb_blob_key_eq(const char *a, const char *b)
{
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

/* 1 when the blob named `key` must be withheld without -rbgpudbgptr. */
static inline int rb_blob_sensitive(const char *key)
{
    static const char *const kTab[] = {
        "RBFlipRaw", "RBWrangler", "RBSurfRes", "RBSurfRec",
        "RBTrainFirst", "RBTrainLast", "RBDMUBWVram", "RBVramBlob", "RBSurfInfo", "RBLayers",
    };
    unsigned i;
    if (!key)
        return 0;
    for (i = 0u; i < sizeof kTab / sizeof kTab[0]; i++) {
        if (rb_blob_key_eq(key, kTab[i]))
            return 1;
    }
    return 0;
}

#endif /* RB_BLOBGATE_H */
