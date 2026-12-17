/* rb_pcicfg.h - the PCI config-space instrument's pure decisions (3pci).
 *
 * WHY. Our display registers (OTG, HUBP, DMU) read 0xFFFFFFFF from about 45 s
 * into a boot. Config-space reads still work when BAR decode is off, so they
 * can tell the cases apart: did the whole device lose memory decode, go to a
 * low power state, or leave the bus - or is only the display block gated?
 * The kext samples VID/DID/CMD/BAR0/BAR5 and the PM capability; this file
 * holds the decisions that turn raw reads into published words, so hosttest
 * decides them too (rule 14: a missing reading is a code, never a zero).
 *
 * WHAT IS PUBLISHED, AND WHAT IT MEANS.
 *   VID 0xFFFF            the read happened and the device is off the bus
 *   VID 0xFFFFFFFE        there was no provider: the sampler did not read
 *   PMCSR 0xFFFFFFFF      no PM capability was found (see RBFBPciPmValid)
 *   DSTATE 0xFFFFFFFF     the same, for the D-state word
 *   DSTATE 0 / 3          D0 / D3hot (PMCSR bits 1:0)
 *
 * PURE. No kernel calls, no allocation. The kext passes raw values in and
 * publishes what comes back.
 *
 * BREAK-IT GUARDS (rule 48), one per guard, labels cited in the test:
 *   P1  the D-state is the low two bits only (PMCSR bit 15 PME_Status and the
 *       other bits must not leak into it).
 *   P2  a PMCSR word is NONE when there is no capability, never the raw read.
 *   P3  NONE is 0xFFFFFFFF, distinct from a 16-bit reading.
 *   P4  a VID word is NULL_PROVIDER when there is no provider, never the raw
 *       read.
 *   P5  NULL_PROVIDER is 0xFFFFFFFE, distinct from 0xFFFF (off the bus) and
 *       from 0 (a read that returned zero).
 *   P6  the D-state word is NONE when there is no capability, even though the
 *       raw PMCSR value would be a legal 0.
 */
#ifndef RB_PCICFG_H
#define RB_PCICFG_H

#include <stdint.h>

#define RB_PCICFG_NONE           0xFFFFFFFFu   /* no capability: no reading    */
#define RB_PCICFG_NULL_PROVIDER  0xFFFFFFFEu   /* no IOPCIDevice: nothing read */

/* PMCSR bits 1:0 - the power state. 0 = D0, 3 = D3hot. */
static inline uint32_t rb_pcicfg_dstate(uint32_t pmcsr)
{
    return pmcsr & 0x3u;
}

/* The PMCSR word as published: the 16-bit register when the capability was
 * found, NONE when it was not. */
static inline uint64_t rb_pcicfg_pmcsr_word(int pm_valid, uint16_t pmcsr)
{
    return pm_valid ? (uint64_t)pmcsr : (uint64_t)RB_PCICFG_NONE;
}

/* The D-state word as published: the two power-state bits when the capability
 * was found, NONE when it was not. */
static inline uint64_t rb_pcicfg_dstate_word(int pm_valid, uint16_t pmcsr)
{
    return pm_valid ? (uint64_t)rb_pcicfg_dstate(pmcsr) : (uint64_t)RB_PCICFG_NONE;
}

/* The VID word as published: the 16-bit vendor ID when there was a provider
 * to read, NULL_PROVIDER when there was not. */
static inline uint64_t rb_pcicfg_vid_word(int have_provider, uint16_t vid)
{
    return have_provider ? (uint64_t)vid : (uint64_t)RB_PCICFG_NULL_PROVIDER;
}

#endif /* RB_PCICFG_H */
