/* rb_defaults.h - which boot-args are ON when nothing is in boot-args (2xw).
 *
 * Until 2xw every feature was opt-in: a working desktop needed forty-five
 * `-rbgpu*` tokens in boot-args and five NVRAM one-shots re-armed by hand
 * before every boot. That was right while each one could hang the machine. It
 * is wrong now that the configuration has been stable for boots 215-231: the
 * machine is a daily driver and the daily driver's configuration should be the
 * default.
 *
 * So this table IS that configuration - the exact token set boot 231 ran
 * with, nothing added and nothing dropped, copied from `nvram boot-args` so a
 * default boot is byte-for-byte the configuration that was measured, not a
 * tidied-up guess at it.
 *
 * Every entry is turned OFF by its own negative token, derived mechanically by
 * `rb_off_token()`: `-rbgpufbhubp` -> `-rbgpunofbhubp`, and for the two
 * entries that are already negative, `-rbgpunocgcg` -> `-rbgpucgcg`. Nothing
 * here needs a positive token any more, but one still works: a token in
 * boot-args that is already the default is simply redundant, which is what
 * makes this change safe to install without editing boot-args first.
 *
 * `-rbgpustock` turns every entry off at once, and `-rbgpuoff` additionally
 * stops the plugin and makes the framebuffer decline the panel. Those two are
 * the rescue, and rule 38 is why the framebuffer has to honour them: the panel
 * taken with no accelerator underneath freezes on the last frame drawn.
 *
 * Freestanding and pure: no kernel headers, no allocation, no I/O. The
 * hosttest checks the whole table, including that no derived negative token
 * collides with or prefixes another token (rule 30, which is about our own
 * greps - the kernel's own parse is exact).
 */
#ifndef RB_DEFAULTS_H
#define RB_DEFAULTS_H

#include <stddef.h>

#define RB_PREFIX     "-rbgpu"
#define RB_PREFIX_LEN 6

/* The configuration of boot 231, which is the one that works. Grouped the way
 * the project reasons about it; the order has no meaning to the lookup. */
