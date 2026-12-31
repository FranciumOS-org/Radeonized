/* SPDX-License-Identifier: MIT */
/* rb_pspstat.h - vcn-p1j: pure read-only decode of Apple's PSP NP firmware
 * load state.  No hardware access, no writes; shared by plugin and hosttest.
 *
 * Static evidence (macOS 25G429 build/re/AMDRadeonX6000HWLibs):
 *   _psp_get_firmware_load_status               0xc2bcb84
 *     -> _psp_np_fw_load_wait_and_get_status    0xc2c18ba
 *   _psp_np_fw_load                             0xc2c1404
 *   _psp_np_fw_init                             0xc2c0a98
 *
 * Per-ID state record (psp+0xb58, stride 0x64, id-1 indexed):
 *   _psp_np_fw_load_wait_and_get_status 0xc2c18f9 reads the first dword:
 *   0 = completion response success (the function sets its caller's success
 *       byte and returns 0), 4 = capability/unsupported path (0xc2c1901),
 *       2 = initial state written by _psp_np_fw_init (0xc2c0b74) and again
 *       before every cmd 6 submit (0xc2c165e).
 *   The completion slot psp+0x2b28+id*4 receives the request index from
 *   _psp_cmd_km_submit (0xc2bfec1); _psp_cmd_km_release_buf sets it -1
 *   (0xc2bfd26).
 *   Calling the status function is not pure: in the wait branch it calls
 *   _psp_cmd_km_completion_wait -> _psp_cmd_km_resp_check / release_buf,
 *   which writes the status record and clears the request slot
 *   (0xc2c02bb, 0xc2bfd1b, 0xc2bfd26).  This header therefore decodes raw
 *   fields only; the plugin never calls those functions.
 *
 * VCN NP firmware entry list (psp+0x2c08, stride 0x28, count psp+0x34a0):
 *   _psp_np_fw_load 0xc2c14e7 id (+0x04), 0xc2c15d9 ptr (+0x10),
 *   0xc2c15d5 size (+0x18); _psp_np_fw_init copies count*0x28 at 0xc2c0ad6.
 *   VCN ids: VCN0 14, VCN1 42.
 *
 * _psp_np_fw_init 0xc2c0a98 calling convention (25G429 hwlibs.dis):
 *   0xc2c0aa6 movl %edx,%r14d; 0xc2c0aa9 movq %rsi,%r15;
 *   0xc2c0aac movq %rdi,%rbx  -> rdi = psp, rsi = entries, edx = count.
 *   Unique call site 0xc2bc3c7 in _psp_hw_init loads rsi from arg2+0x08,
 *   edx from arg2+0x04, rdi = psp.  After the copy it writes 2 to all 0x37
 *   status records and returns 0 (or an allocation error).
 */
#ifndef RB_PSPSTAT_H
#define RB_PSPSTAT_H

#include <stdint.h>

#define RB_PSPSTAT_FW_ID_VCN0   14u
#define RB_PSPSTAT_FW_ID_VCN1   42u
#define RB_PSPSTAT_FW_ID_MIN    1u
#define RB_PSPSTAT_FW_ID_MAX    0x36u
#define RB_PSPSTAT_LIST_CAP     0x37u

#define RB_PSPSTAT_PSP_FLAGS_OFF 0x28u
#define RB_PSPSTAT_COUNT_OFF     0x34a0u
#define RB_PSPSTAT_REC_BASE      0xb58u
#define RB_PSPSTAT_REC_STRIDE    0x64u
#define RB_PSPSTAT_SLOT_BASE     0x2b28u
#define RB_PSPSTAT_SLOT_STRIDE   4u
#define RB_PSPSTAT_LIST_BASE     0x2c08u
#define RB_PSPSTAT_LIST_STRIDE   0x28u
#define RB_PSPSTAT_LIST_ID_OFF   0x04u
#define RB_PSPSTAT_LIST_PTR_OFF  0x10u
#define RB_PSPSTAT_LIST_SIZE_OFF 0x18u

/* RULES 19: kalloc'd kernel heap floor; a kext symbol (0xffffff7f...) is not
 * a PSP object. */
#define RB_PSPSTAT_KERNEL_PTR_FLOOR 0xffffff8000000000ull
#define RB_PSPSTAT_KERNEL_PTR_CEIL  0xfffffffffff00000ull

