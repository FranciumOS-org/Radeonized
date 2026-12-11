/* rb_dcio.h - the DCIO soft-reset word, the DCCG symclk gates and the PHY
 * symclk controls, READ-ONLY (3ext-n).
 *
 * THE QUESTION THIS SURVEY ANSWERS, in one boot. 3ext-m (build/re/
 * 3ext-m-phyfg-mux.md) found that Linux's own DMCUB boot option
 * `sel_mux_phy_c_d_phy_f_g` is set for Rembrandt B0 (this chip), that the
 * DCCG symclk remap it implies is HPO-only, and that DCIO_SOFT_RESET carries
 * a per-PHY reset bit for A..G that no fetched driver source writes. So the
 * one thing a boot can say is: is UNIPHY C (our USB-C display PHY, DIG2,
 * "PHY2") held in a DCIO soft reset, or without a symbol clock, while the
 * live panel's UNIPHY A (PHY0) is running?
 *
 * READ-ONLY. There is no setter in this file and no caller may add one. Every
 * word is a raw read of a register this tree has never read before; the
 * decoded bits are a READING of the reset word, not a claim about what the
 * firmware meant by it.
 *
 * WHAT IS NOT ESTABLISHED, SAID HERE SO THE CODE CANNOT QUIETLY ASSUME IT:
 *   - The polarity of a DCIO_SOFT_RESET bit. The name says UNIPHYx_SOFT_RESET;
 *     a set bit is read as "held in reset" by name only. No Linux writer of
 *     DCIO_SOFT_RESET was found in the fetched sources (3ext-m Q2g).
 *   - Whether the four DCCG words mean what their names say on this part.
 *     They are published raw.
 *   - The DCCG words are at BASE_IDX 1 and depend on the 0xc0 segment being
 *     the DMU's base[1] on this chip. That is pinned to the captured discovery
 *     table in the hosttest, and checked on the chip by the DTO survey's own
 *     base verdict (RBFBDtoBase) in the same boot. Read RBFBDtoBase beside
 *     these words. They are NOT trusted on their own.
 *
 * SOURCES, every offset from third_party/linux-ref/dcn_3_1_2_offset.h and
 * every mask from the sh_mask header (3ext-n's verify script, dword-for-dword):
 *   regDCIO_SOFT_RESET          0x289e  BASE_IDX 2
 *   regDCCG_GATE_DISABLE_CNTL2  0x007c  BASE_IDX 1
 *   regDCCG_GATE_DISABLE_CNTL4  0x0049  BASE_IDX 1
 *   regDCCG_PERFMON_CNTL2       0x004e  BASE_IDX 1
 *   regSYMCLK32_SE_CNTL         0x0065  BASE_IDX 1
 *   regPHY{A..E}SYMCLK_CLOCK_CNTL 0x0052..0x0056  BASE_IDX 2
 * There is NO regPHYFSYMCLK_CLOCK_CNTL or regPHYGSYMCLK_CLOCK_CNTL in the
 * vendored header, so F and G have no symclk control to read. The DIO_LINK
 * words are NOT here: rb_dio.h owns them and this file does not duplicate
 * them (3ext-n asked for that reuse).
 *
 * THE SHARED-SEGMENT HAZARD (rb_dpdto.h's, restated because it is the one
 * that costs a boot). BASE_IDX 1 is 0xc0 and BASE_IDX 2 is 0x34c0 on this
 * chip, from tests/data/rembrandt-680m-tufa15.bin. The offsets collide: at
 * BASE_IDX 2, 0x0080..0x0083 are the DOMAIN power-gating registers, so a
 * wrong base reads plausible words. Every absolute dword below is
 * seg + offset, and the hosttest pins the segments to the captured table.
 *
 * THE WEDGE RANGE. Relative dwords 0x2928..0x2d8e are the RDPCS range the
 * project's notes say wedges the bus on an undefined offset (rb_dpcsphy.h).
 * Nothing here reads there. rb_dcio_dw_ok() refuses it anyway, so a future
 * edit that adds a register in that range is refused by the hosttest rather
 * than discovered on hardware (rule 14: a refusal is a code).
 */
#ifndef RB_DCIO_H
#define RB_DCIO_H

#include <stdint.h>

/* The two DMU segments, from the captured discovery table (see the header).
 * Pinned by tools/hosttest/dcio_test.c against base[1] and base[2]. */
#define RB_DCIO_SEG1                 0x00c0u
#define RB_DCIO_SEG2                 0x34c0u

/* Relative dword range the project treats as an RDPCS wedge hazard. */
#define RB_DCIO_WEDGE_LO             0x2928u
#define RB_DCIO_WEDGE_HI             0x2d8eu

#define RB_DCIO_DW_INVALID           0xffffffffu

