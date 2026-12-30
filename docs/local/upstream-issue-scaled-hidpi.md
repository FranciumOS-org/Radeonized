## **ISSUE**

> Scaled HiDPI tiers on a 2560×1600 Rembrandt panel: `1440×900` and `1600×1000` are now verified working end to end; the remaining question is how to generalize this PoC into something upstreamable.

**Related:** #13 (the detailed-timing half was missing; this implements it and reports the measured result).

**Environment**

MECHREVO WUJIE 14 2023 / Ryzen 7 7735H / Radeon 680M (`1002:1681`, rev `0x0006`) / BOE NE140QDM-NX2 2560×1600 @ 119.81 Hz / macOS Tahoe 26.7.3 / OpenCore / UMA 2 GB.

**Status**

Working implementation on a private branch based on `origin/main` `81439bc` (not pushed). Build under test: `RBAMDFramebuffer` UUID `8942657C-6EAB-3B5D-A7FA-9BAB940EF613`.

Modes now offered by CoreGraphics / System Settings:

| Logical mode | HiDPI backing | Status |
|---|---|---|
| 1440×900 | 2880×1800 | default; verified |
| 1600×1000 | 3200×2000 | verified |
| 2560×1600 / 1280×800 | native raster | reference |
| 1920×1200 / 2048×1280 | — | intentionally refused by the DSCL ratio gate; not claimed |

**How it is implemented**

- **B1 — detailed timing delivery.** `getTimingInfoForDisplayMode()` returns an `IODetailedTimingInformationV2` for the scaled modes. Each candidate begins as a byte-for-byte copy of the native EDID timing captured at startup; only `horizontalScaled` / `verticalScaled` (plus zeroed inset and scaler flags) are changed. It is validated before being stored, and only the validated slot is ever returned. Native timings still come from the live raster; the 60 Hz alternative is refused.
- **B2 — `validateDetailedTiming()`.** The dry-run path was turned into an accept path for valid scaled candidates. When the armed path is enabled, a candidate is checked against the B3 slot/plan rules (size, ratio, scaler limits, coefficient fit). A valid candidate fills the displaced `IODisplayModeInformation` (nominal logical size, refresh, panel physical size, HiDPI flag) and returns success so CoreGraphics will install it; invalid candidates are refused and counted.
- **B3 — mode installation.** `setDetailedTimings()` accepts the validated candidate set and stores it as up to four slots (mode IDs `200 + index`). The tier list is preinstalled at startup through the same validation so `getDisplayModeCount()` can enumerate the modes before WindowServer asks for details. `getInformationForDisplayMode()` reports the logical size; `getPixelInformation()` reports the backing-store size. The `kDisplayModeNotPresetFlag` bit was removed so CoreGraphics offers the modes in System Settings.
- **Applying a scaled mode.** `setDisplayMode()` does not write display registers synchronously. It snapshots the native state once, prepares the target plan (HUBP0 viewport/pitch and DPP0 DSCL words plus the scaler coefficients), and stores the pending apply. The actual writes are committed on the next `amtr` flip: the normal `hubpProgram()` of the new surface address, the HUBP0 pitch/viewport, and the DPP0 DSCL register set are all written under the existing OTG master update lock. That keeps the new geometry and the new surface atomic.
- **Restoring native.** Switching back to a native mode uses the same deferred path with a saved native snapshot; the native geometry/plan is restored in the same lock before the native frame is scanned. A post-write readback check verifies the result; failure paths are counted and restore the saved snapshot where the path allows it.
- **Write set / safety envelope.** Only HUBP0 pitch/viewport, DPP0 DSCL, the scalar coefficient registers, and the existing OTG master update lock are touched. OTG clocks/raster, PHY, DP link, backlight and voltage are never touched. Nothing here depends on sleep.
- **EDID physical size.** The panel's DDC EDID is read through the normal IOFramebuffer path and its 300×190 mm size is published in `IODisplayModeInformation.imageWidth/imageHeight`; `CGDisplayScreenSize()` no longer falls back to the 42″ no-EDID value.

**Two invariants that took the longest to find**

| Invariant | Why it is required | Evidence |
|---|---|---|
| `getPixelInformation().bytesPerRow = 11776` for 1440 (512-byte aligned) | WindowServer's Display Pipe transaction rejects the unaligned stride; 1440 could be written but not presented | `CapPlanHubpPitch`/pitch captures; 1440 success after alignment |
| HUBP pitch = actual flip-surface width − 1 (`2879` for 2880, `3199` for 3200) | A pitch taken from the rounded/aligned stride (2880/3200) does not match the surface WindowServer flips | `FlipPitchBad=0` after switching to actual width; earlier values failed |

**Measured, same machine**

| State | `ScaledActive` / `ActiveIdx` | `FlipPitch` / `Exp` | `FlipPitchBad` | `CapPlanHubpPitch` |
|---|---|---|---|---|
| 1440×900 (2880×1800) | Yes / 0 | 2880 / 2880 | 0 | 2879 |
| 1600×1000 (3200×2000) | Yes / 1 | 3200 / 3200 | 0 | 3199 |
| 1280×800 (native) | No / 0 | 2560 / 2560 | 1 (one restore-transition count; clears on next 1440) | 2879 (last applied plan) |

Deferred-write counters across four manual switches (1440→1600, 1600→1440, 1440→1280, 1280→1440) plus the boot 1440 apply:

| Key | Boot | After 4 switches |
|---|---|---|
| `3DeferArmed` | Yes | Yes |
| `3DeferPrepares` | 1 | 5 |
| `3DeferCommits` | 1 | 4 |
| `3DeferRestores` | 0 | 1 |
| `3DeferAborts` / `Pending` / `Why` | 0 / 0 / 0 | 0 / 0 / 0 |

User-observed: all four switches succeed with no visible corruption; the boot lock-screen corruption disappeared after deferred writes became default. A recording is attached below.

**Elimination chain — every step instrumented**

| Hypothesis | How tested | Result |
|---|---|---|
| Mode reachable through `getInformationForDisplayMode` only | Added scaled modes, no timing path | CoreGraphics offered no scaled tiers; detailed timing was absent |
| `validateDetailedTiming` is needed in addition to `setDetailedTimings` | Dry-run validation counter, then accept path | Confirmed; validation must pass before the mode is installable |
| 1440 fails because of HUBP pitch vs. backing stride | Compared live flip pitch with the planned HUBP pitch; tested aligned stride | Required both invariants in the table above |
| Mode-switch corruption is a register write ordering problem | Added a read-only switch record (asked/slot/writes/flips/frames) around `setDisplayMode` | Writes landed before the first new-mode flip; deferring to that flip removed the corruption |
| `FlipPitchBad` at 1280 after restore | Switched back to 1440; inspected counters | One-shot transition count only; does not grow while idle |

**hosttest and build**

- `make hosttest` — all passed.
- Break-it tests were run for the new decision code: widening the deferred-slot guard produced real `FAIL b3:698` and `hosttest: 1 FAILED`; restoring the guard returned to all passed. The default-token test likewise fails if the deferred-write default is removed from the default table.
- `make fbkext` succeeds; UUID above matches the AuxKC UUID reported by `kmutil inspect` on the test machine.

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
- `FlipPitchBad` counts one transition at the 1440→1280 restore (not a steady-state error). Needs review before being treated as noise.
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
