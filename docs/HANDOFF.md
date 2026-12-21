# Handoff (2026-12-20). Read CLAUDE.md (hard rules) and docs/JOURNAL.md tail (3bnd-fa..fd) first.

## Correct an older picture
"Link 2 detected, EDID ok, monitor not lit, -rbgpudalpass OFF" is OUT OF DATE. The MSI (USB-C to HDMI)
has lit since boot 714 (journal 3bnd-bs): DAL + DMCUB drive it, 1080p60. -rbgpudalpass is still OFF, is not
needed, and stays the user's decision.

## Where it is now
macOS draws the MSI desktop correctly (`screencapture -D 2` shows it), but the monitor shows junk/icons.
CAUSE (measured, 3bnd-fd): WindowServer has NO IOAccelDisplayPipe for the MSI framebuffer (ATY,Belknap@0).
Every frame logs CoreDisplay "Unable to find display pipe for IOFB service". So no flips reach the driver,
and our follower (-rbgpufollow) guesses the scanout buffer and now points at recycled memory
(HUBP1 0xcae4000).
- CoreDisplay creates pipes in CGXMappedDisplayStart from IOPresentmentGetMap (GPU wrangler map; needs the
  AGDC list). Our plugin lists only the panel unless -rbgpuagdcext.
- Replugging the cable is NOT noticed by macOS (-rbgpudalnoremoval), no wrangler re-query (measured with
  DTrace). So it must be present at boot. A replug leaves the MSI dark until restart.
- -rbgpuagdcext alone (3bnd-dd): pipes created, transaction 1 never completes, screen froze.
- -rbgpuagdcext -rbgpuextflip (3bnd-do): did not boot, cause unknown, nothing recorded.
  (Checked: signalVBLInterrupt ignores its argument, so that call is not the cause.)

## Next step (agreed with user, NOT finished)
A one-shot NVRAM flag `rbgpu-pipetry`: plugin reads it, erases it at once, and arms agdcext + extflip for
that boot only, follower OFF (so it does not fight Apple's flips), with a progress note every 2 s to NVRAM
`rbgpu-pipetry-log`. A bad boot then self-recovers on the next restart and leaves evidence.
A coding agent was started and stopped before changing anything (tree clean at 1773e4e). Nothing is built yet.
Start here. Files: src/plugin/rbgpu_agdc.cpp (~line 1012, extMode), src/plugin/kern_start.cpp (~12800, rb_extflip_arm),
src/common/rb_extflip.h, tools/hosttest/extflip_test.c. Verify: hosttest, `make plugin`, `kmutil libraries -p`.

## Rules that matter most
Never load kexts or install to EFI yourself: the user runs `sudo tools/efi.sh install`. Never
`kmutil unload` the framebuffer. Commit before any load. DAL hooks never block. Never aim writes at
pipe 0/PHY0 (internal panel). Never read NootedRed/NootRX.

## Also open
Brightness slider jump; panel stays on at display sleep (-rbgpufbsleep untested); red/yellow glitch;
monitor arrangement flips between boots; boot black/noisy line; follower flip rule (l10r is top-down).
