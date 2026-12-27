// SPDX-License-Identifier: MIT
/* 3bnd-gj: the internal panel's hardware cursor (DCN pipe 0). Register values and
 * order are in src/common/rb_cursor.h; this is the mechanism.
 *
 * -rbgpufbcursor (a default, 3bnd-gr) offers the capability and turns it on;
 * RBFBCursor=0 at runtime (tools/fbcursor.m) stops it, =1 restarts it. Until the
 * video memory is known to be reserved, images are refused (software cursor).
 *
 * setCursorImage/setCursorState run under IOGraphics' shared-memory semaphore:
 * memory and register stores only, no allocation, log or setProperty. */
#include <IOKit/IOPlatformExpert.h>   /* 3bnd-gr: the console size */
#include "RBAMDFramebuffer.hpp"
#include <IOKit/IOLib.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <pexpert/pexpert.h>

#define LOG(fmt, ...) IOLog("RBAMDFramebuffer: " fmt "\n", ##__VA_ARGS__)

namespace {
constexpr uint32_t kSeg2 = 0x34c0u;              /* DMU segment 2 */
constexpr size_t   kScratch = RB_CUR_BUF_BYTES;  /* 256x256 ARGB */
/* why the capability or an image was refused */
enum { kCurOk = 0, kCurNoRegs = 1, kCurNoVram = 2, kCurNoMem = 3, kCurFbBase = 4,
       kCurDial = 5, kCurNoReserve = 6, kCurConvert = 7, kCurSize = 8 };
}

void RBAMDFramebuffer::curWrite(uint32_t reg, uint32_t v)
{
    hubpRegs[kSeg2 + reg] = v;
}

uint32_t RBAMDFramebuffer::curRead(uint32_t reg)
{
    return hubpRegs[kSeg2 + reg];
}

void RBAMDFramebuffer::curSetup(void)
{
    curOffered = false;
    if (!argEnabled("-rbgpufbcursor")) { return; }     /* 3bnd-gr: default on */
    if (!hubpReady || !hubpRegs || hubpIndex != 0u || !pci) { curWhy = kCurNoRegs; return; }
    /* The buffer's bus address is the frame buffer's base plus our offset, so
     * the firmware's surface must be that base (MC 0xF4_00000000 here). */
    if ((hubpOrig >> 32) != 0xF4u || (hubpOrig & 0xFFFFFFu) != 0u) { curWhy = kCurFbBase; return; }
    /* 3bnd-gr: the spot follows the boot picture's size; the plugin reserves it
     * from the same number and publishes how far it reached. */
    PE_Video v {};
    getPlatform()->getConsoleInfo(&v);
    curOff = rb_cursor_vram_off(static_cast<uint64_t>(v.v_rowBytes) * v.v_height);
    if (curOff == 0u || curOff < static_cast<uint64_t>(geoW) * geoH * 4u) { curWhy = kCurNoVram; return; }
    curMc = hubpOrig + curOff;

    IODeviceMemory *bar0 = pci->getDeviceMemoryWithRegister(kIOPCIConfigBaseAddress0);
    IODeviceMemory *sub = bar0 ? IODeviceMemory::withSubRange(
        bar0, curOff, RB_CUR_BUFS * RB_CUR_BUF_BYTES) : nullptr;
    if (sub) {
        curMap = sub->map(kIOMapWriteCombineCache);
        sub->release();
    }
    if (!curMap) { curWhy = kCurNoVram; return; }
    curVram = reinterpret_cast<volatile uint32_t *>(curMap->getVirtualAddress());

    curScratch = static_cast<uint32_t *>(IOMallocAligned(kScratch, PAGE_SIZE));
    if (!curScratch) { curWhy = kCurNoMem; return; }
    curRefKHz = 48000u;
    /* The measured pixel clock; else a 144 Hz raster with its blanking. */
    curPixKHz = modeClkHz ? modeClkHz / 1000u
                          : static_cast<uint32_t>(static_cast<uint64_t>(geoW) * geoH * 160u / 1000u);
    curOffered = true;
    curOn = true;              /* 3bnd-gq: proven; RBFBCursor=0 turns it off */
    LOG("3bnd-gj: hardware cursor offered and on; RBFBCursor=0 turns it off");
}

void RBAMDFramebuffer::curHwOff(void)
{
    if (!curLive || !hubpReady || !hubpRegs) { return; }
    curWrite(RB_CUR_CNVC, rb_cursor_cnvc(curRead(RB_CUR_CNVC), 0));
    curWrite(RB_CUR_CONTROL, rb_cursor_control(curRead(RB_CUR_CONTROL), curCls, 0));
    curLive = false;
}

/* Everything that does not depend on the position. */
void RBAMDFramebuffer::curAttributes(void)
{
    const uint64_t mc = curMc + (uint64_t)curBuf * RB_CUR_BUF_BYTES;
    curWrite(RB_CUR_ADDR_HI, (uint32_t)(mc >> 32));
    curWrite(RB_CUR_ADDR, (uint32_t)mc);
    curWrite(RB_CUR_SIZE, (curCls << 16) | curCls);
    curWrite(RB_CUR_SETTINGS, RB_CUR_SETTINGS_VAL);
    curWrite(RB_CUR_CONTROL, rb_cursor_control(curRead(RB_CUR_CONTROL), curCls, curLive));
    curWrite(RB_CUR_CNVC, rb_cursor_cnvc(curRead(RB_CUR_CNVC), curLive));
}

