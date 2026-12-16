/* rb_smufast.h - 3smf: shorten Apple's SMU response poll inside
 * AMDRadeonX6000Framebuffer. Opt-in token -rbgpudalsmufast; tunable
 * rbgpudalsmufastn=<1..200001> (a binary int, rule 40).
 *
 * WHAT IS PATCHED. The loop is the poll Apple names
 * "dcn30_smu_wait_for_response". Its address is NOT written here (rule 41): it
 * is measured per OS in build/re/AMDRadeonX6000Framebuffer (macOS 26.7.3,
 * 25G342), and the byte pattern below is what authorises the write. Bytes at
 * the function, from the disk binary (+offsets from the prologue):
 *
 *   +0x00  55 48 89 e5 41 57 41 56 41 54 53 48 89 fb   push rbp; mov rbp,rsp;
 *                                                      push r15,r14,r12,rbx;
 *                                                      mov rbx,rdi
 *   +0x0e  41 bc bf f2 fc ff                           movl $0xfffcf2bf,%r12d
 *                                                      counter counts UP to
 *                                                      0 (incl; jne): 0 - imm
 *                                                      = 200001 (0x30d41)
 *   +0x14  4c 8d 35 <disp32>                           leaq string(%rip),%r14
 *   +0x1b  48 8b 3b                                    movq (%rbx),%rdi
 *   +0x1e  be 74 62 01 00                              movl $0x16274,%esi
 *
 * Exit: as soon as the read returns non-zero, else usdelay(10) and repeat, so
 * the return value at timeout is the last value read, 0.
 *
 * WHY. On this board that register never becomes non-zero (the plugin drops
 * Apple's register WRITES, so the SMU mailbox is never driven). Every call
 * spins the full count, about 20 s (boot A, 2026-12-16), and
 * AmdDalHelper::powerUp chains them, so the display-controller open stalls.
 * A timeout returns 0 whatever the count, so a smaller count changes how long
 * the poll waits and not the value it returns.
 *
 * THE CAVEAT, NOT WAIVED. On a working SMU a reply that arrives after N
 * iterations but before 200001 becomes a timeout. Nothing on this board has
 * ever replied, so nothing here measures that case. It is opt-in for that
 * reason.
 *
 * Freestanding and pure: no kernel headers, no allocation, no I/O, so the
 * hosttest decides exactly what the kext decides. The kext does the one
 * kernel-only thing (the write under setKernelWriting) and reports through the
 * codes here.
 */
#ifndef RB_SMUFAST_H
#define RB_SMUFAST_H

#include <stdint.h>

#define RB_SMF_PAT_LEN       35u        /* +0x00 .. +0x22 inclusive          */
#define RB_SMF_IMM_OFF       0x10u      /* imm32 of movl, at +0x10           */
#define RB_SMF_IMM_LEN       4u
#define RB_SMF_STOCK_ITERS   200001u    /* 0x30d41, what Apple ships         */
#define RB_SMF_STOCK_IMM     0xfffcf2bfu /* 0 - 200001                       */
#define RB_SMF_ITER_DEFAULT  16u        /* the default when the tunable is absent */
#define RB_SMF_ITER_MIN      1u
#define RB_SMF_ITER_MAX      RB_SMF_STOCK_ITERS

/* The pattern, one byte per entry. The immediate (+0x10..+0x13) and the
 * leaq's rip-relative displacement (+0x17..+0x1a) are WILDCARDED by
 * rb_smf_care(); the rest must match byte for byte. The movq and the movl
 * into %esi follow the leaq and are in the pattern because the 32-byte minimum
 * needs them: the leaq alone is 27 bytes. Written as macro arguments so a
 * kext .cpp and the hosttest each declare their own array. */
#define RB_SMF_PAT_BYTES \
    0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x53, 0x48, \
    0x89, 0xfb, \
    0x41, 0xbc, 0xbf, 0xf2, 0xfc, 0xff, \
    0x4c, 0x8d, 0x35, 0x34, 0x93, 0x17, 0x00, \
    0x48, 0x8b, 0x3b, \
    0xbe, 0x74, 0x62, 0x01, 0x00

/* Verdict codes. Refusals are CODES, not bools (rule 14), and every one is
 * published, so a boot that declined says which gate declined it. */
