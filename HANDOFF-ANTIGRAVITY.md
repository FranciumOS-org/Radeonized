# RembrandtGPU handoff: USB-C HDMI external display (written 2026-12-17)

Read `CLAUDE.md` first (hard rules, workflow, rule list). The journal `docs/JOURNAL.md` is the evidence record; grep it by tag (`3ext-*`, `3nwt-*`, `3dre`, `3vhs`, `3pci`). Do not read it whole.

## Goal

Make the USB-C to HDMI external display work on an AMD Radeon 680M (Rembrandt, `1002:1681`, GC 10.3.3 / DCN 3.1.2) under macOS 26.7.3 (25G342), ASUS TUF A15 FA507NU, OpenCore, iGPU-only (Eco) mode. The internal panel already works accelerated through our own `RBAMDFramebuffer`. The external port never produced a picture.

## Hard rules that apply to you

- Never load or unload a kext, never run `sudo tools/*`, never install into the EFI or `/Library/Extensions`. The user runs those. Build, then hand over the commands.
- Commit before any load. Pushing is allowed.
- Launch every command with `env -u DYLD_INSERT_LIBRARIES`.
- Do not read NootedRed or NootRX source (ChefKiss OKL forbids AI reading). The 660m-Metal repo (GPL-2.0, `rthh21/660m-Metal`) is readable.
- Adding an SMU message group, or enabling `-rbgpudalpass`, is the user's decision. Explain what it changes first.
- Git identity: no identity is configured and the hostname changed. Commit with `GIT_AUTHOR_NAME=FranciumOS-org GIT_AUTHOR_EMAIL=225649246+FranciumOS-org@users.noreply.github.com GIT_COMMITTER_NAME=FranciumOS-org GIT_COMMITTER_EMAIL=225649246+FranciumOS-org@users.noreply.github.com`. End commit messages with the attribution line the user's tooling asks for.

## The idea being pursued

The sibling project 660m-Metal gets this same silicon's external display working by letting Apple's own `AMDRadeonX6000Framebuffer` (the DAL) perform the link enable, with a plugin remapping DCN 3.0.2 registers to 3.1.2 underneath. Our earlier approach (300-310) drove the PHY ourselves and never released PHY2 from reset. So we now load Apple's framebuffer kext and its controller (`-rbgpudal -rbgpudalfb`), record and drop every Apple register write (`-rbgpudalpass` is OFF), pass reads through, and walk the controller's start-up until Apple's code reaches the link enable.

## Current boot-args (EFI) relevant to this work

`-rbgpudal -rbgpudalfb rbgpudalenc=dword -rbgpudalremap -rbgpudalsmufast -rbgpudalnowait -rbgpudalnoremoval -rbgpufbedid -rbgpuhevc`. No `-rbgpudalpass`. No `-rbgpunosentinel`. `-rbgpudalusbc` was removed (see below).

## Installed state

- Plugin in EFI: `796B2EE6` (has `-rbgpudalnoremoval`). A newer build `69FF679A` (3dre extension + OTG0 liveness probe, keys `dre_rg0..15`, `dpr_*`; expect `dpr_last_ok_val` 0x11201) is committed and built but NOT installed.
- Framebuffer in aux collection: `BA865AE1` (has the PCI config probe).
- A Haiku agent was building a newer plugin (3dre extension plus an OTG liveness probe) when this was written. Check `git status` and `git log`; if it finished it left uncommitted edits in `src/common/rb_dalregress.h`, `src/plugin/kern_start.cpp`, `tools/hosttest/`. Run `env -u DYLD_INSERT_LIBRARIES make hosttest` and `make plugin` and check them before trusting it.

## User workflow per experiment

The user installs, reboots armed, waits 3 minutes (the panel stays frozen on the console and the monitor never reacts), powers off if hung, boots stock (the boot sentinel makes the next boot stock, `arm_why 6`), then says "im in". Read the capture in `/var/tmp/rbgpu-hangcap/<date-time>-<pid>/` (written by the `tools/hangcap.sh` LaunchDaemon, samples about every 8 s from about +20 s). Find the armed boot with `boot-info.txt` time and `"armed"=1`; the newest directory is usually the stock boot. Read `armed` / `arm_why` before concluding anything about a boot.

## What was established, in order

