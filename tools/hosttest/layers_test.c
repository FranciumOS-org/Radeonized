/* layers_test.c: 3bnd-ey - RBLayers, the read-only recorder of every IOSurface resource, pure
 * logic (src/common/rb_layers.h, and rb_fo_addr_of in rb_follow.h).
 *
 * Each guard has a case in which that guard is the only one that matters, so a break of that guard
 * flips exactly that case (rule 48). Every refusal reason is counted, and each count is checked
 * exactly. The address values are the 3bnd-dp measurements: segment 0xf4_10385000, carve-out
 * high 0xf4, pipe 0 range below 0x20000000. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "../../src/common/rb_layers.h"

#define LY_VT 0xfffffff000000100ull   /* a vtable pointer (kernel address shape) */

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL layers: %s\n", what); fails++; }
}

static void fresh(struct rb_ly_ent *r, struct rb_ly_stat *st, uint64_t *seq) {
    memset(r, 0, sizeof(struct rb_ly_ent) * RB_LY_N);
    memset(st, 0, sizeof(*st));
    *seq = 0u;
}

/* One staged call at pointer res, with a row pitch of exactly w * 4. */
static uint32_t stg(struct rb_ly_ent *r, struct rb_ly_stat *st, uint64_t *seq, uint64_t res,
                    uint64_t w, uint64_t h, uint32_t fmt) {
    return rb_layers_stage(r, RB_LY_N, st, seq, res, LY_VT, w, h, w * RB_PIPE1_BPP, fmt);
}

static uint32_t total(const struct rb_ly_stat *st) {
    return st->refused[RB_LY_REF_RES] + st->refused[RB_LY_REF_SIZE] + st->refused[RB_LY_REF_FMT] +
           st->refused[RB_LY_REF_PITCH];
}

static void case_bounds(void) {
    struct rb_ly_ent r[RB_LY_N];
    struct rb_ly_stat st;
    uint64_t seq = 0u;
    uint32_t out[RB_LY_BLOB_DW], lo = 7u, hi = 7u, idx[RB_LY_TOP];
    fresh(r, &st, &seq);
    /* bad arguments: nothing is counted, nothing is written, the return is n (or 0) */
    ck(rb_layers_stage(NULL, RB_LY_N, &st, &seq, 0x1000u, LY_VT, 400u, 300u, 1600u, RB_FO_PIXFMT_BGRA) == RB_LY_N
       && st.seen == 0u, "bounds: null ring refused, nothing counted");
    ck(rb_layers_stage(r, 0u, &st, &seq, 0x1000u, LY_VT, 400u, 300u, 1600u, RB_FO_PIXFMT_BGRA) == 0u
       && st.seen == 0u && seq == 0u, "bounds: n=0 refused, nothing counted");
    ck(rb_layers_stage(r, RB_LY_N + 1u, &st, &seq, 0x1000u, LY_VT, 400u, 300u, 1600u, RB_FO_PIXFMT_BGRA) == RB_LY_N + 1u
       && st.seen == 0u, "bounds: n above the ring refused");
    ck(rb_layers_stage(r, RB_LY_N, NULL, &seq, 0x1000u, LY_VT, 400u, 300u, 1600u, RB_FO_PIXFMT_BGRA) == RB_LY_N,
       "bounds: null stats refused");
    ck(rb_layers_stage(r, RB_LY_N, &st, NULL, 0x1000u, LY_VT, 400u, 300u, 1600u, RB_FO_PIXFMT_BGRA) == RB_LY_N
       && st.seen == 0u, "bounds: null sequence refused, nothing counted");
    ck(rb_layers_note(NULL, RB_LY_N, &seq, 0x1000u) == 0u && rb_layers_note(r, 0u, &seq, 0x1000u) == 0u
       && rb_layers_note(r, RB_LY_N, NULL, 0x1000u) == 0u && seq == 0u, "bounds: note refuses bad arguments");
    ck(rb_layers_drop(r, 0u, 0x1000u) == 0u && rb_layers_drop(r, RB_LY_N, 0u) == 0u, "bounds: drop of 0 or n=0 is 0");
    ck(rb_layers_blob(out, RB_LY_BLOB_DW, NULL, RB_LY_N, 0u) == 0u, "bounds: blob with null ring is 0");
    ck(rb_layers_blob(NULL, RB_LY_BLOB_DW, r, RB_LY_N, 0u) == 0u, "bounds: blob with null out is 0");
    ck(rb_layers_blob(out, RB_LY_BLOB_DW - 1u, r, RB_LY_N, 0u) == 0u, "bounds: blob with a short cap is 0");
    ck(rb_layers_blob(out, RB_LY_BLOB_DW, r, RB_LY_N - 1u, 0u) == 0u, "bounds: blob with a wrong ring size is 0");
    ck(rb_layers_resolve(NULL, 1u, LY_VT, 0u, 0u, 0u, 0xf4u, &lo, &hi) == RB_LY_R_PENDING, "bounds: resolve with null entry");
    ck(rb_layers_resolve(r, 1u, LY_VT, 0u, 0u, 0u, 0xf4u, NULL, &hi) == RB_LY_R_PENDING, "bounds: resolve with null out");
    ck(rb_layers_sz_top(NULL, idx, RB_LY_TOP) == 0u && rb_layers_sz_top(&st, NULL, RB_LY_TOP) == 0u,
       "bounds: sz_top with null is 0");
    ck(total(&st) == 0u && st.seen == 0u, "bounds: no counter moved by the refused arguments");
}