static const char *const rb_default_on_tokens[] = {
    /* the accelerator: ring, page tables, SMU/PSP bring-up, the CP-halt fix */
    "-rbgpusync570", "-rbgpuspoofttl", "-rbgpupsphw", "-rbgpusmubringup",
    "-rbgpustampwait", "-rbgpuptbase", "-rbgpuptfix", "-rbgpugrbmfix",
    "-rbgpurlcsub", "-rbgpunogates", "-rbgpunocgcg", "-rbgpunopg",
    "-rbgpupdeenc",
    "-rbgpuvramadj", "-rbgpuvmpteng1", "-rbgpuforce1b", "-rbgpusdmaone",
    "-rbgpuforceenable", "-rbgpumewatch", "-rbgpuautoloadtruth",
    /* the display chain, in the order it was built */
    "-rbgpudisplaypipe", "-rbgpuvbl", "-rbgpuvblpump", "-rbgpufbvbl",
    "-rbgpufbvram", "-rbgpufbaccel", "-rbgpuiop", "-rbgpuagdc",
    "-rbgpuagdccaps", "-rbgpuownfb", "-rbgpufbaty", "-rbgpufbamtr",
    "-rbgpufbhubp", "-rbgpufbflipall", "-rbgpufbflippend", "-rbgpufbnotready",
    "-rbgpufbotgany", "-rbgpufbretire", "-rbgpufbpoll", "-rbgpuschedtick",
    /* 3rgr-f: the 60 Hz display mode, default-on, because a Mac whose Display
     * settings offer no refresh rate at all reads as a broken driver to every
     * user who is not reading this file. 2y6 made it opt-in for a reason that
     * has to be answered rather than waved past: ADVERTISING is the risk, not
     * the register write - a second mode changes what WindowServer sees at the
     * moment the framebuffer comes up, and 2xx is the standing lesson in what
     * a WindowServer that dislikes its framebuffer costs to diagnose.
     *
     * What answers it is that 2y6 built the failure path first. On ANY refusal
     * the table collapses back to the single 143.836 Hz mode the last six
     * milestones were measured on, rather than advertising a mode it cannot
     * deliver, and the hosttest asserts the table reproduces that constant bit
     * for bit so a silent retime of the compositor fails the BUILD. The
     * refusals are numbered 20..27 and published. So the default-on failure
     * mode is "the machine behaves exactly as it did before", which is the
     * only failure mode that makes a default acceptable.
     *
     * NOT -rbgpufbdrr. That one writes V_TOTAL_MIN/MAX once, holds ~60 Hz for
     * a few seconds and reverts unconditionally; it is a measurement and it
     * never touches getDisplayModeCount(), so defaulting it on would blink
     * every user's panel after login and still offer no picker. The two are
     * mutually exclusive and drrSetup() declines with refusal 27 while this is
     * armed, which is now the common case - that is by design, 2y6 chose it so
     * that a refusal can never mean two things, and it is why -rbgpufbdrr
     * stays opt-in.
     *
     * Disarm is the derived "-rbgpunofbmodes", checked both directions against
     * every -rbgpu token in the tree for rule 30, plus -rbgpustock/-rbgpuoff
     * and an unmeasured OS, all of which argOn() already honours. */
    "-rbgpufbmodes",
    /* 3gl-d: the OpenGL swizzle cave. Default-on for the same reason the
     * Metal one is: without it every OpenGL client on this machine renders
     * the `_X` swizzle defect - eaten glyphs and scrambled images - while
     * every Metal client is correct, which is what the user reported. The
     * failure mode is the behaviour of every boot before it: the row is
     * keyed on the Darwin major and authorised by a byte compare at the
     * place, so a wrong row writes NOTHING and the client simply renders the
     * way it did yesterday. Read-before-write, cave verified before the
     * detour that jumps into it. Disarm: `-rbgpunoglcave`, or `-rbgpustock`.
     */
    "-rbgpuglcave",
    /* 2CA: the GPU's name and carve-out size read from the chip instead of
     * hardcoded. Default-on because on this machine the derived answer is
     * byte-identical to the literal it replaces, so the only observable
     * change is the new keys - and because a fallback is built in (rule 38),
     * the failure mode is the behaviour of every boot before it. Read-only
     * registers; no new write surface. */
    "-rbgpufbgpuname",
    /* 3bnd-dq: the native refresh is derived from the live raster, not the
     * 143.83 Hz constant, on every boot. Default-on because the constant was
     * the bug on every panel that is not this chassis'. Disarm:
     * `-rbgpunofbnative`, which falls back to the SAFE 60 Hz (RBFBNativeWhy =
     * 50), never to 143.83. One measureMhz spin in start() (~111 ms at 144 Hz). */
    "-rbgpufbnative",
    /* 2CE: the Metal name. `ATY,FamilyName`/`ATY,DeviceName` on IGPU@0, which
     * Apple's `AMDRadeonX6000MTLDriver` reassembles into `[MTLDevice name]`
     * and `SPDisplaysReporter` then pairs by that name - so this one token is
     * what makes System Information read `AMD Radeon 680M` AND
     * `Metal Support: Metal 3` instead of the two fallback strings
     * concatenated (2CB/2CD). Opt-in until now for a named reason: both
     * property names also appear in `AMDRadeonX6000Framebuffer`, so Apple's
     * kexts read them too and that consumer is unread (2q9/2qa).
     *
     * Default-on now because the standard this table asks for is MEASURED
     * BOOTS, and it has two: 417 and 418, both reading `gpuname_cc_raw`
     * 0xFFF80001 -> 12 CU -> "AMD Radeon 680M", `aty_ok` 1, `RBFBModelSrc`
     * "derived", with an accelerated desktop on top of it (rule 44 - and the
     * unread consumer has now had two boots to misbehave in and has not).
     * The strings are DERIVED from the silicon, so the failure mode is
     * `rb_gpu_aty_split()` refusing and publishing nothing, which is the
     * behaviour of every boot before 2CB. */
    "-rbgpumtlname",
    /* brightness, measured working on this OS across consecutive boots:
     * 2xs the duty cycle (boot 249), 2xy the AppleBacklightDisplay match
     * (boot 250), 2y1 the full-length parameter name (boot 252), 2y2 the
     * `linear-brightness` key CoreBrightness actually writes (boot 253 - the
     * slider and the brightness keys both move the panel). These were opt-in
     * while each was unbooted; the standard this table asks for is a measured
     * boot, and they now have four between them. */
    "-rbgpufbbacklight", "-rbgpufbbuiltin", "-rbgpufbblparm",
    /* 3bnd-eb: the panel's backlight goes dark with display sleep and comes
     * back on wake (src/common/rb_fbsleep.h). Default on; disarm with
     * -rbgpunofbsleep. Gated on the same measured configuration as every
     * other default, so an unmeasured OS or -rbgpustock never runs it. */
    "-rbgpufbsleep",
    /* 3ret: THE VBLANK-DRIVEN RETIRE, and the regression that earned it this
     * line. It was opt-in "for its first boot" because 2zd's failure mode -
     * the vblank stops offering and the watchdog is wrong - is 2xe's
     * one-frame-per-ten-seconds desktop. It has since had boots 266, 268, 271
     * and the boot of 2026-11-15 01:29, which read `vblret_armed 1`,
     * `vblret_src 1`, a 2D5-DERIVED `vblret_sub 4` off a 6952507 ns period,
     * `vblret_vbl` 10855, `subret/vbl` exactly 3.00 = sub-1, `sublate` 1 and
     * `subskip` 0. That is the standard this table asks for.
     *
     * Rule 38 is satisfied by construction rather than by comment. The half
     * that offers is the framebuffer's; a framebuffer that never offers, or
     * stops, is reclaimed by `rb_retire_timer_should()`, which flips `src`
     * back to the timer and counts a `takeback`, while
     * `rb_retire_timer_period_us()` keeps the timer firing at `watch_us`
     * precisely so a dead vblank is caught inside one quiet window. So the
     * worst case of this default is the PRE-2zd behaviour, which is what an
     * unarmed boot runs today - strictly no worse, for any panel.
     *
     * And the reason it is default-on rather than documented: opt-in meant one
     * token's absence silently returned the machine to the configuration the
     * +94 % was measured AGAINST, with every published number still looking
     * reasonable. It took a user report to notice, and the runtime dial could
     * not fix it because `rb_retire_sub_active()` needs `armed` first. A win
     * that a reboot can lose is not a win. Disarm: `-rbgpunoretirevbl`,
     * checked collision-free against all 128 tokens in the tree (rule 30). */
    "-rbgpuretirevbl",
    /* instruments. They cost diag-table slots and nothing else, and they are
     * part of the measured configuration, so they stay on: a boot that reads
     * differently from boot 231 should differ in the hardware, not in what we
     * can see of it. */
    "-rbgpuringprobe", "-rbgpuringdump", "-rbgpumcprobe", "-rbgpuaccelprobe",
    "-rbgpuschedprobe", "-rbgpuflipprobe",
};

