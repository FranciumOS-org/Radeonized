/* SPDX-License-Identifier: MIT */
/* vcn-p1j/p1p: rb_pspstat.h against the X6800 PSP field offsets and decoding. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "rb_pspstat.h"

int pspstat_tests(void);

static int fails;
#define CHECK(cond, msg) do { \
    if (cond) { printf("ok   pspstat: %s\n", (msg)); } \
    else { printf("FAIL pspstat: %s\n", (msg)); fails++; } \
} while (0)

int pspstat_tests(void)
{
    fails = 0;
    printf("\n-- PSP NP fw status (vcn-p1j) --\n");

    CHECK(RB_PSPSTAT_FW_ID_VCN0 == 14 && RB_PSPSTAT_FW_ID_VCN1 == 42,
          "VCN NP firmware ids are 14 and 42");
    CHECK(RB_PSPSTAT_REC_BASE == 0xb08 && RB_PSPSTAT_REC_STRIDE == 0x64 &&
          RB_PSPSTAT_SLOT_BASE == 0x2ad8 && RB_PSPSTAT_SLOT_STRIDE == 4 &&
          RB_PSPSTAT_LIST_BASE == 0x2bb8 && RB_PSPSTAT_LIST_STRIDE == 0x28 &&
          RB_PSPSTAT_COUNT_OFF == 0x3450 &&
          RB_PSPSTAT_INIT_FLAGS_OFF == 0x3454 &&
          RB_PSPSTAT_SNAP_SPAN == 0x3454,
          "offsets match loaded X6800 _psp_np_fw_load/_psp_np_fw_init disassembly");
    CHECK(0x34a0u - RB_PSPSTAT_COUNT_OFF == 0x50u &&
          0x106cu - (RB_PSPSTAT_REC_BASE + RB_PSPSTAT_REC_STRIDE * 13u) == 0x50u &&
          0x2c08u - RB_PSPSTAT_LIST_BASE == 0x50u &&
          0x2b28u - RB_PSPSTAT_SLOT_BASE == 0x50u,
          "X6000 offsets are exactly 0x50 above the loaded X6800 layout");

    uint32_t off = 0;
    CHECK(rb_pspstat_rec_off(RB_PSPSTAT_FW_ID_VCN0, &off) == 0 && off == 0x101c,
          "id 14 status record is psp+0x101c");
    CHECK(rb_pspstat_rec_off(RB_PSPSTAT_FW_ID_VCN1, &off) == 0 && off == 0x1b0c,
          "id 42 status record is psp+0x1b0c");
    CHECK(rb_pspstat_rec_off(RB_PSPSTAT_FW_ID_MAX, &off) == 0 && off == 0x1fbc,
          "id 54 status record is psp+0x1fbc");
    CHECK(rb_pspstat_rec_off(0, &off) == -1 && rb_pspstat_rec_off(0x37, &off) == -1,
          "record id 0 and 0x37 refused");
    uint32_t keep = 0x5a5a5a5au;
    off = keep;
    CHECK(rb_pspstat_rec_off(0, &off) == -1 && off == keep,
          "refused record offset leaves output untouched");
    CHECK(rb_pspstat_rec_off(RB_PSPSTAT_FW_ID_VCN0, NULL) == -1,
          "null record output refused");

    CHECK(rb_pspstat_slot_off(RB_PSPSTAT_FW_ID_VCN0, &off) == 0 && off == 0x2b10,
          "id 14 completion slot is psp+0x2b10");
    CHECK(rb_pspstat_slot_off(RB_PSPSTAT_FW_ID_VCN1, &off) == 0 && off == 0x2b80,
          "id 42 completion slot is psp+0x2b80");
    CHECK(rb_pspstat_slot_off(RB_PSPSTAT_FW_ID_MAX, &off) == 0 && off == 0x2bb0,
          "id 54 completion slot stays below the list at 0x2bb8");
    CHECK(rb_pspstat_slot_off(0, &off) == -1 && rb_pspstat_slot_off(0x37, &off) == -1,
          "slot id 0 and 0x37 refused");
    CHECK(rb_pspstat_slot_off(RB_PSPSTAT_FW_ID_VCN0, NULL) == -1,
          "null slot output refused");

    CHECK(rb_pspstat_ptr_ok(0) == 0, "NULL PSP pointer refused");
    CHECK(rb_pspstat_ptr_ok(0xffffff7f80000000ull) == 0,
          "kext-symbol-floor pointer refused (RULES 19)");
    CHECK(rb_pspstat_ptr_ok(RB_PSPSTAT_KERNEL_PTR_FLOOR) == 1,
          "kalloc floor accepted");
    CHECK(rb_pspstat_ptr_ok(0xffffff8012345000ull) == 1,
          "ordinary kalloc pointer accepted");
    CHECK(rb_pspstat_ptr_ok(RB_PSPSTAT_KERNEL_PTR_CEIL - 1ull) == 1,
          "last pointer below ceiling accepted");
    CHECK(rb_pspstat_ptr_ok(RB_PSPSTAT_KERNEL_PTR_CEIL) == 0,
          "ceiling pointer refused");
    CHECK(rb_pspstat_ptr_ok(0xffffffffffffffffull) == 0,
          "all-ones pointer refused");

    CHECK(rb_pspstat_apple_ret(0) == 0, "status 0 -> API-equivalent ret 0");
    CHECK(rb_pspstat_apple_ret(4) == 4, "status 4 -> API-equivalent ret 4");
    CHECK(rb_pspstat_apple_ret(2) == 2, "status 2 -> API-equivalent ret 2");
    CHECK(rb_pspstat_apple_ret(1) == 2, "unknown non-zero status -> ret 2");
    CHECK(rb_pspstat_apple_ret(0xdeadbeefu) == 2, "garbage status -> ret 2");

    CHECK(rb_pspstat_verdict(0, 1) == RB_PSPSTAT_V_LOADED,
          "status 0 with a VCN list entry is LOADED");
    CHECK(rb_pspstat_verdict(0, 0) == RB_PSPSTAT_V_NO_ENTRY,
          "status 0 without a VCN list entry is NO_ENTRY, never LOADED");
    CHECK(rb_pspstat_verdict(2, 1) == RB_PSPSTAT_V_PENDING,
          "status 2 with entry is PENDING");
    CHECK(rb_pspstat_verdict(4, 1) == RB_PSPSTAT_V_FAILED,
          "status 4 with entry is FAILED");
    CHECK(rb_pspstat_verdict(4, 0) == RB_PSPSTAT_V_NO_ENTRY,
          "missing entry wins over status 4");
    CHECK(rb_pspstat_verdict(1, 1) == RB_PSPSTAT_V_OTHER,
          "unknown status with entry is OTHER");

    /* vcn-p1l: entry/exit snapshot over a bounded span. */
    static uint8_t buf[RB_PSPSTAT_SNAP_SPAN];
    rb_pspstat_snap_t snap;
    memset(buf, 0, sizeof(buf));
    uint32_t rc = rb_pspstat_snap_scan(buf, sizeof(buf), &snap);
    CHECK(rc == RB_PSPSTAT_OK && snap.refusal == RB_PSPSTAT_OK,
          "snapshot of zeroed PSP object succeeds");
    CHECK(snap.count == 0 && !snap.ok14 && !snap.ok42,
          "empty list reports count 0 and no VCN entries");
    CHECK(snap.status14 == 0 && snap.status42 == 0,
          "status records are still read when the list is empty");

    memset(buf, 0, sizeof(buf));
    uint32_t count = 2;
    memcpy(buf + RB_PSPSTAT_COUNT_OFF, &count, 4);
    uint32_t st14 = 0x11223344u, st42 = 0x55667788u;
    memcpy(buf + RB_PSPSTAT_REC_BASE + RB_PSPSTAT_REC_STRIDE * 13u, &st14, 4);
    memcpy(buf + RB_PSPSTAT_REC_BASE + RB_PSPSTAT_REC_STRIDE * 41u, &st42, 4);
    uint32_t id42 = 42, sz42 = 0xaaaa0001u;
    memcpy(buf + RB_PSPSTAT_LIST_BASE + RB_PSPSTAT_LIST_ID_OFF, &id42, 4);
    memcpy(buf + RB_PSPSTAT_LIST_BASE + RB_PSPSTAT_LIST_SIZE_OFF, &sz42, 4);
    uint32_t id14 = 14, sz14 = 0xbbbb0002u;
    const uint32_t e1 = RB_PSPSTAT_LIST_BASE + RB_PSPSTAT_LIST_STRIDE;
    memcpy(buf + e1 + RB_PSPSTAT_LIST_ID_OFF, &id14, 4);
    memcpy(buf + e1 + RB_PSPSTAT_LIST_SIZE_OFF, &sz14, 4);
    rc = rb_pspstat_snap_scan(buf, sizeof(buf), &snap);
    CHECK(rc == RB_PSPSTAT_OK && snap.count == 2,
          "snapshot reads the list count");
    CHECK(snap.ok14 == 1 && snap.size14 == sz14 && snap.status14 == st14,
          "id 14 entry ok/size and status record decoded");
    CHECK(snap.ok42 == 1 && snap.size42 == sz42 && snap.status42 == st42,
          "id 42 entry ok/size and status record decoded (entry 0)");

    /* vcn-p1p: a real X6800 post-_psp_np_fw_init object.  New offsets carry
     * count 16, status 2 (id14/id42) and two list entries; the old X6000
     * status offsets hold a sentinel that must never be reported. */
    memset(buf, 0, sizeof(buf));
    uint32_t xcnt = 16, xst = RB_PSPSTAT_ST_SUBMITTED;
    uint32_t xid14 = RB_PSPSTAT_FW_ID_VCN0, xid42 = RB_PSPSTAT_FW_ID_VCN1;
    uint32_t xsz14 = 574800u, xsz42 = 574800u;
    uint32_t old_sentinel = 0xdeadbeefu;
    memcpy(buf + 0x3450, &xcnt, 4);
    memcpy(buf + 0x101c, &xst, 4);
    memcpy(buf + 0x1b0c, &xst, 4);
    memcpy(buf + 0x2bb8 + RB_PSPSTAT_LIST_ID_OFF, &xid14, 4);
    memcpy(buf + 0x2bb8 + RB_PSPSTAT_LIST_SIZE_OFF, &xsz14, 4);
    memcpy(buf + 0x2bb8 + RB_PSPSTAT_LIST_STRIDE + RB_PSPSTAT_LIST_ID_OFF, &xid42, 4);
    memcpy(buf + 0x2bb8 + RB_PSPSTAT_LIST_STRIDE + RB_PSPSTAT_LIST_SIZE_OFF, &xsz42, 4);
    memcpy(buf + 0x106c, &old_sentinel, 4);
    memcpy(buf + 0x1b5c, &old_sentinel, 4);
    rc = rb_pspstat_snap_scan(buf, sizeof(buf), &snap);
    CHECK(rc == RB_PSPSTAT_OK && snap.refusal == RB_PSPSTAT_OK &&
          snap.count == 16,
          "X6800 post-init count is read at psp+0x3450");
    CHECK(snap.ok14 == 1 && snap.status14 == RB_PSPSTAT_ST_SUBMITTED &&
          snap.size14 == 574800u &&
          snap.ok42 == 1 && snap.status42 == RB_PSPSTAT_ST_SUBMITTED &&
          snap.size42 == 574800u,
          "X6800 post-init id14/id42 decode at 0x101c/0x1b0c, not old 0x106c/0x1b5c");
    CHECK(snap.status14 != old_sentinel && snap.status42 != old_sentinel,
          "old X6000 status offsets are never reported");

    count = RB_PSPSTAT_LIST_CAP + 1u;
    memcpy(buf + RB_PSPSTAT_COUNT_OFF, &count, 4);
    rc = rb_pspstat_snap_scan(buf, sizeof(buf), &snap);
    CHECK(rc == RB_PSPSTAT_E_COUNT && snap.refusal == RB_PSPSTAT_E_COUNT &&
          snap.count == RB_PSPSTAT_LIST_CAP + 1u,
          "count above 0x37 refused with E_COUNT and value published");
    CHECK(snap.ok14 == 0 && snap.ok42 == 0,
          "refused count scans no entries");

    rc = rb_pspstat_snap_scan(buf, RB_PSPSTAT_COUNT_OFF + 3u, &snap);
    CHECK(rc == RB_PSPSTAT_E_SPAN && snap.refusal == RB_PSPSTAT_E_SPAN &&
          snap.count == 0,
          "span shorter than the count dword refused with E_SPAN, count 0");

    rc = rb_pspstat_snap_scan(NULL, sizeof(buf), &snap);
    CHECK(rc == RB_PSPSTAT_E_ARG, "null snapshot base refused");
    rc = rb_pspstat_snap_scan(buf, sizeof(buf), NULL);
    CHECK(rc == RB_PSPSTAT_E_ARG, "null snapshot output refused");

    /* vcn-p1n: _psp_np_fw_init wrapper decode. */
    CHECK(rb_pspstat_same_obj((const void *)0, 0) == 0,
          "NULL psp is never the same object as a zero seen pointer");
    CHECK(rb_pspstat_same_obj((const void *)0, 0xffffff8012345000ull) == 0,
          "NULL psp is never the same object as a real seen pointer");
    CHECK(rb_pspstat_same_obj((const void *)0xffffff8012345000ull,
                              0xffffff8012345000ull) == 1,
          "matching psp objects report same_obj 1");
    CHECK(rb_pspstat_same_obj((const void *)0xffffff8012345000ull,
                              0xffffff8012346000ull) == 0,
          "different psp objects report same_obj 0");
    CHECK(rb_pspstat_same_obj((const void *)0xffffff8012345000ull, 0) == 0,
          "unseen pointer (0) is not the same object");
    CHECK(rb_pspstat_init_verdict(0, RB_PSPSTAT_ST_SUBMITTED) == RB_PSPSTAT_INIT_V_RAN,
          "post status 2 with count 0 means init ran on an empty list");
    CHECK(rb_pspstat_init_verdict(RB_PSPSTAT_LIST_CAP, RB_PSPSTAT_ST_SUBMITTED) ==
          RB_PSPSTAT_INIT_V_RAN,
          "post status 2 at list capacity still means init ran");
    CHECK(rb_pspstat_init_verdict(0, 0) == RB_PSPSTAT_INIT_V_NOT_RUN,
          "zero status with count 0 means init did not run");
    CHECK(rb_pspstat_init_verdict(0, 1) == RB_PSPSTAT_INIT_V_OTHER,
          "unknown status is OTHER, never a PSP verdict");
    CHECK(rb_pspstat_init_verdict(RB_PSPSTAT_LIST_CAP + 1u,
                                  RB_PSPSTAT_ST_SUBMITTED) == RB_PSPSTAT_INIT_V_OTHER,
          "count above capacity with status 2 is OTHER, not RAN");

    return fails;
}