#define RB_PSPSTAT_OK          0u
#define RB_PSPSTAT_E_NO_PSP    1u
#define RB_PSPSTAT_E_ID        2u
#define RB_PSPSTAT_E_COUNT     3u
#define RB_PSPSTAT_E_SPAN      4u
#define RB_PSPSTAT_E_ARG       5u

/* vcn-p1l: highest byte any snapshot read touches (count dword at 0x34a0). */
#define RB_PSPSTAT_SNAP_SPAN   (RB_PSPSTAT_COUNT_OFF + 4u)

typedef struct {
    uint32_t refusal;
    uint32_t count;
    uint32_t ok14;
    uint32_t size14;
    uint32_t status14;
    uint32_t ok42;
    uint32_t size42;
    uint32_t status42;
} rb_pspstat_snap_t;

#define RB_PSPSTAT_ST_LOADED       0u
#define RB_PSPSTAT_ST_SUBMITTED    2u
#define RB_PSPSTAT_ST_UNSUPPORTED  4u

#define RB_PSPSTAT_V_NONE      0u
#define RB_PSPSTAT_V_LOADED    1u
#define RB_PSPSTAT_V_PENDING   2u
#define RB_PSPSTAT_V_FAILED    3u
#define RB_PSPSTAT_V_NO_ENTRY  4u
#define RB_PSPSTAT_V_OTHER     5u

static inline int rb_pspstat_rec_off(uint32_t id, uint32_t *off)
{
    if (!off || id < RB_PSPSTAT_FW_ID_MIN || id > RB_PSPSTAT_FW_ID_MAX)
        return -1;
    *off = RB_PSPSTAT_REC_BASE + RB_PSPSTAT_REC_STRIDE * (id - 1u);
    return 0;
}

static inline int rb_pspstat_slot_off(uint32_t id, uint32_t *off)
{
    if (!off || id < RB_PSPSTAT_FW_ID_MIN || id > RB_PSPSTAT_FW_ID_MAX)
        return -1;
    *off = RB_PSPSTAT_SLOT_BASE + RB_PSPSTAT_SLOT_STRIDE * id;
    return 0;
}

static inline int rb_pspstat_ptr_ok(uint64_t psp)
{
    return psp >= RB_PSPSTAT_KERNEL_PTR_FLOOR &&
           psp < RB_PSPSTAT_KERNEL_PTR_CEIL;
}

/* Return the value _psp_np_fw_load_wait_and_get_status would return without
 * its completion-wait side effects: 0 for a zero status, 4 for the explicit
 * unsupported path, 2 for any other non-zero status. */
static inline uint32_t rb_pspstat_apple_ret(uint32_t status)
{
    if (status == RB_PSPSTAT_ST_LOADED)
        return 0u;
    if (status == RB_PSPSTAT_ST_UNSUPPORTED)
        return 4u;
    return 2u;
}

static inline uint32_t rb_pspstat_verdict(uint32_t status, uint32_t entry_ok)
{
    if (status == RB_PSPSTAT_ST_LOADED && entry_ok)
        return RB_PSPSTAT_V_LOADED;
    if (!entry_ok)
        return RB_PSPSTAT_V_NO_ENTRY;
    if (status == RB_PSPSTAT_ST_UNSUPPORTED)
        return RB_PSPSTAT_V_FAILED;
    if (status == RB_PSPSTAT_ST_SUBMITTED)
        return RB_PSPSTAT_V_PENDING;
    return RB_PSPSTAT_V_OTHER;
}

/* vcn-p1n: object-identity flag for the _psp_np_fw_init hook.  The NULL
 * check and the comparison are separate questions (RULES 19): a NULL psp is
 * never "the same object", even when the seen pointer is also 0. */
static inline uint32_t rb_pspstat_same_obj(const void *psp, uint64_t seen)
{
    if (!psp)
        return 0u;
    return (uint64_t)(uintptr_t)psp == seen ? 1u : 0u;
}

#define RB_PSPSTAT_INIT_V_NOT_RUN  0u
#define RB_PSPSTAT_INIT_V_RAN      1u
#define RB_PSPSTAT_INIT_V_OTHER    2u

/* vcn-p1n: decode what _psp_np_fw_init must have done to the object.
 * The init unconditionally writes 2 to every 0x37 status record
 * (0xc2c0b74..0xc2c0b96) after storing the count, so a post-call status14 of
 * 2 with count within the inline capacity is RAN; untouched zeros are
 * NOT_RUN; anything else is OTHER (not a PSP verdict). */
