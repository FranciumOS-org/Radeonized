/* pcicfg_test.c: the PCI config-space instrument's pure decisions (3pci).
 *
 * Each case pins one guard in src/common/rb_pcicfg.h (labels P1..P6 there):
 *   P1  D-state is PMCSR bits 1:0 only.
 *   P2  a PMCSR word is NONE without the capability.
 *   P3  NONE is 0xFFFFFFFF.
 *   P4  a VID word is NULL_PROVIDER without a provider.
 *   P5  NULL_PROVIDER is 0xFFFFFFFE, distinct from 0xFFFF and 0.
 *   P6  the D-state word is NONE without the capability, not the raw 0.
 */
#include <stdio.h>
#include <stdint.h>

#include "../../src/common/rb_pcicfg.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) {
        printf("FAIL pcicfg: %s\n", what);
        fails++;
    }
}

static void case_dstate(void) {
    /* P1: the two power-state bits, nothing else. */
    ck(rb_pcicfg_dstate(0x0000u) == 0, "PMCSR 0x0000 is D0 (P1)");
    ck(rb_pcicfg_dstate(0x0003u) == 3, "PMCSR 0x0003 is D3hot (P1)");
    ck(rb_pcicfg_dstate(0x0001u) == 1, "PMCSR 0x0001 is D1 (P1)");
    ck(rb_pcicfg_dstate(0x0002u) == 2, "PMCSR 0x0002 is D2 (P1)");
    ck(rb_pcicfg_dstate(0x8003u) == 3,
       "PME_Status bit 15 does not leak into D-state (P1)");
    ck(rb_pcicfg_dstate(0x0008u) == 0,
       "a data-select bit above bit 1 does not leak (P1)");
    ck(rb_pcicfg_dstate(0x0004u) == 0,
       "PMCSR bit 2 (reserved) does not leak (P1)");
}

static void case_pmcsr_word(void) {
    /* P2: with the capability, the register itself. */
    ck(rb_pcicfg_pmcsr_word(1, 0x0003u) == 0x0003u,
       "capability present: PMCSR published as read (P2)");
    ck(rb_pcicfg_pmcsr_word(1, 0x0000u) == 0x0000u,
       "capability present, PMCSR zero: published as zero, not NONE (P2)");
    /* P2 + P3: without it, NONE - so a 0xFFFF reading is not confused with it. */
    ck(rb_pcicfg_pmcsr_word(0, 0x0003u) == 0xFFFFFFFFu,
       "no capability: NONE, not the raw read (P2)");
    ck(rb_pcicfg_pmcsr_word(0, 0x0000u) == 0xFFFFFFFFu,
       "no capability, raw zero: still NONE (P2)");
    ck(rb_pcicfg_pmcsr_word(1, 0xFFFFu) == 0xFFFFu,
       "capability present, PMCSR 0xFFFF: published as 0xFFFF (P3)");
    ck(RB_PCICFG_NONE == 0xFFFFFFFFu, "NONE is 0xFFFFFFFF (P3)");
}

static void case_dstate_word(void) {
    /* P6: the D-state word is NONE without the capability, not a legal 0. */
    ck(rb_pcicfg_dstate_word(1, 0x0000u) == 0,
       "capability present, D0: published as 0 (P6)");
    ck(rb_pcicfg_dstate_word(1, 0x0003u) == 3,
       "capability present, D3hot: published as 3 (P6)");
    ck(rb_pcicfg_dstate_word(1, 0x8003u) == 3,
       "capability present, PME set: still 3 (P1 through the word)");
    ck(rb_pcicfg_dstate_word(0, 0x0000u) == 0xFFFFFFFFu,
       "no capability, raw 0: NONE, not D0 (P6)");
    ck(rb_pcicfg_dstate_word(0, 0x0003u) == 0xFFFFFFFFu,
       "no capability, raw 3: NONE, not D3hot (P6)");
}

static void case_vid_word(void) {
    /* P4 + P5: a provider's reading is published as read. */
    ck(rb_pcicfg_vid_word(1, 0x1002u) == 0x1002u,
       "provider present: VID published as read (P4)");
    ck(rb_pcicfg_vid_word(1, 0x0000u) == 0u,
       "provider present, read returned 0: published as 0 (P5)");
    ck(rb_pcicfg_vid_word(1, 0xFFFFu) == 0xFFFFu,
       "provider present, read 0xFFFF (off the bus): published as 0xFFFF (P5)");
    /* P4: no provider is NULL_PROVIDER, whatever the read would have been. */
    ck(rb_pcicfg_vid_word(0, 0x1002u) == 0xFFFFFFFEu,
       "no provider: NULL_PROVIDER, not the raw value (P4)");
    ck(rb_pcicfg_vid_word(0, 0x0000u) == 0xFFFFFFFEu,
       "no provider, raw 0: NULL_PROVIDER, not 0 (P4)");
    ck(rb_pcicfg_vid_word(0, 0xFFFFu) == 0xFFFFFFFEu,
       "no provider, raw 0xFFFF: NULL_PROVIDER, not 0xFFFF (P4)");
    /* P5: the three readings a reader must tell apart. */
    ck(RB_PCICFG_NULL_PROVIDER == 0xFFFFFFFEu, "NULL_PROVIDER is 0xFFFFFFFE (P5)");
    ck(RB_PCICFG_NULL_PROVIDER != 0xFFFFu, "NULL_PROVIDER is not 0xFFFF (P5)");
    ck(RB_PCICFG_NULL_PROVIDER != 0u, "NULL_PROVIDER is not 0 (P5)");
}

int pcicfg_tests(void) {
    fails = 0;
    case_dstate();
    case_pmcsr_word();
    case_dstate_word();
    case_vid_word();
    if (fails == 0)
        printf("pcicfg: ok\n");
    return fails;
}