#define RB_DEFAULT_ON_COUNT \
    (sizeof(rb_default_on_tokens) / sizeof(rb_default_on_tokens[0]))

static inline int rb_streq(const char *a, const char *b)
{
    while (*a && *a == *b) { a++; b++; }
    return *a == '\0' && *b == '\0';
}

/* 1 if this token is on with nothing in boot-args. */
static inline int rb_default_on(const char *tok)
{
    unsigned i;

    if (!tok) {
        return 0;
    }
    for (i = 0; i < RB_DEFAULT_ON_COUNT; i++) {
        if (rb_streq(tok, rb_default_on_tokens[i])) {
            return 1;
        }
    }
    return 0;
}

/* The token that turns `tok` off, written into `out`. Returns 1 on success, 0
 * if `tok` does not start with `-rbgpu` or `out` is too small - and on 0 the
 * caller must treat the feature as ON only if it can still check something,
 * which in practice means this never fails for a table entry (asserted). */
static inline int rb_off_token(const char *tok, char *out, size_t n)
{
    const char *rest;
    size_t i = 0, j;

    if (!tok || !out || n == 0) {
        return 0;
    }
    out[0] = '\0';
    for (j = 0; j < RB_PREFIX_LEN; j++) {
        if (tok[j] != RB_PREFIX[j]) {
            return 0;
        }
    }
    rest = tok + RB_PREFIX_LEN;
    /* already negative: -rbgpunocgcg -> -rbgpucgcg */
    if (rest[0] == 'n' && rest[1] == 'o' && rest[2] != '\0') {
        rest += 2;
        for (j = 0; j < RB_PREFIX_LEN; j++) {
            if (i + 1 >= n) { out[0] = '\0'; return 0; }
            out[i++] = RB_PREFIX[j];
        }
    } else {
        for (j = 0; j < RB_PREFIX_LEN; j++) {
            if (i + 1 >= n) { out[0] = '\0'; return 0; }
            out[i++] = RB_PREFIX[j];
        }
        if (i + 2 >= n) { out[0] = '\0'; return 0; }
        out[i++] = 'n';
        out[i++] = 'o';
    }
    for (j = 0; rest[j]; j++) {
        if (i + 1 >= n) { out[0] = '\0'; return 0; }
        out[i++] = rest[j];
    }
    out[i] = '\0';
    return 1;
}

