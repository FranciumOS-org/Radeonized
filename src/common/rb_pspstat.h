/* SPDX-License-Identifier: MIT */
/* rb_pspstat.h - vcn-p1j/p1p: pure read-only decode of Apple's PSP NP firmware
 * load state.  No hardware access, no writes; shared by plugin and hosttest.
 *
 * Static evidence (macOS 25G429, the LOADED AMDRadeonX6800HWLibs, UUID
 * C3C1D191-CC3D-38F3-BBBE-2F99B74FE0F1; vcn-p1o section 4.2):
 *   _psp_get_firmware_load_status               0x125a1cfa
 *     -> _psp_np_fw_load_wait_and_get_status    0x125a6a2e
 *   _psp_np_fw_load                             0x125a6578
 *   _psp_np_fw_init                             0x125a5c0c
 *
 * Every PSP object offset below is the X6800 layout.  The X6000HWLibs binary
 * cited by vcn-p1j..p1n is NOT loaded on this machine and is 0x50 off:
 *   zero start 0x2088 (X6000 0x20d8)
 *   list base  0x2bb8 (X6000 0x2c08)
 *   count      0x3450 (X6000 0x34a0)
 *   flags      0x3454 (X6000 0x34a4)
 *   records    0xb08  (X6000 0xb58)
 *   slots      0x2ad8 (X6000 0x2b28)
 *
 * Per-ID state record (psp+0xb08, stride 0x64, id-1 indexed):
 *   _psp_np_fw_load_wait_and_get_status 0x125a6a6d leal -1(%r15),%eax;
 *   0x125a6a71 imulq $0x64,%rax,%rcx; 0x125a6a75 movl 0xb08(%rbx,%rcx),%eax
 *   reads the first dword:
 *   0 = completion response success (the function sets its caller's success
 *       byte and returns 0), 4 = capability/unsupported path,
 *       2 = initial state written by _psp_np_fw_init (0x125a5ce8) and again
 *       before every cmd 6 submit.
 *   The completion slot psp+0x2ad8+id*4 receives the request index;
 *   _psp_np_fw_load_wait_and_get_status computes it at 0x125a6c16
 *   leaq 0x2ad8(%rbx,%r13,4),%r13; _psp_cmd_km_release_buf sets it -1.
 *   Calling the status function is not pure: in the wait branch it calls
 *   _psp_cmd_km_completion_wait -> _psp_cmd_km_resp_check / release_buf,
 *   which writes the status record and clears the request slot.  This
 *   header therefore decodes raw fields only; the plugin never calls those
 *   functions.
 *
 * VCN NP firmware entry list (psp+0x2bb8, stride 0x28, count psp+0x3450):
 *   _psp_np_fw_load checks count at 0x125a65f7 cmpl $0x0,0x3450(%rbx); id
 *   (+0x04), ptr (+0x10), size (+0x18).  _psp_np_fw_init stores count at
 *   0x125a5c38 movl %r14d,0x3450(%rbx) and copies count*0x28 to the list at
 *   0x125a5c4a leaq 0x2bb8(%rbx),%rdi.  VCN ids: VCN0 14, VCN1 42.
 *
 * _psp_np_fw_init 0x125a5c0c calling convention (X6800):
 *   0x125a5c1a movl %edx,%r14d; 0x125a5c1d movq %rsi,%r15;
 *   0x125a5c20 movq %rdi,%rbx  -> rdi = psp, rsi = entries, edx = count.
 *   Unique call site 0x125a153d in _psp_hw_init loads rsi from arg2+0x08,
 *   edx from arg2+0x04, rdi = psp.  After the copy it writes 2 to all 0x37
 *   status records (0x125a5ce8 loop, addq $0x64,%rdx, cmpq $0x37,%rsi) and
 *   sets the per-entry flags at 0x125a5cf8 movl %edi,0x3454(%rbx,%rsi,4);
 *   it returns 0 (or an allocation error).
 */
#ifndef RB_PSPSTAT_H
#define RB_PSPSTAT_H

#include <stdint.h>

#define RB_PSPSTAT_FW_ID_VCN0   14u
#define RB_PSPSTAT_FW_ID_VCN1   42u
#define RB_PSPSTAT_FW_ID_MIN    1u
#define RB_PSPSTAT_FW_ID_MAX    0x36u
#define RB_PSPSTAT_LIST_CAP     0x37u

#define RB_PSPSTAT_PSP_FLAGS_OFF  0x28u
#define RB_PSPSTAT_COUNT_OFF      0x3450u
#define RB_PSPSTAT_INIT_FLAGS_OFF 0x3454u
#define RB_PSPSTAT_REC_BASE       0xb08u
#define RB_PSPSTAT_REC_STRIDE     0x64u
#define RB_PSPSTAT_SLOT_BASE      0x2ad8u
#define RB_PSPSTAT_SLOT_STRIDE    4u
#define RB_PSPSTAT_LIST_BASE      0x2bb8u
#define RB_PSPSTAT_LIST_STRIDE    0x28u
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

/* vcn-p1l/p1p: highest byte any snapshot read touches (count dword at
 * 0x3450; the inline list ends at 0x2bb8 + 0x37*0x28 = 0x3450). */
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