static void case_refusals(void) {
    struct rb_ly_ent r[RB_LY_N];
    struct rb_ly_stat st;
    uint64_t seq = 0u;
    uint64_t p = 0x10000u;
    fresh(r, &st, &seq);
    /* res 0: refused as RES, counted */
    ck(stg(r, &st, &seq, 0u, 400u, 300u, RB_FO_PIXFMT_BGRA) == RB_LY_N && st.refused[RB_LY_REF_RES] == 1u,
       "refuse: res 0 is refused and counted");
    /* size: 319 wide, 199 high, 4097 wide, 4097 high (four refusals); the bounds themselves pass */
    ck(stg(r, &st, &seq, p += 0x100u, 319u, 400u, RB_FO_PIXFMT_BGRA) == RB_LY_N, "refuse: 319 wide refused");
    ck(stg(r, &st, &seq, p += 0x100u, 400u, 199u, RB_FO_PIXFMT_BGRA) == RB_LY_N, "refuse: 199 high refused");
    ck(stg(r, &st, &seq, p += 0x100u, 4097u, 400u, RB_FO_PIXFMT_BGRA) == RB_LY_N, "refuse: 4097 wide refused");
    ck(stg(r, &st, &seq, p += 0x100u, 400u, 4097u, RB_FO_PIXFMT_BGRA) == RB_LY_N, "refuse: 4097 high refused");
    ck(st.refused[RB_LY_REF_SIZE] == 4u, "refuse: four size refusals counted");
    /* the bounds themselves are accepted: 320x200 and 4096x4096 */
    ck(stg(r, &st, &seq, p += 0x100u, 320u, 200u, RB_FO_PIXFMT_BGRA) < RB_LY_N, "accept: 320x200 staged");
    ck(stg(r, &st, &seq, p += 0x100u, 4096u, 4096u, RB_FO_PIXFMT) < RB_LY_N, "accept: 4096x4096 l10r staged");
    ck(st.refused[RB_LY_REF_SIZE] == 4u, "accept: the bound sizes are not refused");
    /* format: 'BGRB' and 0 refused; 'BGRA' and 'l10r' accepted */
    ck(stg(r, &st, &seq, p += 0x100u, 400u, 300u, 0x42475242u) == RB_LY_N, "refuse: 'BGRB' refused");
    ck(stg(r, &st, &seq, p += 0x100u, 400u, 300u, 0u) == RB_LY_N, "refuse: format 0 refused");
    ck(st.refused[RB_LY_REF_FMT] == 2u, "refuse: two format refusals counted");
    /* pitch: w*4-4 and w*4+4097 refused; w*4 and w*4+4096 accepted */
    ck(rb_layers_stage(r, RB_LY_N, &st, &seq, p += 0x100u, LY_VT, 400u, 300u, 1596u, RB_FO_PIXFMT_BGRA) == RB_LY_N,
       "refuse: pitch w*4-4 refused");
    ck(rb_layers_stage(r, RB_LY_N, &st, &seq, p += 0x100u, LY_VT, 400u, 300u, 1600u + 4097u, RB_FO_PIXFMT_BGRA) == RB_LY_N,
       "refuse: pitch w*4+4097 refused");
    ck(rb_layers_stage(r, RB_LY_N, &st, &seq, p += 0x100u, LY_VT, 400u, 300u, 1600u + 4096u, RB_FO_PIXFMT_BGRA) < RB_LY_N,
       "accept: pitch w*4+4096 staged");
    ck(st.refused[RB_LY_REF_PITCH] == 2u, "refuse: two pitch refusals counted");
    ck(st.refused[RB_LY_REF_RES] == 1u && st.refused[RB_LY_REF_SIZE] == 4u && st.refused[RB_LY_REF_FMT] == 2u
       && total(&st) == 9u, "refuse: every refusal counted by its reason (9 in all)");
    ck(st.seen == 12u && st.staged == 3u, "refuse: seen 12 calls, staged 3 (320x200, 4096x4096, pitch+4096)");
}

