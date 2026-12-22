/* rb_portpick.h - which port is the external display on?
 *
 * Reads the VBIOS display object table and two HPD masks, and names one
 * DisplayPort port on PHY B..E or refuses. Pure: no register access, no
 * allocation, no libc beyond stdint. It never guesses: anything it cannot
 * establish is a distinct refusal and *out is left untouched.
 *
 * Layouts (Linux atomfirmware.h and ObjectID.h; same walk as
 * tools/re/vbios_dispobj.py):
 *   atom_rom_header_v2_2           masterdatatable_offset at +0x20
 *   atom_master_data_table_v2_1    displayobjectinfo is list entry 22
 *   display_object_info_table_v1_4 8-byte head, then 16 bytes per path
 *   atom_display_object_path_v2    +0 connector objid, +2 connector records,
 *                                  +4 encoder objid, +8 encoder records
 *   records                        {type, size, ...}; offsets count from the
 *                                  table; type 0xFF or size 0 ends a chain
 *   objid                          id 7:0, enum 11:8, type 15:12
 *
 * PHY letter comes from (encoder id, enum), HPD instance is the HPD record's
 * pin_id - 1, AUX instance is the low nibble of the I2C record's i2c_id.
 * Where a chain holds two records of one type the first counts, as in Linux.
 *
 * Only connector id DISPLAYPORT (0x13) is a candidate. The USB-C ports on the
 * FA507NU are listed that way, with USB_C_TYPE in the encoder caps. Connector
 * id USBC (0x17) has not been seen here and is not picked.
 */
#ifndef RB_PORTPICK_H
#define RB_PORTPICK_H

#include <stdint.h>
#include "rb_atombios.h"

#define RB_PORTPICK_OK            0u
#define RB_PORTPICK_E_ARG         1u  /* no bios or no out                    */
#define RB_PORTPICK_E_BIOS        2u  /* not a little-endian ATOM option ROM  */
#define RB_PORTPICK_E_TABLE       3u  /* object table absent or out of bounds */
#define RB_PORTPICK_E_REV         4u  /* object table is not v1.4             */
#define RB_PORTPICK_E_RECORD      5u  /* bad record chain, or no HPD/I2C one  */
#define RB_PORTPICK_E_EDP_COUNT   6u  /* not exactly one eDP                  */
#define RB_PORTPICK_E_EDP_WIRING  7u  /* eDP not on PHY A / HPD0 / AUX0       */
#define RB_PORTPICK_E_DP_WIRING   8u  /* DP port: HPD/AUX not 1..4, or shared */
#define RB_PORTPICK_E_FORCED      9u  /* forced port is not a listed DP port  */
#define RB_PORTPICK_E_NO_SINK    10u  /* no DP port has HPD enabled + sensed  */
#define RB_PORTPICK_E_MANY_SINKS 11u  /* more than one does                   */

typedef struct {
    uint32_t port;      /* 0-based instance: 1=PHY B .. 4=PHY E              */
    uint32_t aux, hpd;  /* from the connector's I2C and HPD records          */
    uint32_t usbc;      /* encoder caps say USB-C                            */
    uint32_t dp_mask;   /* bit n set: DP port n is listed                    */
} rb_portpick_t;

static inline uint32_t rb_portpick_u16(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8);
}

/* n bytes at off lie inside len. Subtractive, so it cannot wrap. */
static inline int rb_portpick_in(uint32_t len, uint32_t off, uint32_t n)
{
    return off <= len && len - off >= n;
}

/* First record of `type` in the chain at table + rel. *at is its offset, or 0
 * if the chain has none (rel 0 = no chain). Returns 0 if the chain leaves the
 * buffer or holds a record shorter than its own header, or the wanted record
 * is shorter than `min`. */
static inline int rb_portpick_record(const uint8_t *b, uint32_t len,
                                     uint32_t table, uint32_t rel,
                                     uint32_t type, uint32_t min, uint32_t *at)
{
    uint32_t off = table + rel;

    *at = 0;
    if (rel == 0) { return 1; }
    for (;;) {
        uint32_t t, n;
        if (!rb_portpick_in(len, off, 1u)) { return 0; }
        t = b[off];
        if (t == 0xFFu) { return 1; }
        if (!rb_portpick_in(len, off, 2u)) { return 0; }
        n = b[off + 1];
        if (n == 0) { return 1; }
        if (n < 2u || !rb_portpick_in(len, off, n)) { return 0; }
        if (t == type) {
            if (n < min) { return 0; }
            *at = off;
            return 1;
        }
        off += n;
    }
}

/* PHY index 0=A .. 6=G for a UNIPHY encoder objid, or 0xFF. */
static inline uint32_t rb_portpick_phy(uint32_t objid)
{
    uint32_t id = objid & 0xFFu, en = (objid >> 8) & 0xFu;

    if (((objid >> 12) & 0xFu) != 2u) { return 0xFFu; }   /* not an encoder */
    if (en != 1u && en != 2u)         { return 0xFFu; }
    if (id == 0x1Eu) { return en - 1u; }                  /* UNIPHY:  A, B  */
    if (id == 0x20u) { return en + 1u; }                  /* UNIPHY1: C, D  */
    if (id == 0x21u) { return en + 3u; }                  /* UNIPHY2: E, F  */
    if (id == 0x25u && en == 1u) { return 6u; }           /* UNIPHY3: G     */
    return 0xFFu;
}

/* hpd masks: bit n = HPD instance n (bit 0 is the panel's).
 * forced_port: -1 = pick by HPD; otherwise that DP port, sense not required. */