/* 2xx: TELLING OUR OWN "0" APART FROM THE USER'S.
 *
 * 2xw inverted the five NVRAM one-shots: `rbgpu-<x>=0` is now a durable
 * disarm and the plugin never writes those keys. But two of them were
 * consumed by OVERWRITE before 2xw - `rbgpu_nvram_consume_oneshot_ow` wrote
 * a literal "0" into the key as the way of spending it (rbgpu-fb in 2wj,
 * rbgpu-tick in 2xg). So on any machine that ever ran an armed pre-2xw boot
 * those two keys already hold exactly the value the new reader treats as "the
 * user turned this off", and the first 2xw boot came up with the scheduler
 * tick disarmed and the panel declined: boot 236's own record reads
 * `tick_armed=0 tick_oneshot=3`, why 3 being "the key reads 0".
 *
 * Nothing in the VALUE can separate the two cases - a hand-typed
 * `sudo nvram rbgpu-tick=0` stores the same byte. So they are separated by
 * GENERATION instead. `rbgpu-gen` is written once, by the first 2xw+ boot
 * that gets far enough to write it; before it exists, a "0" in one of the two
 * overwrite-consumed keys is our own spent one-shot and is ignored, and after
 * it exists every "0" is the user's and is obeyed. The other three keys
 * (`rbgpu-arm`, `rbgpu-agdc`, `rbgpu-iop`) were consumed by REMOVAL, so a "0"
 * in one of them was always hand-written and is obeyed either way - which the
 * live machine confirms: arm/agdc/iop read "1", tick/fb read "0".
 *
 * Rule 37's question, asked the other way round: what does a stale value
 * written by our own earlier build look like to the new reader? */
#define RB_GEN_KEY     "rbgpu-gen"
#define RB_GEN_CURRENT "1"

static const char *const rb_legacy_zero_keys[] = {
    "rbgpu-tick",   /* 2xg: consumed by overwrite before the first tick armed */
    "rbgpu-fb",     /* 2wj: consumed by overwrite so a disarm could not stick */
};
#define RB_LEGACY_ZERO_COUNT \
    ((int)(sizeof(rb_legacy_zero_keys) / sizeof(rb_legacy_zero_keys[0])))

/* 1 if a literal "0" in `var` could have been written by our own pre-2xw
 * consume-by-overwrite path rather than by the user. */
static inline int rb_legacy_zero_key(const char *var)
{
    int i;

    if (!var) {
        return 0;
    }
    for (i = 0; i < RB_LEGACY_ZERO_COUNT; i++) {
        if (rb_streq(var, rb_legacy_zero_keys[i])) {
            return 1;
        }
    }
    return 0;
}

/* The whole decision, in one place because the plugin and the framebuffer are
 * separately armed and must answer it identically (rule 38).
 *   reads_zero  - the key exists and its first byte is '0'
 *   gen_present - RB_GEN_KEY exists in /options
 * Returns 1 if the key disarms this feature. */
static inline int rb_key_disarms(const char *var, int reads_zero,
                                 int gen_present)
{
    if (!reads_zero) {
        return 0;
    }
    if (gen_present) {
        return 1;
    }
    return !rb_legacy_zero_key(var);
}

/* 2zm: the bound on rbgpufbpubms, and on the live set of the same tunable.
 *
 * It lives here rather than inline in the kext for the reason everything else
 * in this header does: the boot-arg parse and the runtime setProperties path
 * are two separately-written callers of one decision, and rule 38 says two
 * such callers must answer identically. The hosttest owns it, so a change to
 * the range cannot land on only one of them.
 *
 * 0 is IN range and means "do not throttle" - the unthrottled pre-2zk
 * behaviour, which is the A side of the comparison rule 44 wants. The ceiling
 * is 10 s because beyond that the periodic publish every 288 vblanks is the
 * only publisher left and the tunable has stopped meaning anything. */
#define RB_PUB_MS_MAX 10000u

static inline int rb_pub_ms_ok(long v)
{
    return v >= 0 && v <= (long)RB_PUB_MS_MAX;
}

#endif /* RB_DEFAULTS_H */
