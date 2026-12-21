/* SPDX-License-Identifier: MIT */
/* rb_pipetry.h - 3bnd-fe: one-shot NVRAM flag rbgpu-pipetry.
 *
 * Pure freestanding C shared between the plugin and hosttest.
 * Arms -rbgpuagdcext and -rbgpuextflip for a single boot, forces the
 * pipe-1 follower (-rbgpufollow) OFF so it does not fight Apple's flips,
 * and formats compact 2 s progress notes for NVRAM `rbgpu-pipetry-log`.
 */
#ifndef RB_PIPETRY_H
#define RB_PIPETRY_H

#include <stdint.h>

#define RB_PIPETRY_VAR        "rbgpu-pipetry"
#define RB_PIPETRY_LOG_VAR    "rbgpu-pipetry-log"
#define RB_PIPETRY_PERIOD_MS  2000u
#define RB_PIPETRY_MAX_NOTES  45u /* n=0 at arm, then 1..44 every 2 s (~90 s cap) */

enum rb_pipetry_why {
    RB_PIPETRY_ON        = 0u, /* armed and consumed to "0"                 */
    RB_PIPETRY_STOCK     = 1u, /* stock boot: refused, NVRAM untouched      */
    RB_PIPETRY_NOOPT     = 2u, /* /options unreachable (os_why=1)           */
    RB_PIPETRY_ABSENT    = 3u, /* variable absent (os_why=2)                */
    RB_PIPETRY_ZERO      = 4u, /* variable is literal "0" (os_why=3)        */
    RB_PIPETRY_CLEARFAIL = 5u, /* clear failed or unexpected (fail closed)  */
    RB_PIPETRY_UNDECIDED = 6u  /* peer has not run yet                      */
};

/* Decide whether rbgpu-pipetry is armed for this boot. Fails closed. */
static inline uint32_t rb_pipetry_decide(int stock, int consumed, uint32_t os_why) {
    if (stock != 0) return RB_PIPETRY_STOCK;
    if (consumed != 0 && os_why == 0u) return RB_PIPETRY_ON;
    switch (os_why) {
    case 1u: return RB_PIPETRY_NOOPT;
    case 2u: return RB_PIPETRY_ABSENT;
    case 3u: return RB_PIPETRY_ZERO;
    default: return RB_PIPETRY_CLEARFAIL;
    }
}

static inline int rb_pipetry_agdcext(int boot_arg, int pipetry_on) {
    return (boot_arg != 0 || pipetry_on != 0) ? 1 : 0;
}

static inline int rb_pipetry_extflip(int boot_arg, int pipetry_on) {
    return (boot_arg != 0 || pipetry_on != 0) ? 1 : 0;
}

static inline int rb_pipetry_follow(int follow_want, int pipetry_on) {
    if (pipetry_on != 0) return 0;
    return (follow_want != 0) ? 1 : 0;
}

static inline int rb_pipetry_note_budget(uint32_t seq) {
    return (seq < RB_PIPETRY_MAX_NOTES) ? 1 : 0;
}

struct rb_pipetry_snap {
    uint32_t seq;
    uint32_t ms;
    uint32_t gate;
    uint32_t stage;
    uint32_t step;
    uint32_t peer_stage;
    uint32_t agdc_ext_on;
    uint32_t agdc_count;
    uint32_t agdc_cap;
    uint32_t agdc_req;
    uint32_t ext_armed;
    uint32_t ext_why;
    uint32_t ext_routed;
    uint32_t ext_sig_ok;
    uint32_t ext_tick;
    uint32_t ext_calls;
    uint32_t ext_ready;
    uint32_t ext_held;
    uint32_t ext_done;
    uint32_t ext_vbl;
    uint32_t ext_panel;
    uint32_t ext_stall;
    uint32_t fo_want;
    uint32_t fo_routed;
    uint32_t p1_stage;
    uint32_t hubp1_lo;
    uint32_t fb_probe_calls;
    uint32_t fb_probe_fbs;
    uint32_t ext_pres_routed;
    uint32_t ext_pres_seen;
    uint32_t ext_pres_deq;
    uint32_t ext_pres_busy;
};

static inline int rb_pt_putc(char *buf, uint32_t cap, uint32_t *pos, char c) {
    if (*pos + 1u >= cap) return 0;
    buf[*pos] = c;
    (*pos)++;
    return 1;
}

static inline int rb_pt_puts(char *buf, uint32_t cap, uint32_t *pos, const char *s) {
    while (*s != '\0') {
        if (!rb_pt_putc(buf, cap, pos, *s++)) return 0;
    }
    return 1;
}

static inline int rb_pt_putu(char *buf, uint32_t cap, uint32_t *pos, uint32_t v) {
    char tmp[10];
    uint32_t n = 0u;
    if (v == 0u) return rb_pt_putc(buf, cap, pos, '0');
    while (v != 0u) {
        tmp[n++] = (char)('0' + (v % 10u));
        v /= 10u;
    }
    while (n > 0u) {
        if (!rb_pt_putc(buf, cap, pos, tmp[--n])) return 0;
    }
    return 1;
}

static inline int rb_pt_putx(char *buf, uint32_t cap, uint32_t *pos, uint32_t v) {
    static const char hex[] = "0123456789abcdef";
    char tmp[8];
    uint32_t n = 0u;
    if (v == 0u) return rb_pt_putc(buf, cap, pos, '0');
    while (v != 0u) {
        tmp[n++] = hex[v & 0xfu];
        v >>= 4u;
    }
    while (n > 0u) {
        if (!rb_pt_putc(buf, cap, pos, tmp[--n])) return 0;
    }
    return 1;
}