static inline uint32_t rb_portpick(const uint8_t *bios, uint32_t len,
                                   uint32_t hpd_sense_mask,
                                   uint32_t hpd_enabled_mask,
                                   int forced_port, rb_portpick_t *out)
{
    struct rb_atombios_info info;
    uint32_t mdt, doi, size, n_path, i;
    uint32_t n_edp = 0, edp_ok = 0;
    uint32_t dp_mask = 0, aux_used = 0, hpd_used = 0, usbc_mask = 0;
    uint32_t aux_of[5] = { 0, 0, 0, 0, 0 };
    uint32_t hpd_of[5] = { 0, 0, 0, 0, 0 };
    uint32_t live, pick = 0, n_live = 0;

    if (!bios || !out) { return RB_PORTPICK_E_ARG; }
    if (rb_atombios_check(bios, len, &info) != RB_ATOMBIOS_OK || info.mota) {
        return RB_PORTPICK_E_BIOS;
    }

    if (!rb_portpick_in(len, info.hdr_start, 0x22u)) { return RB_PORTPICK_E_TABLE; }
    mdt = rb_portpick_u16(bios + info.hdr_start + 0x20u);
    /* 4-byte header + 23 entries, the last being displayobjectinfo */
    if (mdt == 0 || !rb_portpick_in(len, mdt, 4u + 23u * 2u)) {
        return RB_PORTPICK_E_TABLE;
    }
    if (rb_portpick_u16(bios + mdt) < 4u + 23u * 2u) { return RB_PORTPICK_E_TABLE; }
    doi = rb_portpick_u16(bios + mdt + 4u + 22u * 2u);
    if (doi == 0 || !rb_portpick_in(len, doi, 8u)) { return RB_PORTPICK_E_TABLE; }
    if (bios[doi + 2] != 1u || bios[doi + 3] != 4u) { return RB_PORTPICK_E_REV; }
    size   = rb_portpick_u16(bios + doi);
    n_path = bios[doi + 6];
    if (size < 8u + n_path * 16u || !rb_portpick_in(len, doi, size)) {
        return RB_PORTPICK_E_TABLE;
    }

    for (i = 0; i < n_path; i++) {
        const uint8_t *p = bios + doi + 8u + i * 16u;
        uint32_t conn = rb_portpick_u16(p);
        uint32_t cid = conn & 0xFFu;
        uint32_t phy, hrec, irec, crec, hpd, aux;
        int edp, dp;

        if (((conn >> 12) & 0xFu) != 3u) { continue; }     /* not a connector */
        edp = cid == 0x14u;
        phy = rb_portpick_phy(rb_portpick_u16(p + 4));
        dp  = cid == 0x13u && phy >= 1u && phy <= 4u;
        if (!edp && !dp) { continue; }

        if (!rb_portpick_record(bios, len, doi, rb_portpick_u16(p + 2),
                                2u /* HPD_INT */, 4u, &hrec) ||
            !rb_portpick_record(bios, len, doi, rb_portpick_u16(p + 2),
                                1u /* I2C */, 4u, &irec) ||
            !hrec || !irec) {
            return RB_PORTPICK_E_RECORD;
        }
        hpd = (uint32_t)bios[hrec + 2] - 1u;   /* pin_id 0 wraps: refused below */
        aux = (uint32_t)bios[irec + 2] & 0xFu;

        if (edp) {
            n_edp++;
            edp_ok = phy == 0u && hpd == 0u && aux == 0u;
            continue;
        }

        if (hpd < 1u || hpd > 4u || aux < 1u || aux > 4u) {
            return RB_PORTPICK_E_DP_WIRING;
        }
        if ((dp_mask & (1u << phy)) || (hpd_used & (1u << hpd)) ||
            (aux_used & (1u << aux))) {
            return RB_PORTPICK_E_DP_WIRING;
        }
        dp_mask  |= 1u << phy;
        hpd_used |= 1u << hpd;
        aux_used |= 1u << aux;
        hpd_of[phy] = hpd;
        aux_of[phy] = aux;

        if (!rb_portpick_record(bios, len, doi, rb_portpick_u16(p + 8),
                                20u /* ENCODER_CAP */, 6u, &crec)) {
            return RB_PORTPICK_E_RECORD;
        }
        if (crec && (rb_portpick_u16(bios + crec + 2) & 0x100u)) {
            usbc_mask |= 1u << phy;
        }
    }

    if (n_edp != 1u) { return RB_PORTPICK_E_EDP_COUNT; }
    if (!edp_ok)     { return RB_PORTPICK_E_EDP_WIRING; }

    if (forced_port != -1) {
        if (forced_port < 1 || forced_port > 4 ||
            !(dp_mask & (1u << forced_port))) {
            return RB_PORTPICK_E_FORCED;
        }
        pick = (uint32_t)forced_port;
    } else {
        live = hpd_sense_mask & hpd_enabled_mask;
        for (i = 1; i <= 4u; i++) {
            if ((dp_mask & (1u << i)) && (live & (1u << hpd_of[i]))) {
                pick = i;
                n_live++;
            }
        }
        if (n_live == 0) { return RB_PORTPICK_E_NO_SINK; }
        if (n_live > 1u) { return RB_PORTPICK_E_MANY_SINKS; }
    }

    out->port    = pick;
    out->aux     = aux_of[pick];
    out->hpd     = hpd_of[pick];
    out->usbc    = (usbc_mask >> pick) & 1u;
    out->dp_mask = dp_mask;
    return RB_PORTPICK_OK;
}

#endif /* RB_PORTPICK_H */
