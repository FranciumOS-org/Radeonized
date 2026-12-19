/* rb_dalpg.h - 3bnd-bt: -rbgpudalpg. Pure logic, shared by the plugin and
 * hosttest (tools/hosttest/dalpg_test.c).
 *
 * Apple's DAL is DCN 3.0.2: pipe n has HUBP power on DOMAIN 2n and DPP power on
 * DOMAIN 2n+1. The chip is DCN 3.1.2: one DOMAIN n per pipe n. So for pipe 1 the
 * DAL writes its HUBP1 power to DOMAIN2 and its DPP1 power to DOMAIN3, and its
 * DPP0 power to DOMAIN1, which on the chip is pipe 1's gate. Boot 714: the DAL's
 * DOMAIN1_PG_CONFIG write (0x100) gates chip pipe 1, so HUBP1 and DPP1
 * programming is lost.
 *
 * Offsets (segment 2, base 0x34c0, BASE_IDX 2; third_party/linux-ref/):
 *   DOMAIN0..3 PG_CONFIG / PG_STATUS are dwords 0x3540..0x3547 in BOTH layouts
 *   DC_IP_REQUEST_CNTL: DAL 3.0.2 0x3572 (offset 0xb2), chip 3.1.2 0x3553 (offset 0x93)
 *
 * The map, and nothing else:
 *   DAL DOMAIN2_PG_CONFIG 0x3544  -> chip IP_REQUEST 1, chip DOMAIN1_PG_CONFIG
 *                                    (0x3542) = the DAL value, chip IP_REQUEST 0
 *   DAL DOMAIN1_PG_CONFIG 0x3542  -> dropped (the DPP0 gate that hit pipe 1)
 *   DAL DOMAIN3_PG_CONFIG 0x3546  -> dropped (the DPP1 gate; chip DOMAIN1 covers it)
 *   DAL DOMAIN2_PG_STATUS 0x3545  -> read chip DOMAIN1_PG_STATUS (0x3543)
 *   DAL DOMAIN3_PG_STATUS 0x3547  -> read chip DOMAIN1_PG_STATUS (0x3543)
 * DOMAIN0 (the internal panel, dwords 0x3540/0x3541) is never a target. DAL's
 * own DC_IP_REQUEST writes (0x3572) are not a target either: they stay dropped,
 * and the IP request is driven only by the sequence above.
 *
 * The hook never blocks. It decides, the caller does the writes through the
 * original writer, and counters are plain integers the plugin stages for the
 * diag (rule: hooks only stage). Byte-addressed DAL writes are encoded as
 * dword * 4; misaligned byte addresses are never targets.
 */
#ifndef RB_DALPG_H
#define RB_DALPG_H

#include <stdint.h>

#define RB_DALPG_D1_CFG      0x3542u   /* DAL DOMAIN1_PG_CONFIG: dropped */
#define RB_DALPG_D2_CFG      0x3544u   /* DAL DOMAIN2_PG_CONFIG: mapped */
#define RB_DALPG_D3_CFG      0x3546u   /* DAL DOMAIN3_PG_CONFIG: dropped */
#define RB_DALPG_D2_STA      0x3545u   /* DAL DOMAIN2_PG_STATUS: read redirected */
#define RB_DALPG_D3_STA      0x3547u   /* DAL DOMAIN3_PG_STATUS: read redirected */
#define RB_DALPG_CHIP_D1_CFG 0x3542u   /* chip DOMAIN1_PG_CONFIG (pipe 1 gate) */
#define RB_DALPG_CHIP_D1_STA 0x3543u   /* chip DOMAIN1_PG_STATUS */
#define RB_DALPG_IPREQ       0x3553u   /* chip DC_IP_REQUEST_CNTL */

enum { RB_DALPG_PASS = 0, RB_DALPG_MAP = 1, RB_DALPG_DROP = 2 };

typedef struct {
    uint32_t armed;      /* 1 when -rbgpudalpg is in effect */
    uint32_t seen;       /* DAL writes to a PG target dword */
    uint32_t mapped;     /* DOMAIN2 config writes run as the IP-request sequence */
    uint32_t dropped;    /* DOMAIN1 / DOMAIN3 config writes */
    uint32_t redir;      /* DOMAIN2 / DOMAIN3 status reads redirected */
    uint32_t last_reg;   /* DAL dword of the last PG target seen */
    uint32_t last_val;   /* value of the last PG config write */
} rb_dalpg_t;

/* The dword a DAL access goes to. byte_enc is 1 for byte-addressed access. */
static inline uint32_t rb_dalpg_dword(uint32_t reg, int byte_enc)
{
    if (!byte_enc)
        return reg;
    if ((reg & 3u) != 0u)
        return 0xffffffffu;
    return reg >> 2;
}

/* The address to hand the original accessor, in the DAL's encoding. */
static inline uint32_t rb_dalpg_addr(uint32_t dw, int byte_enc)
{
    return byte_enc ? (dw << 2) : dw;
}

static inline int rb_dalpg_is_wr_target(uint32_t dw)
{
    return dw == RB_DALPG_D1_CFG || dw == RB_DALPG_D2_CFG || dw == RB_DALPG_D3_CFG;
}

static inline int rb_dalpg_is_rd_target(uint32_t dw)
{
    return dw == RB_DALPG_D2_STA || dw == RB_DALPG_D3_STA;
}

/* The verdict for a DAL write of `val` to dword `dw`. MAP means: the caller
 * writes IPREQ=1, chip DOMAIN1 = val, IPREQ=0 through the original writer and
 * does not pass the DAL's own write on. DROP means: the DAL's write is consumed.
 * Disarmed, or any other dword: PASS, and nothing is counted. */
static inline int rb_dalpg_wr(rb_dalpg_t *st, uint32_t dw, uint32_t val)
{
    if (!st || st->armed == 0u || !rb_dalpg_is_wr_target(dw))
        return RB_DALPG_PASS;
    st->seen++;
    st->last_reg = dw;
    st->last_val = val;
    if (dw == RB_DALPG_D2_CFG) {
        st->mapped++;
        return RB_DALPG_MAP;
    }
    st->dropped++;
    return RB_DALPG_DROP;
}

/* The dword a DAL status read reads. Disarmed, or any other dword: unchanged. */
static inline uint32_t rb_dalpg_rd(rb_dalpg_t *st, uint32_t dw)
{
    if (!st || st->armed == 0u || !rb_dalpg_is_rd_target(dw))
        return dw;
    st->redir++;
    st->last_reg = dw;
    return RB_DALPG_CHIP_D1_STA;
}

#endif /* RB_DALPG_H */