#define RB_SMF_V_UNSET           0u
#define RB_SMF_V_DISARMED        1u  /* token absent                          */
#define RB_SMF_V_OS_UNMEASURED   2u  /* RB_OSD_KEXTOFF not claimed here       */
#define RB_SMF_V_TEXT_REFUSED    3u  /* the loaded range is not a kext image  */
#define RB_SMF_V_N_RANGE         4u  /* tunable outside 1..200001             */
#define RB_SMF_V_NO_MATCH        5u  /* the pattern is not in the kext        */
#define RB_SMF_V_AMBIGUOUS       6u  /* more than one site: refuse, do not pick */
#define RB_SMF_V_IMM_UNEXPECTED  7u  /* matched, but the immediate is not stock:
                                      * a different build, or already patched */
#define RB_SMF_V_READY           8u  /* every pre-write gate passed           */
#define RB_SMF_V_LOCK_FAILED     9u  /* setKernelWriting refused: no byte written */
#define RB_SMF_V_READBACK       10u  /* the write did not read back as written */
#define RB_SMF_V_PATCHED        11u  /* written and read back                 */

/* 1 when the byte at offset i must match the pattern, 0 when it is a wildcard.
 * The wildcards are the immediate and the rip-relative displacement only. */
static inline uint32_t rb_smf_care(uint32_t i)
{
    if (i >= RB_SMF_IMM_OFF && i < RB_SMF_IMM_OFF + RB_SMF_IMM_LEN) { return 0u; } /* W1 */
    if (i >= 0x17u && i < 0x1bu)                                     { return 0u; } /* W2 */
    return 1u;
}

/* 1 if the PATTERN matches the bytes at `live`. A NULL pointer or the wrong
 * length is a refusal, not a match. */
static inline uint32_t rb_smf_match_at(const uint8_t *live, const uint8_t *pat,
                                       uint32_t len)
{
    uint32_t i;

    if (!live || !pat || len != RB_SMF_PAT_LEN) { return 0u; }            /* F1 */
    for (i = 0u; i < len; i++) {
        if (rb_smf_care(i) && live[i] != pat[i]) { return 0u; }           /* F2 */
    }
    return 1u;
}

/* Count every occurrence of the pattern that lies ENTIRELY inside
 * [base, base + span). A pattern straddling the end is not an occurrence. The
 * first occurrence's offset is written to *firstOff (0 when none). */
static inline uint32_t rb_smf_scan(const uint8_t *base, uint64_t span,
                                   const uint8_t *pat, uint32_t len,
                                   uint64_t *firstOff)
{
    uint64_t off;
    uint32_t count = 0u;

    if (firstOff) { *firstOff = 0u; }
    if (!base || !pat || len != RB_SMF_PAT_LEN || span < len) { return 0u; } /* S1 */
    for (off = 0u; off + len <= span; off++) {                              /* S2 */
        if (rb_smf_match_at(base + off, pat, len)) {
            if (count == 0u && firstOff) { *firstOff = off; }
            count++;
        }
    }
    return count;
}

/* The immediate for N iterations. The counter starts at imm and counts up to
 * zero, so the iteration count is 0 - imm. Anything outside 1..200001 is
 * refused: 0 would be 2^32 iterations, and above the stock count is not a
 * shortening. On refusal *immOut is 0 and nothing may be written. */
static inline uint32_t rb_smf_n_to_imm(uint32_t n, uint32_t *immOut)
{
    if (immOut) { *immOut = 0u; }
    if (n < RB_SMF_ITER_MIN || n > RB_SMF_ITER_MAX) {                      /* N1, N2 */
        return RB_SMF_V_N_RANGE;
    }
    if (immOut) { *immOut = 0u - n; }                                      /* N3 */
    return RB_SMF_V_READY;
}

/* The four immediate bytes, little-endian, as the instruction stores them. */
static inline void rb_smf_imm_bytes(uint32_t imm, uint8_t out[RB_SMF_IMM_LEN])
{
    out[0] = (uint8_t)(imm & 0xffu);
    out[1] = (uint8_t)((imm >> 8) & 0xffu);
    out[2] = (uint8_t)((imm >> 16) & 0xffu);
    out[3] = (uint8_t)((imm >> 24) & 0xffu);
}

/* The immediate currently at the site, read little-endian. */
static inline uint32_t rb_smf_read_imm(const uint8_t *site)
{
    return (uint32_t)site[0]
         | ((uint32_t)site[1] << 8)
         | ((uint32_t)site[2] << 16)
         | ((uint32_t)site[3] << 24);
}