static inline uint32_t rb_pspstat_init_verdict(uint32_t post_count,
                                               uint32_t status14)
{
    if (status14 == RB_PSPSTAT_ST_SUBMITTED && post_count <= RB_PSPSTAT_LIST_CAP)
        return RB_PSPSTAT_INIT_V_RAN;
    if (status14 == 0u && post_count == 0u)
        return RB_PSPSTAT_INIT_V_NOT_RUN;
    return RB_PSPSTAT_INIT_V_OTHER;
}

/* vcn-p1l: pure read-only entry/exit snapshot over a caller-provided span.
 * Every load is bounded by span; count above the inline list capacity is
 * refused with its value preserved (RULES 14), and nothing is dereferenced
 * past span.  The plugin checks rb_pspstat_ptr_ok() before calling this. */
static inline uint32_t rb_pspstat_rd32_bounded(const uint8_t *base,
                                               uint32_t span, uint32_t off,
                                               uint32_t *out)
{
    if (!base || !out || off > span || span - off < 4u)
        return RB_PSPSTAT_E_SPAN;
    uint32_t v;
    const uint8_t *p = base + off;
    v = (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
        ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
    *out = v;
    return RB_PSPSTAT_OK;
}

static inline uint32_t rb_pspstat_snap_id(const uint8_t *base, uint32_t span,
                                          uint32_t count, uint32_t id,
                                          uint32_t *ok, uint32_t *size,
                                          uint32_t *status)
{
    uint32_t off = 0, v = 0;
    uint32_t rc;
    *ok = 0; *size = 0; *status = 0;
    if (rb_pspstat_rec_off(id, &off) != 0)
        return RB_PSPSTAT_E_ID;
    rc = rb_pspstat_rd32_bounded(base, span, off, status);
    if (rc != RB_PSPSTAT_OK)
        return rc;
    for (uint32_t i = 0; i < count && i < RB_PSPSTAT_LIST_CAP; i++) {
        const uint32_t eoff = RB_PSPSTAT_LIST_BASE +
                              i * RB_PSPSTAT_LIST_STRIDE;
        if (eoff > span || span - eoff < RB_PSPSTAT_LIST_SIZE_OFF + 4u)
            return RB_PSPSTAT_E_SPAN;
        rc = rb_pspstat_rd32_bounded(base, span,
                                     eoff + RB_PSPSTAT_LIST_ID_OFF, &v);
        if (rc != RB_PSPSTAT_OK)
            return rc;
        if (v != id)
            continue;
        *ok = 1;
        rc = rb_pspstat_rd32_bounded(base, span,
                                     eoff + RB_PSPSTAT_LIST_SIZE_OFF, size);
        if (rc != RB_PSPSTAT_OK)
            return rc;
        break;
    }
    return RB_PSPSTAT_OK;
}

static inline uint32_t rb_pspstat_snap_scan(const void *base, uint32_t span,
                                            rb_pspstat_snap_t *out)
{
    const uint8_t *b = (const uint8_t *)base;
    uint32_t count = 0, rc;
    if (!b || !out)
        return RB_PSPSTAT_E_ARG;
    out->refusal = RB_PSPSTAT_E_ARG;
    out->count = 0;
    out->ok14 = out->size14 = out->status14 = 0;
    out->ok42 = out->size42 = out->status42 = 0;
    rc = rb_pspstat_rd32_bounded(b, span, RB_PSPSTAT_COUNT_OFF, &count);
    if (rc != RB_PSPSTAT_OK) {
        out->refusal = rc;
        return rc;
    }
    out->count = count;
    if (count > RB_PSPSTAT_LIST_CAP) {
        out->refusal = RB_PSPSTAT_E_COUNT;
        return RB_PSPSTAT_E_COUNT;
    }
    rc = rb_pspstat_snap_id(b, span, count, RB_PSPSTAT_FW_ID_VCN0,
                            &out->ok14, &out->size14, &out->status14);
    if (rc != RB_PSPSTAT_OK) {
        out->refusal = rc;
        return rc;
    }
    rc = rb_pspstat_snap_id(b, span, count, RB_PSPSTAT_FW_ID_VCN1,
                            &out->ok42, &out->size42, &out->status42);
    if (rc != RB_PSPSTAT_OK) {
        out->refusal = rc;
        return rc;
    }
    out->refusal = RB_PSPSTAT_OK;
    return RB_PSPSTAT_OK;
}

#endif
