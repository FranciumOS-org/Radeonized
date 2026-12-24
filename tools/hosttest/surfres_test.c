/* surfres_test.c: 3bnd-dj - RBSurfRes pure logic (src/common/rb_surfres.h).
 *
 * Each guard has a case in which that guard is the only one failing, so a break of that
 * guard flips exactly that case (rule 48). The offsets in the layout checks are the
 * 25G342 values named in the header comment (IOSurface getters and newResourceWithIOSurface). */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "../../src/common/rb_surfres.h"
#include "../../src/common/rb_surfsizes.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL surfres: %s\n", what); fails++; }
}

static void case_ptr(void) {
    ck(rb_surfres_ptr_ok(0xffffff8012345678ull) == 1, "ptr: kalloc aligned pointer passes");
    ck(rb_surfres_ptr_ok(0) == 0, "ptr: NULL refused");
    ck(rb_surfres_ptr_ok(0xffffff7f80001000ull) == 0, "guard ptr floor: kext range refused");
    ck(rb_surfres_ptr_ok(0xffffff8012345679ull) == 0, "guard ptr align: unaligned refused");
}

static void case_gate(void) {
    /* the external's size, measured: 1280 x 720 */
    ck(rb_surfres_gate(1280u, 720u, 1280u, 720u) == 1u, "gate: equal size matches");
    ck(rb_surfres_gate(1920u, 1080u, 1280u, 720u) == 0u, "gate: laptop size does not match");
    ck(rb_surfres_gate(1280u, 720u, 0u, 0u) == 0u, "gate: no OTG timing matches nothing");
    ck(rb_surfres_gate(1280u, 720u, 1280u, 0u) == 0u, "gate: zero height want matches nothing");
    ck(rb_surfres_gate(0x100000000ull | 1280u, 720u, 1280u, 720u) == 0u, "gate: 64-bit width never truncates into a match");
    ck(rb_surfres_gate(720u, 1280u, 1280u, 720u) == 0u, "gate: transposed size does not match");
    ck(rb_surfres_gate(0u, 0u, 0u, 0u) == 0u, "guard gate zero: a zero surface at zero want is no match");
}

static void case_pitch(void) {
    ck(rb_surfres_pitch_ok(1280u, 5120u) == 1u, "pitch: 1280 wide reads 5120 bytes per row");
    ck(rb_surfres_pitch_ok(1280u, 5376u) == 0u, "pitch: padded row is not the linear pitch");
    ck(rb_surfres_pitch_ok(0u, 0u) == 0u, "pitch: zero width refused");
}

static void case_mem(void) {
    uint32_t fl = 0u;
    ck(rb_surfres_mem_ptr(0xffffff8011110000ull, 0xffffff8022220000ull, &fl) == 0xffffff8011110000ull,
       "mem: +0x88 used when non-null");
    ck((fl & RB_SURFRES_F_MEM80) == 0u, "mem: no MEM80 flag when +0x88 used");
    fl = 0u;
    ck(rb_surfres_mem_ptr(0u, 0xffffff8022220000ull, &fl) == 0xffffff8022220000ull,
       "mem: +0x80 used when +0x88 is null");
    ck((fl & RB_SURFRES_F_MEM80) != 0u, "mem: MEM80 flag set when +0x80 used");
    ck(rb_surfres_mem_ptr(0u, 0u, 0) == 0u, "mem: both null gives null");
}

static void case_off(void) {
    uint64_t off = 0x1234u;
    ck(rb_surfres_addr_off(0u, 0x1000u, 0x2000u, &off) == 1u && off == 0x1000u, "off: kind 0 reads qword +0xf8");
    ck(rb_surfres_addr_off(0x80u, 0x1000u, 0x2000u, &off) == 1u && off == 0x1000u, "off: kind 0x80 reads qword +0xf8");
    ck(rb_surfres_addr_off(0x82u, 0x1000u, 0x2000u, &off) == 1u && off == 0x2000u, "off: kind 0x82 reads dword +0xfc");
    ck(rb_surfres_addr_off(0x81u, 0x1000u, 0x2000u, &off) == 0u && off == 0u, "off: other kinds give no offset");
    ck(rb_surfres_addr_off(0x83u, 0x1000u, 0x2000u, &off) == 0u, "off: kind 0x83 refused");
    /* guard: the 0x82 read is the 32-bit field, so a high dword in +0xfc never leaks in */
    ck(rb_surfres_addr_off(0x82u, 0xffffffff00000000ull, 0x2000u, &off) == 1u && off == 0x2000u,
       "guard off dword: 0x82 uses the 32-bit field only");
}