static void case_update_drop(void) {
    struct rb_ly_ent r[RB_LY_N];
    struct rb_ly_stat st;
    uint64_t seq = 0u;
    uint32_t s0, s1, n_used = 0u, i;
    uint64_t lo_seq;
    fresh(r, &st, &seq);
    s0 = stg(r, &st, &seq, 0x2000u, 1920u, 984u, RB_FO_PIXFMT_BGRA);
    ck(s0 == 0u && r[0].used && r[0].w == 1920u && r[0].h == 984u, "update: first call takes slot 0");
    ck(rb_layers_note(r, RB_LY_N, &seq, 0x2000u) == 1u && r[0].ncomp == 1u, "update: a complete counts");
    lo_seq = r[0].last_seq;
    r[0].resolved = RB_LY_R_OK; r[0].lo = 0x10385000u; r[0].hi = 0xf4u;   /* as if the refresh had resolved it */
    /* the same pointer, a new object of another size: same slot, counts restart, unresolved */
    s1 = stg(r, &st, &seq, 0x2000u, 1683u, 895u, RB_FO_PIXFMT);
    ck(s1 == s0, "update: the same pointer keeps its slot");
    ck(r[0].w == 1683u && r[0].h == 895u && r[0].fmt == RB_FO_PIXFMT, "update: the new size and format are kept");
    ck(r[0].ncomp == 0u, "update: a new object restarts its complete count");
    ck(r[0].resolved == RB_LY_R_PENDING && r[0].lo == 0u && r[0].hi == 0u,
       "update: a restaged entry is unresolved (no stale address looks resolved)");
    ck(r[0].first_seq == seq && r[0].last_seq == seq && lo_seq < seq, "update: first and last sequence are the new stage");
    for (i = 0u; i < RB_LY_N; i++) n_used += r[i].used ? 1u : 0u;
    ck(n_used == 1u, "update: one pointer, one entry");
    /* a refused call at the held pointer drops it: the object there is no longer the one recorded */
    ck(stg(r, &st, &seq, 0x2000u, 400u, 300u, 0x42475242u) == RB_LY_N, "drop: refused call returns n");
    ck(st.dropped == 1u && !r[0].used && rb_layers_find(r, RB_LY_N, 0x2000u) == RB_LY_N,
       "drop: a refusal at a held pointer clears the entry and counts it");
    ck(rb_layers_note(r, RB_LY_N, &seq, 0x2000u) == 0u, "drop: a complete at the dropped pointer is not held");
}