1. Apple's controller never created framebuffers. Chain: `createControllerCoreServices` returned `0xE00002C9` because `createAsicInfo` failed (`populateMemoryConfig` returned `0xE00002BC` on APU VBIOS). Fixed by supplying a DDR4 / 128-bit fallback (`-rbgpunodalmem` disarms).
2. `createLinks` got no objects because AtomBIOS tables `m_smuInfo`, `m_pspDirectory`, `m_vramInfo` are absent, so `m_objectInfo` is NULL. Fixed by NOPping three bail branches (`rbgpu_csj_apply`, `-rbgpunodalobj`).
3. `powerUp` hit PowerPlay and panicked. Fixed by taking Apple's Safe-Mode path (`-rbgpunodalppl`) and a `doGPUPanic` shield (`-rbgpunodalgpup`).
4. `powerUp` returned `0xE00002BC` from `AmdLink::initializeLink`. Cause: our link filter `-rbgpudalusbc` (3ext-n) compacted the USB-C link to index 0, so Apple's re-query by link id returned the eDP entry and the five-field compare failed. Removing the filter made `powerUp` return 0 for all 5 links, and Apple's five framebuffers (`ATY,Belknap@0..4`) now exist. `detectAllDisplays` and `createAgdc` run. `establishBootDisplay` returns `0xE00002F0` (not yet explained).
5. WindowServer hung 45 s inside `IOFramebufferOpen` in our `RBAMDFramebuffer::blSetLevel`, spinning on dead (all-ones) register reads. Fixed with a dead-block guard (`rb_bl_dead`, `rb_bl_set_gate`; counter `RBFBBlDeadReads`). WindowServer now runs and presents through our framebuffer.
6. Apple's DAL declared "Surprise Removal" 464 times. Mechanism (disassembled, `AmdRegisterAccess::validateHwState` at `0xbf70a10`, vtable `0xc1e8830` slot `0x130`): about 70 registers legitimately read all-ones on this chip, but removal fires only when a canary register (id stored at `this+0x38b8`, here `0x501c`) also reads all-ones twice. `-rbgpudalnoremoval` returns 0 for the canary read. Measured: `vhs_canary 0x501c`, `vhs_canfix 5120`, Surprise Removal lines 464 to 0, `FB_Boot_ControllerEnabled` now Yes. This did not make the display work.
7. Current blocker: the whole display block (OTG, HUBP, DMU backlight, power-gating) reads `0xFFFFFFFF` from our framebuffer starting between about +37 s and +46 s, after `powerUp` completes at about +38.3 s. The panel keeps the frozen console with growing noise; HDMI never reacts. Apple logs `setCursorImage() !!! Driver is offline` for FB:0..4.

## What the last measurements rule out (boot 153830, framebuffer BA865AE1)

- The PCI device is fine: vendor `0x1002`, command `0x6` then `0x406` (memory decode on), BAR0 `0x8000000c`, BAR5 `0xdd900000`, PMCSR D0, all unchanged. So the whole device did not leave the bus or drop to D3. Only the display block is dark. (The `RBFBPci*` keys on `RBAMDFramebuffer`.)
- Apple register writes are not the killer: all write paths (`writeReg32` both overloads, `writeRegList`, `writeIndirectReg`, `writeFrameBuffer32`) go through the vtable `writeReg32` slot `0x138`, which we route and drop (`dal_denied` equals `dal_writes`).
- `-rbgpudalremap` is not it (exonerated in 3ext-h). Surprise removal is not it (now 0).
- Correlation across every armed capture: display death appears only in boots where Apple's `powerUp` ran to completion (`csk_pu_done >= 1`). Boot 011732 with `powerUp` not completing kept `OTG1 0x300` alive.
- The dead-read guard and `-rbgpudalnoremoval` are working as designed; neither is the cause.

## Open question and the next experiment

