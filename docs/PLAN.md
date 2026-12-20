# Plan

The route: reuse Apple's own Navi 21 (RDNA2, gfx10.3) driver stack —
AMDRadeonX6000 accelerator, X6000 Metal driver, X6000Framebuffer — on the 680M,
whose graphics core is the same gfx10.3 generation, and replace what differs on
an APU. That is what NootedRed did for Vega APUs with Apple's Vega (X5000)
driver. Unlike Navi48-MacOS (RX 9070 XT), no command-stream translation should
be needed: Apple's Metal driver already emits gfx10.3 PM4.

## Step 0 — read-only probe (done: levels 1 and 2 ran, see docs/JOURNAL.md)

Map the register BAR, read the IP discovery table and the PSP/SMU/memory-hub
state, change nothing. Answers: is the table where Linux looks for it, which IP
versions does this chip report, is the PSP's secure OS already running, does
the SMU answer, where is the carve-out in system RAM, does BAR0 window the
carve-out directly.

## Next steps (each its own kext stage, each read-mostly before it writes)

1. SMU messages: ask the SMU its firmware version, driver-interface version
   and enabled features (first register writes, via the mailbox Linux uses;
   yellow_carp_ppt.c). Built: rb_smu.c, `make kext SMU=1`.
2. PSP: check the TOC/TA state Linux checks before loading firmware
   (psp_v13_0.c); load nothing yet.
3. Hook Apple's X6000 Navi 21 accelerator from a Lilu plugin: identify the
   Navi 21 code paths that touch PSP 11 / SMU 11 / VRAM, map them against
   NootedRed's X6000FB.cpp, which already does part of this for Renoir.
   Static analysis done: docs/APPLE-STACK.md. Display (no DCN 3.1 in Apple's
   framebuffer) decides the route and comes first.
4. Memory: Apple's driver assumes VRAM; the carve-out (step 0 tells where and
   how large) has to look like it.
5. Display: Apple's X6000Framebuffer knows DCN 3.0, the 680M has DCN 3.1.2.
   The least certain part.

## References

- Linux amdgpu (yellow_carp / Rembrandt paths) — the hardware truth.
- NootedRed (ChefKissInc) — APU patches on Apple's AMD drivers.
- Navi48-MacOS (Almosst-DEV) — hooks into AMDRadeonX6000 on macOS 26.6.2;
  offsets do not carry over to 15.8.1.

## Bugs from testers (2026-12-19), fix later

- **Refresh rate hardcoded.** FIXED in 3bnd-dq (fix in code, not yet on a tester's panel). The native rate is derived at start() from the FRAME_COUNT sampler and live OTG0 totals, with DP DTO PHASE as the cross-check under `-rbgpufbdto`; a refusal publishes `RBFBNativeWhy` and falls back to a safe 60 Hz. Residual: the plugin's opt-in VBL pump still defaults to 6953 us unless `rbgpuvblhz` is set.
- **Name and memory hardcoded.** FIXED in 3bnd-dq. The start-time fallback is now "AMD Radeon Graphics" with no VRAM key; the CU-derived name and measured carve-out replace it only when the chip answers. Residual: the CU derivation reads one shader array under a symmetric-harvest assumption, so an asymmetric 660M can still read 12 CU and be named 680M. Testers: `ioreg -l -w0 | grep -E "RBFBModel|RBFBNative|VRAM,totalMB"` and `system_profiler SPDisplaysDataType`.

## External display for other people (user, 2026-12-20), after 1080p

- Any monitor resolution: 1440p, 4K, ultrawide, not only 720p/1080p. Derive everything from OTG1 timing and register field layouts; no per-size tables. Check link bandwidth, DPREFCLK/DTO, DET/request size and the software-scaler refusal per size; 4K60 on 2 lanes HBR2 does not fit at 24 bpp.
- Port detection (AUX2/UNIPHY_C/pipe 1 are this board). On by default without the long boot-arg list. Other macOS builds.