/* Every register the survey reads, in publish order. */
enum rb_dcio_reg {
    RB_DCIO_REG_SOFT_RESET = 0,   /* DCIO_SOFT_RESET          BASE 2 */
    RB_DCIO_REG_GATE2,            /* DCCG_GATE_DISABLE_CNTL2  BASE 1 */
    RB_DCIO_REG_GATE4,            /* DCCG_GATE_DISABLE_CNTL4  BASE 1 */
    RB_DCIO_REG_PERFMON2,         /* DCCG_PERFMON_CNTL2       BASE 1 */
    RB_DCIO_REG_SYMCLK32_SE,      /* SYMCLK32_SE_CNTL         BASE 1 */
    RB_DCIO_REG_PHYA_SYMCLK,      /* PHYASYMCLK_CLOCK_CNTL    BASE 2 */
    RB_DCIO_REG_PHYB_SYMCLK,      /* PHYBSYMCLK_CLOCK_CNTL    BASE 2 */
    RB_DCIO_REG_PHYC_SYMCLK,      /* PHYCSYMCLK_CLOCK_CNTL    BASE 2 */
    RB_DCIO_REG_PHYD_SYMCLK,      /* PHYDSYMCLK_CLOCK_CNTL    BASE 2 */
    RB_DCIO_REG_PHYE_SYMCLK,      /* PHYESYMCLK_CLOCK_CNTL    BASE 2 */
    RB_DCIO_REG_COUNT
};

/* BASE_IDX of a register, or 0 for a value that names no register. */
static inline uint32_t rb_dcio_base_idx(unsigned r)
{
    switch (r) {
    case RB_DCIO_REG_SOFT_RESET:  return 2u;
    case RB_DCIO_REG_GATE2:       return 1u;
    case RB_DCIO_REG_GATE4:       return 1u;
    case RB_DCIO_REG_PERFMON2:    return 1u;
    case RB_DCIO_REG_SYMCLK32_SE: return 1u;
    case RB_DCIO_REG_PHYA_SYMCLK:
    case RB_DCIO_REG_PHYB_SYMCLK:
    case RB_DCIO_REG_PHYC_SYMCLK:
    case RB_DCIO_REG_PHYD_SYMCLK:
    case RB_DCIO_REG_PHYE_SYMCLK: return 2u;
    default:                      return 0u;
    }
}

/* The DMU segment a BASE_IDX names on this chip. 0 for any other index, so a
 * caller that passes 3 gets a refusal, not the seg2 base. */
static inline uint32_t rb_dcio_seg(uint32_t base_idx)
{
    if (base_idx == 1u) { return RB_DCIO_SEG1; }
    if (base_idx == 2u) { return RB_DCIO_SEG2; }
    return 0u;
}

/* The relative dword of a register, from dcn_3_1_2_offset.h. INVALID for a
 * value that names no register. */
static inline uint32_t rb_dcio_rel_dw(unsigned r)
{
    switch (r) {
    case RB_DCIO_REG_SOFT_RESET:  return 0x289eu;
    case RB_DCIO_REG_GATE2:       return 0x007cu;
    case RB_DCIO_REG_GATE4:       return 0x0049u;
    case RB_DCIO_REG_PERFMON2:    return 0x004eu;
    case RB_DCIO_REG_SYMCLK32_SE: return 0x0065u;
    case RB_DCIO_REG_PHYA_SYMCLK: return 0x0052u;
    case RB_DCIO_REG_PHYB_SYMCLK: return 0x0053u;
    case RB_DCIO_REG_PHYC_SYMCLK: return 0x0054u;
    case RB_DCIO_REG_PHYD_SYMCLK: return 0x0055u;
    case RB_DCIO_REG_PHYE_SYMCLK: return 0x0056u;
    default:                      return RB_DCIO_DW_INVALID;
    }
}

/* Is a RELATIVE dword one this survey may read? Refuses dword 0 (the first
 * word of a segment is another block entirely, rule 19), and everything in
 * the RDPCS wedge range. */
static inline int rb_dcio_dw_ok(uint32_t rel)
{
    if (rel == 0u) { return 0; }
    if (rel >= RB_DCIO_WEDGE_LO && rel <= RB_DCIO_WEDGE_HI) { return 0; }
    return 1;
}

/* The ABSOLUTE dword of a register (segment + relative), or INVALID when the
 * register is unknown or its relative dword is refused. The caller indexes
 * the aperture with this and nothing else. */
static inline uint32_t rb_dcio_abs_dw(unsigned r)
{
    const uint32_t rel = rb_dcio_rel_dw(r);
    const uint32_t seg = rb_dcio_seg(rb_dcio_base_idx(r));

    if (rel == RB_DCIO_DW_INVALID || seg == 0u) { return RB_DCIO_DW_INVALID; }
    if (!rb_dcio_dw_ok(rel)) { return RB_DCIO_DW_INVALID; }
    return seg + rel;
}