What non-write action after `powerUp` gates the display block? Candidates: a side-effecting register READ that passes through (about 6000 reads, `dal_r_hw`); firmware autonomy (DMCUB or SMU gating DCN once something tells it the driver started, for example Apple's DMCUB hw-init path doing memory work the running pre-OS DMCUB firmware `0x04001547` does not expect); a timer or idle path. The extended 3dre probe in progress records up to 16 valid-to-all-ones regressions with read index and previous value, with a 1024-slot table (the old 128-slot table filled, `dre_full 9124`), and probes OTG0 control on every fourth DAL read to pin the DAL operation the death follows (`dpr_*` keys). If the death occurs with no DAL read nearby, the cause is not a DAL read; test a no-DAL control boot (plain armed, same plugin and framebuffer, DAL args removed) for the same OTG timeline.

## Things tried that did not work (do not repeat without new evidence)

- Register-by-register survey of the RDPCSTX PHY (five then nine registers) cannot tell PHY2 from PHY3.
- Atom transmitter ENABLE (moves nothing; `ran` is only a mailbox ack), `SET_PHY_FSM` sub-type 29 (the DMCUB image does not answer, boot 485), stream encoder writes, DP DTO and training (journal 300-310).
- Hybrid path: keeping `RBAMDFramebuffer` on the panel and `extbind` on Apple's FB:1: Apple's Wrangler creates zero framebuffers (boots 586, 588). The controller comes up on our own `IOPropertyMatch {"RBGPULoad","LoadDisplayController"}` instead.
- `-rbgpudalusbc` link filter: wrong approach (initializeLink compares by link id). A correct filter would preserve the original link id.

## Caveats

- `-rbgpudalpass` (letting Apple's writes through) is the eventual requirement because PHY release needs Apple's link-enable writes to actually land. Apple's SMU message ids match SMU13 numbering, so passing writes reaches the real SMU. Needs the user's decision.
- Boot sentinel: a boot shorter than 60 s makes the next boot stock. Do not read a stock boot as a broken driver.
- Type-C: the cable must be in the port that reaches the 680M (boot 638 had it in the wrong socket) and plugged in at boot.
- The offset `0x38b8` for the canary is measured on 25G342 only.
- Do not hand out a `build/` plugin (it contains this board's VBIOS); only `make plugin RELEASE=1`.
- Open GitHub issues (`FranciumOS-org/Radeonized`): #6, #11, #12, #13. Offline installer in `app/` needs rebuilding from the next release zip.

## Cleanup when the hunt ends

`sudo tools/efi.sh bootarg remove -rbgpudal -rbgpudalfb rbgpudalenc=dword -rbgpudalremap -rbgpudalsmufast -rbgpudalnowait -rbgpudalnoremoval`, `sudo tools/hangcap_install.sh uninstall`, and update `CLAUDE.md` (silent on 3ext-n..r, 3nwt, 3dre, 3vhs, 3pci) while keeping it a reference card.

## Result of boot 155820 (plugin 69FF679A, framebuffer BA865AE1) - added after the handoff was written

- The OTG0 liveness probe is INVALID: `dpr_last_ok_val` read 0, expected 0x11201 (`dpr_n 2624`, `dpr_dead_n 0`). The probe's register argument is encoded wrong (probably double-remapped: `rb_dpr_arg` output then goes through `rbgpu_dal_rd_off`, which remaps again). Do not read `dpr_first_dead_idx 0xFFFFFFFF` as "never died".
- Valid finding anyway: the DAL's last register read is index 10496 (`dal_r_hw 10496`, `dpr_last_ok_idx 10496`), and the count was already 10496 at the sample taken before the display block died. So the death follows NO Apple register read. Apple writes are all dropped. The killer is therefore not an Apple register access through `AmdRegisterAccess`.
- `dre_rg0..7` (registers that went valid to all-ones): `0x39c9 0x3a00 0x39ff 0x39ca 0x39cb 0x39cc 0x39cd 0x3aeb` at read idx 1234-1241 (pre-remap DAL dword encoding). Only 8 regressions in the whole run, all at one early moment, so this is a small early block, not the display-wide death. Identify the block those offsets belong to.
- Leading hypothesis (untested): Apple's code writes VRAM through its OWN mapping (memcpy into the carve-out, not via the register or MM_INDEX path), for example its DMUB firmware or ring allocations, over memory the pre-OS DMCUB (`0x04001547`) is using. The DMCUB then crashes and the display block gates, which reads as all-ones. Test: compare Apple's allocation offsets (`2bn reserve` log lines, `createDeviceMemoryManager`) against the live DMCUB windows (`dmubbl` reads CW0/CW1/inbox/outbox addresses), or boot with the DAL args and check whether DMCUB scratch/WPTR still change after the death. Other candidates: an IOKit or ACPI power action, or SMU/firmware idle gating after Apple's controller reports enabled.