/* The pre-write decision, in the order a reader should check them. Every
 * refusal is a distinct code, so a boot that declined is not a boot that ran
 * and saw nothing. `liveImm` is only meaningful when matches == 1. */
static inline uint32_t rb_smf_plan(uint32_t armed, uint32_t osOk,
                                   uint32_t textOk, uint32_t n,
                                   uint32_t matches, uint32_t liveImm)
{
    uint32_t imm = 0u;

    if (!armed)                       { return RB_SMF_V_DISARMED; }        /* P1 */
    if (!osOk)                        { return RB_SMF_V_OS_UNMEASURED; }   /* P2 */
    if (!textOk)                      { return RB_SMF_V_TEXT_REFUSED; }    /* P3 */
    if (rb_smf_n_to_imm(n, &imm) != RB_SMF_V_READY) {
                                        return RB_SMF_V_N_RANGE; }         /* P4 */
    if (matches == 0u)                { return RB_SMF_V_NO_MATCH; }        /* P5 */
    if (matches > 1u)                 { return RB_SMF_V_AMBIGUOUS; }       /* P6 */
    if (liveImm != RB_SMF_STOCK_IMM)  { return RB_SMF_V_IMM_UNEXPECTED; }  /* P7 */
    return RB_SMF_V_READY;
}

/* The post-write verdict. `readback` is the immediate read AFTER the write;
 * `target` is what was written. Rule 20: a readback that agrees is evidence of
 * a write only when the immediate was not already the target, which is why
 * the kext also publishes rb_smf_changed() beside it. */
static inline uint32_t rb_smf_after(uint32_t lockOk, uint32_t target,
                                    uint32_t readback)
{
    if (!lockOk)            { return RB_SMF_V_LOCK_FAILED; }              /* A1 */
    if (readback != target) { return RB_SMF_V_READBACK; }                 /* A2 */
    return RB_SMF_V_PATCHED;
}

/* 1 when the immediate differs before and after: the write CHANGED a byte. */
static inline uint32_t rb_smf_changed(uint32_t was, uint32_t now)
{
    return (was != now) ? 1u : 0u;                                        /* C1 */
}

/* ===== site 2: the rn-family poll (3smf, follows 3ext-p) =====================
 *
 * Apple's rn_vbios_smu_send_msg_with_param (the second SMU sender, mailbox
 * 67/83/91) has its own wait. Its address is NOT written here (rule 41): it is
 * measured per OS in build/re/AMDRadeonX6000Framebuffer and found by its bytes.
 * The loop head, from the disk binary, offsets from the start of the loop:
 *
 *   +0x00  41 bd bf f2 fc ff   movl $0xfffcf2bf,%r13d   200001, counts UP to 0
 *   +0x06  4c 8d 25 <disp32>   leaq "rn_smu_wait_for_response"(%rip),%r12
 *   +0x0d  48 8b 3b           movq (%rbx),%rdi
 *   +0x10  be 9b 62 01 00     movl $0x1629b,%esi       (mailbox C2PMSG_91)
 *   +0x15  4c 89 e2           movq %r12,%rdx
 *   +0x18  e8 <rel32>         callq the register read   (same wrapper as site 1)
 *   +0x1d  85 c0              testl %eax,%eax
 *   +0x1f  75 11              jne exit                  EXITS ON A NON-ZERO READ
 *   +0x21  bf 0a 00 00 00     movl $0xa,%edi
 *   +0x26  e8 <rel32>         callq usdelay(10)         (same stub as site 1)
 *   +0x2b  41 ff c5           incl %r13d
 *   +0x2e  75 dd              jne loop
 *
 * So it IS a counted poll that exits on a non-zero read, the same shape as
 * site 1. On timeout it logs ASSERT FAILED and returns the echoed parameter
 * (3ext-p section 1.4). A shorter count changes how long the poll waits, not
 * the path it takes: the assert still fires on a timeout, and a non-zero read
 * still exits at once.
 *
 * The four displacements are wildcards: the two call rel32s are kext-internal
 * and move with the layout, like the leaq. Uniqueness is still required.
 */