/* The highest ABSOLUTE dword of the registers at one BASE_IDX, for the
 * aperture bound. 0 when no register has that index. */
static inline uint32_t rb_dcio_group_max(uint32_t base_idx)
{
    uint32_t best = 0u;
    unsigned r;

    for (r = 0; r < RB_DCIO_REG_COUNT; r++) {
        const uint32_t abs = rb_dcio_abs_dw(r);
        if (abs == RB_DCIO_DW_INVALID) { continue; }
        if (rb_dcio_base_idx(r) != base_idx) { continue; }
        if (abs > best) { best = abs; }
    }
    return best;
}

/* Does an aperture of `length` bytes cover every register at this BASE_IDX?
 * An assertion about the MAPPING (rule 19), never evidence the base is right.
 * It is kept out of the hubp bound for the reason 2C0 gave: an opt-in read
 * must never refuse hubpSetup(). */
static inline int rb_dcio_group_fits(uint32_t base_idx, uint64_t length)
{
    const uint32_t m = rb_dcio_group_max(base_idx);

    if (m == 0u) { return 0; }
    return length >= ((uint64_t)m + 1u) * 4u;
}

/* ---------------------------------------------------- DCIO_SOFT_RESET bits
 *
 * sh_mask, from dcn_3_1_2_sh_mask.h (verified dword-for-dword by the 3ext-n
 * script). Only the UNIPHY reset bits are decoded. DSYNC and PWRSEQ are not
 * named by the survey, and the reserved bits are refused, not ignored. */
#define RB_DCIO_RST_PHY_COUNT        7u     /* A..G, in the order below */

#define RB_DCIO_RST_RESERVED_MASK    0xFFFCC000u   /* bits 14,15 and 18..31 */

/* The return codes of rb_dcio_rst_held(). 2 is a REFUSAL, never a reading:
 * an unreadable word, a reserved bit set, or a PHY that names no reset bit. */
#define RB_DCIO_RST_RELEASED         0u
#define RB_DCIO_RST_HELD             1u
#define RB_DCIO_RST_REFUSED          2u

static inline uint32_t rb_dcio_rst_mask(unsigned phy)
{
    switch (phy) {
    case 0: return 0x00000001u;   /* UNIPHYA_SOFT_RESET */
    case 1: return 0x00000004u;   /* UNIPHYB_SOFT_RESET */
    case 2: return 0x00000010u;   /* UNIPHYC_SOFT_RESET */
    case 3: return 0x00000040u;   /* UNIPHYD_SOFT_RESET */
    case 4: return 0x00000100u;   /* UNIPHYE_SOFT_RESET */
    case 5: return 0x00000400u;   /* UNIPHYF_SOFT_RESET */
    case 6: return 0x00001000u;   /* UNIPHYG_SOFT_RESET */
    default: return 0u;
    }
}

/* Is the word one this register could have produced? All-ones is the value an
 * unreadable aperture returns (rule 14, rule 19), and the reserved bits are
 * zero on every word the sh_mask names. */
static inline int rb_dcio_rst_word_ok(uint32_t w)
{
    if (w == 0xFFFFFFFFu) { return 0; }
    if ((w & RB_DCIO_RST_RESERVED_MASK) != 0u) { return 0; }
    return 1;
}

/* 1 when UNIPHY(phy)_SOFT_RESET is set in w, 0 when it is clear, and
 * RB_DCIO_RST_REFUSED when the word or the PHY cannot be read as this
 * register. The meaning of "set" is by NAME ONLY (see the header). */
static inline uint32_t rb_dcio_rst_held(uint32_t w, unsigned phy)
{
    const uint32_t m = rb_dcio_rst_mask(phy);

    if (m == 0u) { return RB_DCIO_RST_REFUSED; }
    if (!rb_dcio_rst_word_ok(w)) { return RB_DCIO_RST_REFUSED; }
    return (w & m) != 0u ? RB_DCIO_RST_HELD : RB_DCIO_RST_RELEASED;
}

/* ---------------------------------------------------- the live-panel control
 *
 * RBFBDcioOk. The live panel is UNIPHY A and its PHYASYMCLK control is the
 * positive control for the whole survey: 1 only when the sample ran AND that
 * word is neither zero nor all-ones. Anything else is 0, so a dead aperture
 * is never mistaken for data (rule 14, rule 19). */
static inline int rb_dcio_ok(int sampled, uint32_t phya_symclk)
{
    if (!sampled) { return 0; }
    if (phya_symclk == 0u || phya_symclk == 0xFFFFFFFFu) { return 0; }
    return 1;
}

/* RBFBDcioSampled: the pass ran for at least one BASE_IDX. A run that read
 * neither group published nothing and must say so. */
static inline int rb_dcio_sampled(int read1, int read2)
{
    return (read1 != 0 || read2 != 0) ? 1 : 0;
}

#endif /* RB_DCIO_H */