IOReturn RBAMDFramebuffer::setCursorImage(void *cursorImage)
{
    if (!curOffered) { return kIOReturnUnsupported; }

    IOHardwareCursorDescriptor desc;
    IOHardwareCursorInfo info;
    bzero(&desc, sizeof(desc));
    bzero(&info, sizeof(info));
    desc.majorVersion = kHardwareCursorDescriptorMajorVersion;
    desc.minorVersion = kHardwareCursorDescriptorMinorVersion;
    desc.width = RB_CUR_MAX;
    desc.height = RB_CUR_MAX;
    desc.bitDepth = 32;
    desc.supportedSpecialEncodings = kTransparentEncodedPixel;
    info.majorVersion = kHardwareCursorInfoMajorVersion;
    info.minorVersion = kHardwareCursorInfoMinorVersion;
    info.hardwareCursorData = reinterpret_cast<UInt8 *>(curScratch);

    /* Called even while off: at open IOGraphics passes 0 and reads our format
     * from this call. */
    const bool converted = convertCursorImage(cursorImage, &desc, &info);
    curImages++;
    const uint32_t cls = converted
        ? rb_cursor_class(info.cursorWidth, info.cursorHeight) : 0u;
    const int why = !converted ? kCurConvert : (!cls ? kCurSize :
                    (!curOn ? kCurDial : (!curReserved ? kCurNoReserve : kCurOk)));
    if (why != kCurOk) {
        /* IOGraphics draws this one in software: ours must not stay on top. */
        curRefused++;
        curWhy = why;
        curImageOk = false;
        curHwOff();
        return kIOReturnUnsupported;
    }

    curBuf ^= 1u;       /* never rewrite the buffer being scanned */
    rb_cursor_blit(curVram + curBuf * (RB_CUR_BUF_BYTES / 4u), curScratch,
                   info.cursorWidth, info.cursorHeight, cls);
    __asm__ volatile("sfence" ::: "memory");
    curCls = cls;
    curImageOk = true;
    curWhy = kCurOk;
    curWritten++;
    curAttributes();
    return kIOReturnSuccess;
}

IOReturn RBAMDFramebuffer::setCursorState(SInt32 x, SInt32 y, bool visible)
{
    if (!curOffered) { return kIOReturnUnsupported; }
    curStates++;
    if (!curOn || !curImageOk) { curHwOff(); return kIOReturnUnsupported; }

    curLastX = x;
    curLastY = y;
    curLastScaled = scaledActive;
    curLastActiveW = geoW;
    curLastActiveH = geoH;
    if (scaledActive && scaledActiveSlot < RB_B3_MAX_MODES) {
        curLastActiveW = scaledSlots[scaledActiveSlot].scaled_w;
        curLastActiveH = scaledSlots[scaledActiveSlot].scaled_h;
    }
    /* 3bnd-ib: IOGraphics passes backing coordinates (2x logical). The cursor
     * plane shares DPP's scaling, so do not scale the position again; only
     * widen the clamp bounds to the active backing dimensions. */
    uint32_t screen_w = geoW, screen_h = geoH;
    if (scaledActive && scaledActiveSlot < RB_B3_MAX_MODES) {
        screen_w = scaledSlots[scaledActiveSlot].scaled_w;
        screen_h = scaledSlots[scaledActiveSlot].scaled_h;
    }
    const struct rb_cursor_pos p =
        rb_cursor_place(x, y, curCls, curCls, screen_w, screen_h, visible ? 1 : 0);
    if (!p.enable) { curHwOff(); return kIOReturnSuccess; }

    /* The chip forgets across a sleep; the image in video memory does not. */
    const bool lost = curRead(RB_CUR_ADDR) !=
                      (uint32_t)(curMc + (uint64_t)curBuf * RB_CUR_BUF_BYTES);
    curWrite(RB_CUR_POSITION, p.position);
    curWrite(RB_CUR_HOT_SPOT, p.hot_spot);
    curWrite(RB_CUR_DST_OFFSET, rb_cursor_dst_x(p.src_x, curRefKHz, curPixKHz));
    if (!curLive || lost) {
        curLive = true;
        curAttributes();
    }
    return kIOReturnSuccess;
}

bool RBAMDFramebuffer::curDial(OSDictionary *dict)
{
    bool hit = false;
    OSNumber *n = OSDynamicCast(OSNumber, dict->getObject("RBFBCursor"));
    if (n) {
        curOn = n->unsigned32BitValue() != 0u;
        if (!curOn) { curImageOk = false; curHwOff(); }
        hit = true;
    }
    n = OSDynamicCast(OSNumber, dict->getObject("RBFBCurRefKHz"));
    if (n) { curRefKHz = n->unsigned32BitValue(); hit = true; }
    /* The cursor's fetch deadline. Left alone unless dialled. */
    n = OSDynamicCast(OSNumber, dict->getObject("RBFBCurTtu0"));
    if (n && curOffered) { curWrite(RB_CUR_TTU0, n->unsigned32BitValue()); hit = true; }
    n = OSDynamicCast(OSNumber, dict->getObject("RBFBCurTtu1"));
    if (n && curOffered) { curWrite(RB_CUR_TTU1, n->unsigned32BitValue()); hit = true; }
    if (hit) { curPublish(); }
    return hit;
}