#define RB_SMF2_PAT_LEN      48u
#define RB_SMF2_IMM_OFF      0x02u       /* imm32 of movl, at +0x02           */
#define RB_SMF2_IMM_LEN      4u
#define RB_SMF2_STOCK_IMM    0xfffcf2bfu /* 0 - 200001: Apple's count         */

#define RB_SMF2_PAT_BYTES \
    0x41, 0xbd, 0xbf, 0xf2, 0xfc, 0xff, \
    0x4c, 0x8d, 0x25, 0x7e, 0x66, 0x07, 0x00, \
    0x48, 0x8b, 0x3b, \
    0xbe, 0x9b, 0x62, 0x01, 0x00, \
    0x4c, 0x89, 0xe2, \
    0xe8, 0x65, 0x49, 0xf6, 0xff, \
    0x85, 0xc0, \
    0x75, 0x11, \
    0xbf, 0x0a, 0x00, 0x00, 0x00, \
    0xe8, 0xbb, 0x20, 0xec, 0xff, \
    0x41, 0xff, 0xc5, \
    0x75, 0xdd

/* 1 when the byte at offset i must match, 0 when it is a wildcard. Four
 * wildcard groups: the movl immediate, the leaq displacement, and the two call
 * displacements. Each clause is its own break-it (X1..X4). */
static inline uint32_t rb_smf2_care(uint32_t i)
{
    if (i >= 0x02u && i < 0x06u) { return 0u; }   /* X1 movl imm32           */
    if (i >= 0x09u && i < 0x0du) { return 0u; }   /* X2 leaq disp32          */
    if (i >= 0x19u && i < 0x1du) { return 0u; }   /* X3 callq read rel32     */
    if (i >= 0x27u && i < 0x2bu) { return 0u; }   /* X4 callq usdelay rel32  */
    return 1u;
}

static inline uint32_t rb_smf2_match_at(const uint8_t *live, const uint8_t *pat,
                                        uint32_t len)
{
    uint32_t i;

    if (!live || !pat || len != RB_SMF2_PAT_LEN) { return 0u; }           /* G1 */
    for (i = 0u; i < len; i++) {
        if (rb_smf2_care(i) && live[i] != pat[i]) { return 0u; }          /* G2 */
    }
    return 1u;
}

/* Every occurrence lying ENTIRELY inside [base, base + span). */
static inline uint32_t rb_smf2_scan(const uint8_t *base, uint64_t span,
                                    const uint8_t *pat, uint32_t len,
                                    uint64_t *firstOff)
{
    uint64_t off;
    uint32_t count = 0u;

    if (firstOff) { *firstOff = 0u; }
    if (!base || !pat || len != RB_SMF2_PAT_LEN) { return 0u; }           /* G3 */
    for (off = 0u; off + len <= span; off++) {                           /* G4 */
        if (rb_smf2_match_at(base + off, pat, len)) {
            if (count == 0u && firstOff) { *firstOff = off; }
            count++;
        }
    }
    return count;
}

/* The pre-write decision for site 2: the COMBINED verdict for that site, the
 * shared gates (armed, OS, text range, tunable) and its own (match count and
 * the stock immediate). Same verdict codes as site 1, so a diag reader learns
 * one table. The n-to-immediate conversion, the write readback and the rule-20
 * changed bit are shared with site 1: they say nothing site-specific. */
static inline uint32_t rb_smf2_plan(uint32_t armed, uint32_t osOk,
                                    uint32_t textOk, uint32_t n,
                                    uint32_t matches, uint32_t liveImm)
{
    uint32_t imm = 0u;

    if (!armed)                        { return RB_SMF_V_DISARMED; }       /* Q1 */
    if (!osOk)                         { return RB_SMF_V_OS_UNMEASURED; }  /* Q2 */
    if (!textOk)                       { return RB_SMF_V_TEXT_REFUSED; }   /* Q3 */
    if (rb_smf_n_to_imm(n, &imm) != RB_SMF_V_READY) {
                                         return RB_SMF_V_N_RANGE; }        /* Q4 */
    if (matches == 0u)                 { return RB_SMF_V_NO_MATCH; }       /* Q5 */
    if (matches > 1u)                  { return RB_SMF_V_AMBIGUOUS; }      /* Q6 */
    if (liveImm != RB_SMF2_STOCK_IMM)  { return RB_SMF_V_IMM_UNEXPECTED; } /* Q7 */
    return RB_SMF_V_READY;
}

#endif /* RB_SMUFAST_H */