static void case_evict(void) {
    struct rb_ly_ent r[RB_LY_N];
    struct rb_ly_stat st;
    uint64_t seq = 0u;
    uint32_t i, s;
    fresh(r, &st, &seq);
    for (i = 0u; i < RB_LY_N; i++)
        stg(r, &st, &seq, 0x1000u + 0x100u * i, 400u, 300u, RB_FO_PIXFMT_BGRA);   /* seq 1..32 */
    ck(st.staged == RB_LY_N && st.evict == 0u, "evict: a full ring is filled without eviction");
    ck(rb_layers_note(r, RB_LY_N, &seq, 0x1000u) == 1u, "evict: complete of the oldest entry");   /* seq 33 */
    /* 33rd: the least recently touched is 0x1100 (last 2), not the oldest stage 0x1000 (touched at 33) */
    s = stg(r, &st, &seq, 0x9000u, 400u, 300u, RB_FO_PIXFMT_BGRA);
    ck(s == 1u && rb_layers_find(r, RB_LY_N, 0x1100u) == RB_LY_N, "evict: the least recently touched slot is taken");
    ck(rb_layers_find(r, RB_LY_N, 0x1000u) < RB_LY_N, "evict: the completed entry survives");
    ck(st.evict == 1u, "evict: one eviction counted");
    /* 34th: next least recent is 0x1200 (last 3) */
    s = stg(r, &st, &seq, 0x9100u, 400u, 300u, RB_FO_PIXFMT_BGRA);
    ck(s == 2u && rb_layers_find(r, RB_LY_N, 0x1200u) == RB_LY_N, "evict: the next least recent is taken");
    ck(st.evict == 2u && st.staged == RB_LY_N + 2u, "evict: two evictions counted, staged 34");
}

static void case_note(void) {
    struct rb_ly_ent r[RB_LY_N];
    struct rb_ly_stat st;
    uint64_t seq = 0u, before;
    fresh(r, &st, &seq);
    stg(r, &st, &seq, 0x3000u, 1920u, 1080u, RB_FO_PIXFMT_BGRA);
    before = seq;
    ck(rb_layers_note(r, RB_LY_N, &seq, 0x3999u) == 0u && seq == before, "note: an unheld pointer is not counted");
    ck(rb_layers_note(r, RB_LY_N, &seq, 0x3000u) == 1u && seq == before + 1u, "note: a held pointer takes the next sequence");
    ck(r[0].last_seq == seq && r[0].ncomp == 1u && r[0].first_seq == before, "note: last sequence and count updated");
    ck(rb_layers_note(r, RB_LY_N, &seq, 0x3000u) == 1u && r[0].ncomp == 2u, "note: a second complete counts again");
}

static void case_sizes(void) {
    struct rb_ly_ent r[RB_LY_N];
    struct rb_ly_stat st;
    uint64_t seq = 0u, p = 0x4000u;
    uint32_t top[RB_LY_TOP], nt, i;
    fresh(r, &st, &seq);
    stg(r, &st, &seq, p += 0x100u, 1920u, 984u, RB_FO_PIXFMT_BGRA);
    stg(r, &st, &seq, p += 0x100u, 1920u, 984u, RB_FO_PIXFMT_BGRA);
    stg(r, &st, &seq, p += 0x100u, 1683u, 895u, RB_FO_PIXFMT);
    stg(r, &st, &seq, p += 0x100u, 1920u, 984u, RB_FO_PIXFMT);
    stg(r, &st, &seq, p += 0x100u, 1920u, 1080u, RB_FO_PIXFMT);
    stg(r, &st, &seq, p += 0x100u, 1920u, 1080u, RB_FO_PIXFMT);
    stg(r, &st, &seq, p += 0x100u, 100u, 100u, RB_FO_PIXFMT);   /* refused, still counted as a size */
    ck(st.sz_n == 4u && st.sz_over == 0u, "sizes: four distinct sizes kept (one refused size included)");
    nt = rb_layers_sz_top(&st, top, RB_LY_TOP);
    ck(nt == 4u, "sizes: top returns every distinct size up to k");
    ck(st.sz[top[0]].w == 1920u && st.sz[top[0]].h == 984u && st.sz[top[0]].count == 3u, "sizes: 1920x984 is the most counted");
    ck(st.sz[top[1]].w == 1920u && st.sz[top[1]].h == 1080u && st.sz[top[1]].count == 2u, "sizes: 1920x1080 is second");
    for (i = 1u; i < nt; i++)
        ck(st.sz[top[i - 1u]].count >= st.sz[top[i]].count, "sizes: the top list is ordered by count");
    ck(rb_layers_sz_top(&st, top, 2u) == 2u, "sizes: k limits the top list");
    /* four more distinct sizes fill the table (eight); a ninth is not kept: over counts it */
    for (i = 0u; i < 4u; i++)
        stg(r, &st, &seq, p += 0x100u, 500u + i, 300u, RB_FO_PIXFMT_BGRA);
    ck(st.sz_n == RB_LY_SZ_N && st.sz_over == 0u, "sizes: eight distinct sizes fit");
    stg(r, &st, &seq, p += 0x100u, 777u, 300u, RB_FO_PIXFMT_BGRA);
    ck(st.sz_n == RB_LY_SZ_N && st.sz_over == 1u, "sizes: a ninth distinct size is counted as over");
    /* a width above 32 bits is over as well (and refused as a size) */
    stg(r, &st, &seq, p += 0x100u, 0x100000000ull + 400u, 300u, RB_FO_PIXFMT_BGRA);
    ck(st.sz_over == 2u && st.refused[RB_LY_REF_SIZE] >= 1u, "sizes: a width above 32 bits is over and refused");
}