static void case_moved(void) {
    uint32_t a[RB_SURFRES_RES_DW], b[RB_SURFRES_RES_DW];
    uint32_t ma[RB_SURFRES_MEM_DW], mb[RB_SURFRES_MEM_DW];
    uint32_t i;
    memset(a, 0, sizeof(a)); memset(b, 0, sizeof(b));
    memset(ma, 0, sizeof(ma)); memset(mb, 0, sizeof(mb));
    ck(rb_surfres_moved(a, b, ma, mb) == 0u, "moved: identical is not a move");
    for (i = 0u; i < (uint32_t)RB_SURFRES_CMP_N; i++) {
        b[rb_surfres_cmp_res[i]] = 0x12c8d000u;
        ck(rb_surfres_moved(a, b, ma, mb) == 1u, "moved: each address candidate dword counts");
        b[rb_surfres_cmp_res[i]] = 0u;
    }
    mb[7] = 1u;
    ck(rb_surfres_moved(a, b, ma, mb) == 1u, "moved: a change in the mem object counts");
    mb[7] = 0u;
    b[0] = 0x1u;
    ck(rb_surfres_moved(a, b, ma, mb) == 0u, "moved: word 0 (vtable) is gone's job, not a move");
}

static void case_gone(void) {
    ck(rb_surfres_gone(0xffffff8011110000ull, 0xffffff8011110000ull) == 0u, "gone: same vtable stays");
    ck(rb_surfres_gone(0xffffff8011110000ull, 0xffffff8033330000ull) == 1u, "gone: changed vtable is gone");
}

static void case_slot(void) {
    uint32_t act[RB_SURFRES_N_TRACK];
    uint32_t i;
    ck(rb_surfres_slot(0u, RB_SURFRES_N_MATCH) == 0u, "slot: first call is slot 0");
    ck(rb_surfres_slot(RB_SURFRES_N_MATCH, RB_SURFRES_N_MATCH) == 0u, "slot: wraps at the ring size");
    ck(rb_surfres_slot(RB_SURFRES_N_MATCH + 3u, RB_SURFRES_N_MATCH) == 3u, "slot: wrap keeps the remainder");
    for (i = 0u; i < RB_SURFRES_N_TRACK; i++) act[i] = 1u;
    ck(rb_surfres_free_slot(act, RB_SURFRES_N_TRACK) == RB_SURFRES_N_TRACK, "slot: all in use gives n");
    act[5] = 0u;
    ck(rb_surfres_free_slot(act, RB_SURFRES_N_TRACK) == 5u, "slot: first free index");
}

static void case_layout(void) {
    uint32_t e[RB_SURFRES_ENTRY];
    uint32_t h[RB_SURFRES_BLOB_HDR];
    ck(RB_SURFRES_HDR == 16u, "layout: entry header is 16 dwords");
    ck(RB_SURFRES_ENTRY == 16u + 128u + 64u + 64u, "layout: entry is header, res, mem, object");
    ck(RB_SURFRES_BLOB_DW == RB_SURFRES_BLOB_HDR + RB_SURFRES_N_SIZE * RB_SURFRES_SIZE_DW +
                             (RB_SURFRES_N_MATCH + RB_SURFRES_N_CHG) * RB_SURFRES_ENTRY,
       "layout: blob is header, sizes, match ring, change ring");
    ck(RB_SURFRES_RES_DW * 4u >= RB_SURFRES_R_OFF32 + 4u, "layout: res copy covers +0xfc");
    ck(RB_SURFRES_RES_DW * 4u >= 0x158u, "layout: res copy covers the +0x158 qword");
    ck(RB_SURFRES_S_READ >= RB_SURFRES_S_ALLOC + 8u, "layout: IOSurface copy covers the alloc size");
    memset(e, 0, sizeof(e));
    rb_surfres_entry_hdr(e, 7u, RB_SURFRES_F_MATCH | RB_SURFRES_F_PITCH, 1280u, 720u, 5120u, 4u,
                         0x42u, 0x2000000100ull, 1u, 0u, 2u, 0xf4000000ull, 0xffffff8011110000ull);
    ck(e[RB_SURFRES_E_SEQ] == 7u, "entry: seq written");
    ck(e[RB_SURFRES_E_W] == 1280u && e[RB_SURFRES_E_H] == 720u && e[RB_SURFRES_E_BPR] == 5120u,
       "entry: size and pitch");
    ck(e[RB_SURFRES_E_ALLOC_LO] == 0x100u && e[RB_SURFRES_E_ALLOC_HI] == 0x20u, "entry: alloc size split");
    ck(e[RB_SURFRES_E_RES_LO] == 0xf4000000u && e[RB_SURFRES_E_MEM_HI] == 0xffffff80u, "entry: pointers split");
    ck(e[RB_SURFRES_E_SLOT] == 2u && e[RB_SURFRES_E_PLANE] == 1u, "entry: slot and plane");
    ck(rb_surfres_blob_hdr(h, 9u, 3u, 1u, 0u, 1280u, 720u, 2u, 5u, 1u, 4u) == RB_SURFRES_BLOB_HDR,
       "blob: returns its own size");
    ck(h[0] == RB_SURFRES_MAGIC && h[1] == 9u && h[2] == 3u && h[5] == 1280u && h[6] == 720u &&
       h[11] == RB_SURFRES_ENTRY, "blob: magic, calls, matched, want size, entry size");
    ck(RB_SURFRES_PUB_BIT == 12u, "layout: publish bit is free (11 is SURFREC)");
}

