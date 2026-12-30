## **ISSUE**

> Scaled HiDPI tiers on a 2560×1600 Rembrandt panel: `1440×900` and `1600×1000` are now verified working end to end; the remaining question is how to generalize the local PoC into something upstreamable.

**Related:** #13 (the detailed-timing half was missing; this implements it and reports the measured result).

**Environment**

MECHREVO WUJIE 14 2023 / Ryzen 7 7735H / Radeon 680M (`1002:1681`, rev `0x0006`) / BOE NE140QDM-NX2 2560×1600 @ 119.81 Hz / macOS Tahoe 26.7.3 / OpenCore / UMA 2 GB.

**Status**

Working on the local `wujie14-680m` branch (141 commits ahead of `origin/main` `81439bc`, not pushed). Build under test: `RBAMDFramebuffer` UUID `8942657C-6EAB-3B5D-A7FA-9BAB940EF613`.

Modes now offered by CoreGraphics / System Settings:

| Logical mode | HiDPI backing | Status |
|---|---|---|
| 1440×900 | 2880×1800 | default; verified |
| 1600×1000 | 3200×2000 | verified |
| 2560×1600 / 1280×800 | native raster | reference |
| 1920×1200 / 2048×1280 | — | intentionally refused by the DSCL ratio gate; not claimed |

**What is implemented**

1. **B1 — detailed timing delivery.** `getTimingInfoForDisplayMode()` returns a native-derived `IODetailedTimingInformationV2` for the scaled slots. The candidate copy starts from the EDID/native timing and sets only `horizontalScaled`/`verticalScaled` (plus inset/scaler flags); it is validated before use.
2. **B2 — `validateDetailedTiming()`.** Dry-run validation was turned into an accept path for validated scaled candidates. The accepted description fills in the scaled `IODisplayModeInformation` (nominal size, refresh rate, panel physical size, HiDPI flag).
3. **B3 — scaled mode installation.** `setDetailedTimings()` installs the accepted tiers. Mode IDs are `200 + index`. `getInformationForDisplayMode()` reports the logical size; `getPixelInformation()` reports the backing-store size.
4. **B3 write path.** Only HUBP0 pitch/viewport and DPP0 DSCL are programmed (plus the existing OTG master update lock). OTG clocks/raster, PHY, DP link, backlight and voltage are never touched.
5. **Deferred writes (default-on).** The HUBP0/DPP0 writes are deferred from `setDisplayMode()` until the first `amtr` flip, and committed under the same lock as the new surface address. Before this, the new pitch could be scanned while the old surface was still current; it produced transient corruption on every switch. `-rbgpunofb3defer` is the diagnostic off-switch.
6. **EDID physical size** is published from the DDC EDID cache (300×190 mm for this panel); `CGDisplayScreenSize()` no longer falls back to the 42″ no-EDID value.

**The two invariants that took the longest to find**

| Invariant | Why it is required | Evidence |
|---|---|---|
| `getPixelInformation().bytesPerRow = 11776` for 1440 (512-byte aligned) | WindowServer's Display Pipe transaction rejects the unaligned stride; 1440 could be written but not presented | `RBFBCapPlanHubpPitch`/pitch captures; 1440 success after alignment |
| HUBP pitch = actual flip-surface width − 1 (`2879` for 2880, `3199` for 3200) | A pitch taken from the rounded/aligned stride (2880/3200) does not match the surface WindowServer flips | `RBFBAmtrFlipPitchBad=0` after switching to actual width; earlier values failed |

**Measured, same machine**

| State | `ScaledActive` / `ActiveIdx` | `FlipPitch` / `Exp` | `FlipPitchBad` | `CapPlanHubpPitch` |
|---|---|---|---|---|
| 1440×900 (2880×1800) | Yes / 0 | 2880 / 2880 | 0 | 2879 |
| 1600×1000 (3200×2000) | Yes / 1 | 3200 / 3200 | 0 | 3199 |
| 1280×800 (native) | No / 0 | 2560 / 2560 | 1 (one restore-transition count; clears on next 1440) | 2879 (last applied plan) |

Deferred-write counters across four manual switches (1440→1600, 1600→1440, 1440→1280, 1280→1440) plus the boot 1440 apply:

| Key | Boot | After 4 switches |
|---|---|---|
| `RBFB3DeferArmed` | Yes | Yes |
| `RBFB3DeferPrepares` | 1 | 5 |
| `RBFB3DeferCommits` | 1 | 4 |
| `RBFB3DeferRestores` | 0 | 1 |
| `RBFB3DeferAborts` / `Pending` / `Why` | 0 / 0 / 0 | 0 / 0 / 0 |