/* Formats one compact progress line into buf (NUL-terminated).
 * Returns length written (> 0, < cap) on success, or 0 on NULL/overflow.
 * On overflow, buf[0] is cleared to '\0' (never silently truncates). */
static inline uint32_t rb_pipetry_format(const struct rb_pipetry_snap *s,
                                         char *buf, uint32_t cap) {
    uint32_t p = 0u;
    if (!s || !buf || cap < 2u) {
        if (buf && cap > 0u) buf[0] = '\0';
        return 0u;
    }
    if (!rb_pt_puts(buf, cap, &p, "n=")      || !rb_pt_putu(buf, cap, &p, s->seq)         ||
        !rb_pt_puts(buf, cap, &p, " t=")     || !rb_pt_putu(buf, cap, &p, s->ms)          ||
        !rb_pt_puts(buf, cap, &p, " g=")     || !rb_pt_putu(buf, cap, &p, s->gate)        ||
        !rb_pt_puts(buf, cap, &p, " st=")    || !rb_pt_putu(buf, cap, &p, s->stage)       ||
        !rb_pt_putc(buf, cap, &p, '/')       || !rb_pt_putu(buf, cap, &p, s->step)        ||
        !rb_pt_putc(buf, cap, &p, '/')       || !rb_pt_putx(buf, cap, &p, s->peer_stage)  ||
        !rb_pt_puts(buf, cap, &p, " a=")     || !rb_pt_putu(buf, cap, &p, s->agdc_ext_on) ||
        !rb_pt_putc(buf, cap, &p, '/')       || !rb_pt_putu(buf, cap, &p, s->agdc_count)  ||
        !rb_pt_putc(buf, cap, &p, '/')       || !rb_pt_putu(buf, cap, &p, s->agdc_cap)    ||
        !rb_pt_putc(buf, cap, &p, '/')       || !rb_pt_putu(buf, cap, &p, s->agdc_req)    ||
        !rb_pt_puts(buf, cap, &p, " e=")     || !rb_pt_putu(buf, cap, &p, s->ext_armed)   ||
        !rb_pt_putc(buf, cap, &p, '/')       || !rb_pt_putu(buf, cap, &p, s->ext_why)     ||
        !rb_pt_putc(buf, cap, &p, '/')       || !rb_pt_putu(buf, cap, &p, s->ext_routed)  ||
        !rb_pt_putc(buf, cap, &p, '/')       || !rb_pt_putu(buf, cap, &p, s->ext_sig_ok)  ||
        !rb_pt_puts(buf, cap, &p, " tk=")    || !rb_pt_putu(buf, cap, &p, s->ext_tick)    ||
        !rb_pt_puts(buf, cap, &p, " c=")     || !rb_pt_putu(buf, cap, &p, s->ext_calls)   ||
        !rb_pt_puts(buf, cap, &p, " r=")     || !rb_pt_putu(buf, cap, &p, s->ext_ready)   ||
        !rb_pt_puts(buf, cap, &p, " h=")     || !rb_pt_putu(buf, cap, &p, s->ext_held)    ||
        !rb_pt_puts(buf, cap, &p, " d=")     || !rb_pt_putu(buf, cap, &p, s->ext_done)    ||
        !rb_pt_puts(buf, cap, &p, " v=")     || !rb_pt_putu(buf, cap, &p, s->ext_vbl)     ||
        !rb_pt_puts(buf, cap, &p, " p=")     || !rb_pt_putu(buf, cap, &p, s->ext_panel)   ||
        !rb_pt_puts(buf, cap, &p, " sd=")    || !rb_pt_putu(buf, cap, &p, s->ext_stall)   ||
        !rb_pt_puts(buf, cap, &p, " fo=")    || !rb_pt_putu(buf, cap, &p, s->fo_want)     ||
        !rb_pt_putc(buf, cap, &p, '/')       || !rb_pt_putu(buf, cap, &p, s->fo_routed)   ||
        !rb_pt_puts(buf, cap, &p, " p1=")    || !rb_pt_putu(buf, cap, &p, s->p1_stage)    ||
        !rb_pt_puts(buf, cap, &p, " h1=")    || !rb_pt_putx(buf, cap, &p, s->hubp1_lo)    ||
        !rb_pt_puts(buf, cap, &p, " fb=")    || !rb_pt_putu(buf, cap, &p, s->fb_probe_calls) ||
        !rb_pt_putc(buf, cap, &p, '/')       || !rb_pt_putu(buf, cap, &p, s->fb_probe_fbs) ||
        !rb_pt_puts(buf, cap, &p, " pr=")    || !rb_pt_putu(buf, cap, &p, s->ext_pres_routed) ||
        !rb_pt_putc(buf, cap, &p, '/')       || !rb_pt_putu(buf, cap, &p, s->ext_pres_seen) ||
        !rb_pt_putc(buf, cap, &p, '/')       || !rb_pt_putu(buf, cap, &p, s->ext_pres_deq) ||
        !rb_pt_putc(buf, cap, &p, '/')       || !rb_pt_putu(buf, cap, &p, s->ext_pres_busy)) {
        buf[0] = '\0';
        return 0u;
    }
    buf[p] = '\0';
    return p;
}

#endif /* RB_PIPETRY_H */