static void case_codes(void) {
    ck(RB_SURFRES_WHY_OK == 0 && RB_SURFRES_WHY_NOCOPY == 5, "codes: why values as recorded");
    ck((RB_SURFRES_F_MATCH | RB_SURFRES_F_CHANGE | RB_SURFRES_F_GONE | RB_SURFRES_F_MEM80 |
        RB_SURFRES_F_RESBAD | RB_SURFRES_F_MEMBAD | RB_SURFRES_F_OBJBAD | RB_SURFRES_F_PITCH) == 0xffu,
       "codes: flag bits distinct");
}

/* 3bnd-el: the record gate is the size alone (720p or 1080p), whatever the OTG1 size is. */
static void case_kind(void) {
    ck(rb_surfres_size_kind(1280u, 720u, 0u) == RB_SURFRES_K_720, "kind: 1280x720 is recorded as 720p");
    ck(rb_surfres_size_kind(1920u, 1080u, 0u) == RB_SURFRES_K_1080, "kind: 1920x1080 is recorded as 1080p");
    ck(rb_surfres_size_kind(1920u, 1200u, 0u) == 0u, "kind: 1920x1200 is not recorded");
    ck(rb_surfres_size_kind(1280u, 1080u, 0u) == 0u, "kind: 1280x1080 is not recorded");
    ck(rb_surfres_size_kind(0x100000000ull | 1920u, 1080u, 0u) == 0u, "kind: a 64-bit width never truncates into 1080p");
    ck(rb_surfres_size_kind(0u, 0u, 0u) == 0u, "kind: zero size is not recorded");
    ck(rb_surfres_size_kind(2560u, 1440u, 0u) == 0u, "kind: 2560x1440 is not recorded without -rbgpu1440");
    ck(rb_surfres_size_kind(2560u, 1440u, 1u) == RB_SURFRES_K_1440, "kind: 2560x1440 is recorded under -rbgpu1440");
    /* the gate is still the OTG1 size: a 1080p surface does not match a 720p OTG1 */
    ck(rb_surfres_gate(1920u, 1080u, 1280u, 720u) == 0u, "kind: 1080p is recorded but does not match 720p OTG1");
}

/* 3bnd-en: the 1080p reject class (first failure), the distinct-size table and its blob.
 * Each guard has a case where it is the only failing check (rule 48). */