/* From the publisher (never from the cursor calls). */
void RBAMDFramebuffer::curPublish(void)
{
    if (!curOffered) {
        setProperty("RBFBCurWhy", (unsigned long long)curWhy, 32);
        return;
    }
    /* The buffers are ours only if the plugin widened Apple's permanent
     * reservation over them (rule 38: the two halves check each other). */
    if (!curReserved) {
        if (OSDictionary *match = IOService::serviceMatching("RembrandtGPUPeer")) {
            IOService *peer = IOService::copyMatchingService(match);
            match->release();
            if (peer) {
                OSObject *o = peer->copyProperty("RBGPUDiag");
                if (OSDictionary *d = OSDynamicCast(OSDictionary, o)) {
                    OSNumber *a = OSDynamicCast(OSNumber, d->getObject("dmubrgn_resv1"));
                    OSNumber *b = OSDynamicCast(OSNumber, d->getObject("dmubrgn_resv2"));
                    OSNumber *c = OSDynamicCast(OSNumber, d->getObject("resv_perm"));
                    curReserved = a && b && c && a->unsigned32BitValue() == 1u &&
                                  b->unsigned32BitValue() == 1u &&
                                  c->unsigned64BitValue() >= curOff + RB_CUR_RESV_BYTES;
                }
                if (o) { o->release(); }
                peer->release();
            }
        }
    }
    /* Until the first write, does anyone else write here? 64 samples. */
    if (curWritten == 0u) {
        uint32_t sig = 0u;
        for (uint32_t i = 0; i < 64u; i++) {
            sig = (sig << 5 | sig >> 27) ^ curVram[i * (RB_CUR_BUFS * RB_CUR_BUF_BYTES / 4u / 64u)];
        }
        if (curSigSeen && sig != curSig) { curSigChanges++; }
        curSig = sig;
        curSigSeen = true;
    }

    char s[256];
    snprintf(s, sizeof(s), "on=%d reserved=%d live=%d why=%d images=%llu written=%llu "
             "refused=%llu states=%llu cls=%u sig=%08x sig_changes=%u",
             curOn, curReserved, curLive, curWhy, curImages, curWritten, curRefused,
             curStates, curCls, curSig, curSigChanges);
    setProperty("RBFBCurState", s);
    snprintf(s, sizeof(s), "raw=%d,%d scaled=%d active=%ux%u scan=%ux%u",
             (int)curLastX, (int)curLastY, curLastScaled ? 1 : 0,
             (unsigned)curLastActiveW, (unsigned)curLastActiveH,
             (unsigned)geoW, (unsigned)geoH);
    setProperty("RBFBCurRaw", s);
    snprintf(s, sizeof(s), "ctl=%08x addr=%08x hi=%x size=%08x pos=%08x hot=%08x dst=%x "
             "set=%x ttu0=%08x ttu1=%08x cnvc=%08x hubp=%08x",
             curRead(RB_CUR_CONTROL), curRead(RB_CUR_ADDR), curRead(RB_CUR_ADDR_HI),
             curRead(RB_CUR_SIZE), curRead(RB_CUR_POSITION), curRead(RB_CUR_HOT_SPOT),
             curRead(RB_CUR_DST_OFFSET), curRead(RB_CUR_SETTINGS), curRead(RB_CUR_TTU0),
             curRead(RB_CUR_TTU1), curRead(RB_CUR_CNVC), curRead(0x05f3u));
    setProperty("RBFBCurPipe0", s);
    snprintf(s, sizeof(s), "ctl=%08x addr=%08x hi=%x size=%08x pos=%08x hot=%08x dst=%x "
             "set=%x ttu0=%08x ttu1=%08x cnvc=%08x hubp=%08x",
             curRead(RB_CUR1_CONTROL), curRead(RB_CUR1_ADDR), curRead(RB_CUR1_ADDR_HI),
             curRead(RB_CUR1_SIZE), curRead(RB_CUR1_POSITION), curRead(RB_CUR1_HOT_SPOT),
             curRead(RB_CUR1_DST_OFFSET), curRead(RB_CUR1_SETTINGS), curRead(RB_CUR1_TTU0),
             curRead(RB_CUR1_TTU1), curRead(RB_CUR1_CNVC), curRead(0x06cfu));
    setProperty("RBFBCurPipe1", s);
}

void RBAMDFramebuffer::curTeardown(void)
{
    curHwOff();
    curOffered = false;
    curVram = nullptr;
    if (curMap) { curMap->release(); curMap = nullptr; }
    if (curScratch) { IOFreeAligned(curScratch, kScratch); curScratch = nullptr; }
}
