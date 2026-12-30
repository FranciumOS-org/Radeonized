/* rb_vcn_fw.h - VCN 3.1 firmware container parsing and image validation.
 *
 * vcn-p1. Linux ships this chip's VCN microcode as
 * amdgpu/yellow_carp_vcn.bin, a common_firmware_header container.  Apple's
 * AMDRadeonX6000HWLibs looks for a firmware named ativvaxy_vcn3_1.dat in its
 * in-memory AMDFirmwareDirectory; this header holds the freestanding parser
 * used to slice the container (the same offsets as rb_fwhdr.h) and the
 * checks applied to the resulting PSP image before it is handed to Apple's
 * AMDFirmware::createFirmware.
 *
 * Field offsets are from struct common_firmware_header in Linux's
 * drivers/gpu/drm/amd/include/amdgpu_ucode.h:
 *   0x00 size_bytes          0x04 header_size_bytes
 *   0x08 header_ver_major    0x0a header_ver_minor
 *   0x0c ip_ver_major        0x0e ip_ver_minor
 *   0x10 ucode_version       0x14 ucode_size_bytes
 *   0x18 ucode_array_offset  0x1c crc32
 *
 * The PSP image itself (macOS 25G429, yellow_carp_vcn.bin .data) starts with
 * a 16 byte prefix, holds "$PS1" at +0x10 and "AMD@" at +0xa0.
 *
 * Freestanding: no libc, no allocation, no logging.  Every refusal is a
 * distinct code; outputs are written only on success.
 */
#ifndef RB_VCN_FW_H
#define RB_VCN_FW_H

#include <stdint.h>

#define RB_VCN_FW_O_SIZE_BYTES          0x00u
#define RB_VCN_FW_O_HEADER_SIZE_BYTES   0x04u
#define RB_VCN_FW_O_HEADER_VER_MAJOR    0x08u
#define RB_VCN_FW_O_HEADER_VER_MINOR    0x0au
#define RB_VCN_FW_O_IP_VER_MAJOR        0x0cu
#define RB_VCN_FW_O_IP_VER_MINOR        0x0eu
#define RB_VCN_FW_O_UCODE_VERSION       0x10u
#define RB_VCN_FW_O_UCODE_SIZE_BYTES    0x14u
#define RB_VCN_FW_O_UCODE_ARRAY_OFFSET  0x18u
#define RB_VCN_FW_O_CRC32               0x1cu
#define RB_VCN_FW_HDR_LEN               0x20u

/* PSP image layout checks (offsets inside the sliced image). */
#define RB_VCN_FW_IMG_PS1_OFF           0x10u
#define RB_VCN_FW_IMG_AMD_OFF           0xa0u
#define RB_VCN_FW_IMG_MIN_LEN           (RB_VCN_FW_IMG_AMD_OFF + 4u)

/* Refusals.  Never 0, distinct per reason. */
#define RB_VCN_FW_OK                    0
#define RB_VCN_FW_E_NULL                1   /* no buffer */
#define RB_VCN_FW_E_NO_OUT              2   /* caller passed no output pointer */
#define RB_VCN_FW_E_SHORT               3   /* too small for header / image */
#define RB_VCN_FW_E_HDRSIZE             4   /* header_size_bytes implausible */
#define RB_VCN_FW_E_ZEROSIZE            5   /* ucode_size_bytes is 0 */
#define RB_VCN_FW_E_OFF_IN_HDR          6   /* payload starts inside header */
#define RB_VCN_FW_E_OVERFLOW            7   /* offset + size wraps */
#define RB_VCN_FW_E_OVERRUN             8   /* offset + size runs past file */
#define RB_VCN_FW_E_PS1                 9   /* "$PS1" missing at image+0x10 */
#define RB_VCN_FW_E_AMD                 10  /* "AMD@" missing at image+0xa0 */
#define RB_VCN_FW_E_NO_IMAGE            11  /* build carried no image (stub) */
#define RB_VCN_FW_E_NO_CREATE           12  /* createFirmware symbol missing */
#define RB_VCN_FW_E_ROUTE               13  /* RouteRequest refused */

static inline uint32_t rb_vcn_fw_u32(const uint8_t *p, uint32_t off)
{
    return (uint32_t)p[off]
         | ((uint32_t)p[off + 1u] << 8)
         | ((uint32_t)p[off + 2u] << 16)
         | ((uint32_t)p[off + 3u] << 24);
}

static inline int rb_vcn_fw_bytes_eq(const uint8_t *p, const char *s4)
{
    return p[0] == (uint8_t)s4[0] && p[1] == (uint8_t)s4[1] &&
           p[2] == (uint8_t)s4[2] && p[3] == (uint8_t)s4[3];
}

/* Validate a PSP image that has ALREADY been sliced out of the container.
 * The plugin calls this before createFirmware(); rb_vcn_fw_parse() calls it
 * too, so the hosttest exercises the same checks the kext runs. */
static inline int rb_vcn_fw_image_check(const uint8_t *img, uint32_t len)
{
    if (!img) {
        return RB_VCN_FW_E_NULL;
    }
    if (len == 0u) {
        return RB_VCN_FW_E_ZEROSIZE;
    }
    if (len < RB_VCN_FW_IMG_MIN_LEN) {
        return RB_VCN_FW_E_SHORT;
    }
    if (!rb_vcn_fw_bytes_eq(img + RB_VCN_FW_IMG_PS1_OFF, "$PS1")) {
        return RB_VCN_FW_E_PS1;
    }
    if (!rb_vcn_fw_bytes_eq(img + RB_VCN_FW_IMG_AMD_OFF, "AMD@")) {
        return RB_VCN_FW_E_AMD;
    }
    return RB_VCN_FW_OK;
}

/* Slice the common_firmware_header container in `file` and validate the
 * resulting image.  Writes out_off and out_size only on RB_VCN_FW_OK. */
static inline int rb_vcn_fw_parse(const uint8_t *file, uint32_t file_len,
                                  uint32_t *out_off, uint32_t *out_size)
{
    if (!file) {
        return RB_VCN_FW_E_NULL;
    }
    if (!out_off || !out_size) {
        return RB_VCN_FW_E_NO_OUT;
    }
    if (file_len < RB_VCN_FW_HDR_LEN) {
        return RB_VCN_FW_E_SHORT;
    }

    uint32_t hdr_len = rb_vcn_fw_u32(file, RB_VCN_FW_O_HEADER_SIZE_BYTES);
    if (hdr_len < RB_VCN_FW_HDR_LEN || hdr_len > file_len) {
        return RB_VCN_FW_E_HDRSIZE;
    }

    uint32_t off  = rb_vcn_fw_u32(file, RB_VCN_FW_O_UCODE_ARRAY_OFFSET);
    uint32_t size = rb_vcn_fw_u32(file, RB_VCN_FW_O_UCODE_SIZE_BYTES);

    if (size == 0u) {
        return RB_VCN_FW_E_ZEROSIZE;
    }
    if (off < hdr_len) {
        return RB_VCN_FW_E_OFF_IN_HDR;
    }
    if (off > 0xFFFFFFFFu - size) {
        return RB_VCN_FW_E_OVERFLOW;
    }
    if (off + size > file_len) {
        return RB_VCN_FW_E_OVERRUN;
    }

    int rc = rb_vcn_fw_image_check(file + off, size);
    if (rc != RB_VCN_FW_OK) {
        return rc;
    }

    *out_off  = off;
    *out_size = size;
    return RB_VCN_FW_OK;
}

#endif /* RB_VCN_FW_H */