User-observed: all four switches succeed with no visible corruption; the boot lock-screen corruption disappeared after deferred writes became default. A recording is attached below.

**Elimination chain — every step instrumented**

| Hypothesis | How tested | Result |
|---|---|---|
| Mode reachable through `getInformationForDisplayMode` only | Added scaled modes, no timing path | CoreGraphics offered no scaled tiers; detailed timing was absent |
| `validateDetailedTiming` is needed in addition to `setDetailedTimings` | Dry-run counter (`RBFBValidateCalls/Why`), then accept path | Confirmed; validation must pass before the mode is installable |
| 1440 fails because of HUBP pitch vs. backing stride | Compared `RBFBAmtrFlipPitch` with `RBFBCapPlanHubpPitch`; tested aligned stride | Required both invariants in the table above |
| Mode-switch corruption is a register write ordering problem | Added read-only `RBFBSwitch*` record (asked/slot/writes/flips/frames) around `setDisplayMode` | Writes landed before the first new-mode flip; deferring to that flip removed the corruption |
| `RBFBAmtrFlipPitchBad` at 1280 after restore | Switched back to 1440; inspected counters | One-shot transition count only; does not grow while idle |

**hosttest and build**

- `make hosttest` — all passed.
- Break-it tests were run for the new decision code: widening the deferred-slot guard produced real `FAIL b3:698` and `hosttest: 1 FAILED`; restoring the guard returned to all passed. The default-token test likewise fails if `-rbgpufb3defer` is removed from the default table.
- `make fbkext` succeeds; UUID above matches the AuxKC UUID reported by `kmutil inspect` on the test machine.
- Full per-step logs and ioreg captures are available in the local `docs/local/` reports (`hidpi-b3-actual-pitch-success-report.md`, `hidpi-b3-1440-default-runtime-report.md`, `hidpi-b3-switch-defer-default-runtime-report.md`, etc.).

**Boot-args used for verification**

```
alcid=15 keepsyms=1 -lilubetaall -amfipassbeta wujiexhci=1 revpatch=cpuname,sbvmm,asset,pci
rbgpuvblhz=119854 -rbgpufbtiming -rbgpufbscaledtiming -rbgpufbscaler bt_pcie_srs=1
bt-transport-override=0 -rbgpufbscaledwrite
```

(Platform args are unrelated to this feature. The four `-rbgpufb*` B3 tokens select the scaled timing/scaler/write paths; `-rbgpufb3defer` is now a default-on token and is not present.)

**Not upstreamable as-is — what needs to happen before a PR**

- **The tier list is hardcoded for a 2560×1600 panel** (`src/common/rb_b3.h`: 3200×2000, 3840×2400, 4096×2560, plus the 2880×1800 tier promoted from the earlier 1440 diagnostic). The 1440 tier has specific handling. A generalized implementation should derive candidates from the panel's native timing and scaler limits rather than keeping this table.
- Only this one laptop/panel has been tested. 1920×1200 and 2048×1280 remain refused by the DSCL ratio gate and are not claimed.
- `RBFBAmtrFlipPitchBad` counts one transition at the 1440→1280 restore (not a steady-state error). Needs review before being treated as noise.
- Menu-bar/Control Center brightness can show 100% after a mode switch or at boot while the panel and System Settings remain at the real level. This was traced to CoreBrightness's own state (it re-writes the brightness parameter; the driver dictionaries stay consistent), not the framebuffer. It is documented here for completeness, not as a driver defect.
- No smooth "dim then bright" transition; deferred writes only remove the corruption. True blank/fade via HUBP0 or gamma is outside the current write set.
- Sleep is not supported by the project and nothing here depends on it.

**What I am asking for**

Would a minimal PR against `81439bc` be useful — specifically the B1/B2/B3 implementations, tests, and the deferred-write fix, cleanly separated from local diagnostics — or would you prefer an issue-first design discussion on how to generalize the tier table and panel assumptions? The working branch is available if the maintainers want the exact diff; I will not push it unilaterally.

---

## Attached video

> **[VIDEO PLACEHOLDER]**
> Attach the screen recording of the successful resolution switch here, e.g.:
> `1440×900 → 1600×1000 → 1440×900 → 1280×800 → 1440×900`, with no visible corruption at any step.