static void case_resolve(void) {
    struct rb_ly_ent e;
    const uint64_t frame = 1280ull * 720ull * RB_PIPE1_BPP;   /* 0x384000 */
    uint32_t lo = 9u, hi = 9u, code;
    memset(&e, 0, sizeof(e));
    e.used = 1u; e.w = 1280u; e.h = 720u; e.bpr = 5120u; e.fmt = RB_FO_PIXFMT; e.vt = LY_VT;
    /* the 3bnd-dp segment: 0xf4_10385000, mask 0xfff */
    code = rb_layers_resolve(&e, 1u, LY_VT, frame, 0xfffu, 0xf410385000ull, 0xf4u, &lo, &hi);
    ck(code == RB_LY_R_OK && lo == 0x10385000u && hi == 0xf4u, "resolve: the 720p segment resolves to 0xf4_10385000");
    code = rb_layers_resolve(&e, 0u, LY_VT, frame, 0xfffu, 0xf410385000ull, 0xf4u, &lo, &hi);
    ck(code == RB_LY_R_READ && lo == 0u && hi == 0u, "resolve: a failed read is READ, address zero");
    code = rb_layers_resolve(&e, 1u, LY_VT + 0x10u, frame, 0xfffu, 0xf410385000ull, 0xf4u, &lo, &hi);
    ck(code == RB_LY_R_STALE && lo == 0u, "resolve: a vtable change is STALE");
    code = rb_layers_resolve(&e, 1u, LY_VT, frame, 0xfffu, 0xf410385000ull, 0u, &lo, &hi);
    ck(code == RB_LY_R_NOCARVE, "resolve: carve-out high dword 0 is NOCARVE");
    code = rb_layers_resolve(&e, 1u, LY_VT, frame + 1u, 0xfffu, 0xf410385000ull, 0xf4u, &lo, &hi);
    ck(code == RB_LY_R_SIZE, "resolve: an allocation size that is not w*h*4 is SIZE");
    code = rb_layers_resolve(&e, 1u, LY_VT, frame, 0xffeu, 0xf410385000ull, 0xf4u, &lo, &hi);
    ck(code == RB_LY_R_SEG, "resolve: a page mask other than 0xfff is SEG");
    code = rb_layers_resolve(&e, 1u, LY_VT, frame, 0xfffu, 0xf510385000ull, 0xf4u, &lo, &hi);
    ck(code == RB_LY_R_SEG, "resolve: a segment high dword other than the carve-out is SEG");
    code = rb_layers_resolve(&e, 1u, LY_VT, frame, 0xfffu, 0u, 0xf4u, &lo, &hi);
    ck(code == RB_LY_R_SEG, "resolve: a zero segment is SEG");
    code = rb_layers_resolve(&e, 1u, LY_VT, frame, 0xfffu, 0xf410385001ull, 0xf4u, &lo, &hi);
    ck(code == RB_LY_R_ADDR && lo == 0u && hi == 0u, "resolve: an unaligned segment is ADDR, address zero");
    code = rb_layers_resolve(&e, 1u, LY_VT, frame, 0xfffu, 0xf41fff0000ull, 0xf4u, &lo, &hi);
    ck(code == RB_LY_R_ADDR, "resolve: a frame that runs past the carve-out is ADDR");
    /* the entry's own size, not the OTG1 size: a 1683x895 layer resolves */
    e.w = 1683u; e.h = 895u;
    code = rb_layers_resolve(&e, 1u, LY_VT, 1683ull * 895ull * RB_PIPE1_BPP, 0xfffu, 0xf410a00000ull, 0xf4u, &lo, &hi);
    ck(code == RB_LY_R_OK && lo == 0x10a00000u, "resolve: a 1683x895 layer resolves at its own size");
    /* the 1920x1080 frame at the same base is inside the carve-out */
    e.w = 1920u; e.h = 1080u;
    code = rb_layers_resolve(&e, 1u, LY_VT, 1920ull * 1080ull * RB_PIPE1_BPP, 0xfffu, 0xf410000000ull, 0xf4u, &lo, &hi);
    ck(code == RB_LY_R_OK, "resolve: a 1920x1080 layer resolves");
}