static void case_sizes(void) {
    uint32_t tab[RB_SS_N][RB_SS_DW];
    uint32_t n = 0u, over = 0u, out[RB_SS_BLOB_DW];
    uint32_t i;
    const uint32_t L10R = RB_PIPE1_PIXFMT;
    memset(tab, 0, sizeof(tab));
    /* reject class: RESBAD wins over any shape result, then the shape codes in order */
    ck(rb_ss_reject(1u, RB_FO_OK) == RB_SS_REJ_RESBAD, "sizes reject: RESBAD first, even with a good shape");
    ck(rb_ss_reject(1u, RB_FO_W_PITCH) == RB_SS_REJ_RESBAD, "sizes reject: RESBAD first, before pitch");
    ck(rb_ss_reject(0u, RB_FO_OK) == RB_SS_REJ_NONE, "sizes reject: a good shape is no reject");
    ck(rb_ss_reject(0u, RB_FO_W_FMT) == RB_SS_REJ_FMT, "sizes reject: format class");
    ck(rb_ss_reject(0u, RB_FO_W_SIZE) == RB_SS_REJ_SIZE, "sizes reject: size class");
    ck(rb_ss_reject(0u, RB_FO_W_PITCH) == RB_SS_REJ_PITCH, "sizes reject: pitch class");
    ck(rb_ss_reject(0u, RB_FO_W_NOCAND) == RB_SS_REJ_OTHER, "sizes reject: other codes fall to OTHER");
    /* the shape the hook computes for a 1080p call: pitch is the only thing padding breaks */
    ck(rb_fo_shape(L10R, 1920u * 4u, 1920u, 1080u, 1920u, 1080u) == RB_FO_OK, "sizes shape: 1920 linear pitch passes");
    ck(rb_fo_shape(L10R, 1920u * 4u + 256u, 1920u, 1080u, 1920u, 1080u) == RB_FO_W_PITCH, "sizes shape: padded pitch is PITCH");
    ck(rb_fo_shape(0x31323334u, 1920u * 4u, 1920u, 1080u, 1920u, 1080u) == RB_FO_W_FMT, "sizes shape: an unknown format is FMT");
    ck(rb_fo_shape(0x42475241u, 1920u * 4u, 1920u, 1080u, 1920u, 1080u) == RB_FO_OK, "sizes shape: BGRA at 1080p is a candidate (3bnd-eo)");
    /* table: a repeat bumps the count, a new tuple takes a row, fmt alone makes a new tuple */
    ck(rb_ss_note(tab, &n, &over, 1920u, 1080u, 7680u, L10R) == 0u && n == 1u, "sizes note: first tuple is row 0");
    ck(rb_ss_note(tab, &n, &over, 1920u, 1080u, 7680u, L10R) == 0u && tab[0][4] == 2u, "sizes note: repeat bumps the count");
    ck(rb_ss_note(tab, &n, &over, 1920u, 1080u, 7680u, 0x42475241u) == 1u && n == 2u, "sizes note: fmt alone is a new tuple");
    ck(rb_ss_note(tab, &n, &over, 1920u, 1080u, 7936u, L10R) == 2u && n == 3u, "sizes note: bpr alone is a new tuple");
    ck(tab[1][3] == 0x42475241u && tab[1][4] == 1u, "sizes note: row holds the format it was seen with");
    /* fill to the limit, then overflow is counted, not kept, and old rows still count */
    for (i = n; i < RB_SS_N; i++)
        (void)rb_ss_note(tab, &n, &over, 100u + i, 50u, 400u, L10R);
    ck(n == RB_SS_N && over == 0u, "sizes note: sixteen tuples kept, none over");
    ck(rb_ss_note(tab, &n, &over, 9999u, 9999u, 9u, L10R) == RB_SS_N && over == 1u && n == RB_SS_N,
       "sizes note: a seventeenth tuple is counted as over, not kept");
    ck(rb_ss_note(tab, &n, &over, 1920u, 1080u, 7680u, L10R) == 0u && tab[0][4] == 3u,
       "sizes note: a kept tuple still counts when the table is full");
    /* blob: magic, distinct, over, rows (unused rows zero) */
    ck(rb_ss_blob(out, tab, n, over) == RB_SS_BLOB_DW, "sizes blob: returns its dword count");
    ck(out[0] == RB_SS_MAGIC && out[1] == RB_SS_N && out[2] == 1u, "sizes blob: magic, distinct, over");
    ck(out[RB_SS_BLOB_HDR + 0] == 1920u && out[RB_SS_BLOB_HDR + 1] == 1080u &&
       out[RB_SS_BLOB_HDR + 2] == 7680u && out[RB_SS_BLOB_HDR + 3] == L10R && out[RB_SS_BLOB_HDR + 4] == 3u,
       "sizes blob: first row is the first tuple with its count");
    ck(RB_SS_BLOB_DW == RB_SS_BLOB_HDR + RB_SS_N * RB_SS_DW, "sizes blob: layout");
    n = 0u; over = 0u;
    memset(tab, 0, sizeof(tab));
    (void)rb_ss_note(tab, &n, &over, 1280u, 720u, 5120u, L10R);
    (void)rb_ss_blob(out, tab, n, over);
    ck(out[RB_SS_BLOB_HDR + RB_SS_DW] == 0u, "sizes blob: unused rows are zero");
}

int surfres_tests(void) {
    int before = fails;
    case_kind();
    case_ptr();
    case_gate();
    case_pitch();
    case_mem();
    case_off();
    case_moved();
    case_gone();
    case_slot();
    case_layout();
    case_codes();
    case_sizes();
    if (fails == before) { printf("surfres: ok\n"); }
    return fails - before;
}
