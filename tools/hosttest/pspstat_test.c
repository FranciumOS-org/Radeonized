/* SPDX-License-Identifier: MIT */
/* vcn-p1j: rb_pspstat.h against the 25G429 PSP field offsets and decoding. */
#include <stdio.h>
#include <stdint.h>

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
    CHECK(RB_PSPSTAT_REC_BASE == 0xb58 && RB_PSPSTAT_REC_STRIDE == 0x64 &&
          RB_PSPSTAT_SLOT_BASE == 0x2b28 && RB_PSPSTAT_SLOT_STRIDE == 4 &&
          RB_PSPSTAT_LIST_BASE == 0x2c08 && RB_PSPSTAT_LIST_STRIDE == 0x28 &&
          RB_PSPSTAT_COUNT_OFF == 0x34a0,
          "offsets match _psp_np_fw_load/_psp_np_fw_init disassembly");

    uint32_t off = 0;
    CHECK(rb_pspstat_rec_off(RB_PSPSTAT_FW_ID_VCN0, &off) == 0 && off == 0x106c,
          "id 14 status record is psp+0x106c");
    CHECK(rb_pspstat_rec_off(RB_PSPSTAT_FW_ID_VCN1, &off) == 0 && off == 0x1b5c,
          "id 42 status record is psp+0x1b5c");
    CHECK(rb_pspstat_rec_off(RB_PSPSTAT_FW_ID_MAX, &off) == 0 && off == 0x200c,
          "id 54 status record is psp+0x200c");
    CHECK(rb_pspstat_rec_off(0, &off) == -1 && rb_pspstat_rec_off(0x37, &off) == -1,
          "record id 0 and 0x37 refused");
    uint32_t keep = 0x5a5a5a5au;
    off = keep;
    CHECK(rb_pspstat_rec_off(0, &off) == -1 && off == keep,
          "refused record offset leaves output untouched");
    CHECK(rb_pspstat_rec_off(RB_PSPSTAT_FW_ID_VCN0, NULL) == -1,
          "null record output refused");

    CHECK(rb_pspstat_slot_off(RB_PSPSTAT_FW_ID_VCN0, &off) == 0 && off == 0x2b60,
          "id 14 completion slot is psp+0x2b60");
    CHECK(rb_pspstat_slot_off(RB_PSPSTAT_FW_ID_VCN1, &off) == 0 && off == 0x2bd0,
          "id 42 completion slot is psp+0x2bd0");
    CHECK(rb_pspstat_slot_off(RB_PSPSTAT_FW_ID_MAX, &off) == 0 && off == 0x2c00,
          "id 54 completion slot stays below the list at 0x2c08");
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

    return fails;
}