static void case_blob(void) {
    struct rb_ly_ent r[RB_LY_N];
    struct rb_ly_stat st;
    uint64_t seq = 0u;
    uint32_t out[RB_LY_BLOB_DW], i, k, zero = 1u;
    const uint32_t *e;
    char magic[5];
    fresh(r, &st, &seq);
    stg(r, &st, &seq, 0x5000u, 1920u, 984u, RB_FO_PIXFMT_BGRA);
    stg(r, &st, &seq, 0x5100u, 1683u, 895u, RB_FO_PIXFMT);
    r[1].resolved = RB_LY_R_OK; r[1].lo = 0x10a00000u; r[1].hi = 0xf4u;
    ck(rb_layers_blob(out, RB_LY_BLOB_DW, r, RB_LY_N, seq) == RB_LY_BLOB_DW, "blob: returns its dword count");
    memcpy(magic, &out[0], 4); magic[4] = 0;
    ck(strcmp(magic, "RBLY") == 0 && out[1] == 1u, "blob: header magic RBLY, version 1");
    ck(out[2] == (uint32_t)seq && out[3] == 0u && out[4] == 2u && out[5] == RB_LY_N, "blob: header sequence, valid count, ring size");
    e = out + RB_LY_HDR_DW;
    ck(e[0] == 0x5000u && e[1] == 0u && e[2] == 1920u && e[3] == 984u && e[4] == 1920u * 4u
       && e[5] == RB_FO_PIXFMT_BGRA && e[11] == RB_LY_R_PENDING, "blob: entry 0 fields in order");
    e = out + RB_LY_HDR_DW + RB_LY_ENT_DW;
    ck(e[0] == 0x5100u && e[2] == 1683u && e[3] == 895u && e[9] == 0x10a00000u && e[10] == 0xf4u
       && e[11] == RB_LY_R_OK && e[8] == 2u, "blob: entry 1 carries its address, resolved code and last sequence");
    for (i = 2u; i < RB_LY_N; i++) {
        e = out + RB_LY_HDR_DW + i * RB_LY_ENT_DW;
        for (k = 0u; k < RB_LY_ENT_DW; k++) if (e[k] != 0u) zero = 0u;
    }
    ck(zero, "blob: unused entries are all zero");
    /* a dropped entry leaves the blob (its pointer is no longer in it) */
    ck(stg(r, &st, &seq, 0x5000u, 400u, 300u, 0u) == RB_LY_N, "blob: refused restage drops entry 0");
    rb_layers_blob(out, RB_LY_BLOB_DW, r, RB_LY_N, seq);
    ck(out[4] == 1u && out[RB_LY_HDR_DW] == 0u && out[RB_LY_HDR_DW + 1u] == 0u, "blob: a dropped entry is gone from the blob");
}

int layers_tests(void) {
    const int before = fails;
    case_bounds();
    case_refusals();
    case_update_drop();
    case_evict();
    case_note();
    case_sizes();
    case_resolve();
    case_blob();
    if (fails == before) printf("layers: ok\n");
    return fails - before;
}

#ifdef LAYERS_STANDALONE
int main(void) { return layers_tests() != 0; }
#endif
