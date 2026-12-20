# RembrandtGPU — notes for Claude

**Reference card. Keep it short. Findings go in `docs/JOURNAL.md`** (grep by tag,
never read whole; newest entries = current state). Also `docs/PLAN.md`,
`docs/RULES.md`. The long version of this card: `git show 065a558:CLAUDE.md`.
Older deleted docs: `git show d8fc2b7^:docs/EXTERNAL-DISPLAY.md` (etc).

Goal: acceleration for Radeon 680M (Rembrandt, `1002:1681`, GC 10.3.3,
DCN 3.1.2) on macOS. ASUS TUF A15 FA507NU, Ryzen 7 7735HS, macOS 26.7.3
(25G342) — check `sw_vers`. OpenCore. Offsets and addresses are per OS.

**Works:** armed boot = accelerated (Metal 3, HWLibs race ordered, internal panel
on `RBAMDFramebuffer`, WebGL MSAA fixed, GL swizzle cave). Arming is default
(`src/common/rb_defaults.h`); sentinel `rbgpu-safe` makes a boot that dies
within 60 s come up stock.

**Current goal:** a second desktop on the USB-C external display (MSI MP2412C via active USB-C-to-HDMI,
AUX2 / UNIPHY_C / phyid 2 / DIG2, chip pipe 1) through Apple's DAL plus loaded DMCUB.
**First picture** (boot 717, journal 3bnd-bv): pipe 1 shows the laptop's desktop by scanning pipe 0's surface, via `tools/pipe1_up.sh`. Signal works since boot 714 (3bnd-bs).

**Machine facts:** firmware setup must be iGPU-only/Eco (hybrid wires backlight
and HDMI to the dGPU). Cable plugged in **at boot**. Short reboot sessions need
`-rbgpunosentinel`. Read `armed`/`arm_why` before judging any boot. User wants
few restarts: runtime dials and live readouts.

## Layout

- `src/common/` — pure C shared by kext, plugin, hosttest.
- `src/plugin/` — Lilu plugin, boots from OpenCore EFI.
- `src/fbkext/` — `RBAMDFramebuffer`, installed by the user.
- `src/kext/` — read-only probe.
- `tools/hosttest/` — simulated chip + fuzzing. Never load a kext whose hosttest
  fails.
- `tools/re/` — static analysis (kext extract, dyld cache). Output `build/re/`.

## Build

- `make kext tools`, `make fbkext`, `make plugin` (separate), `make dmubbl`,
  `make dmubwdial`.
- Once per clone: `sh tools/fetch_linux_ref.sh`; DMCUB image
  `sh tools/fetch_dmcub.sh`.
- Check UUID moved (`dwarfdump --uuid`). fbkext: check UUID inside the aux
  collection (`kmutil inspect -B .../AuxiliaryKernelExtensions.kc`).
- Plugin: `kmutil libraries -p build/out/RembrandtGPU.kext` = 0 from
  `SystemKernelExtensions.kc`; no IOGraphicsFamily in its Info.plist; no own
  undefined symbols (they link clean and panic).
- `make plugin RELEASE=1` = no VBIOS (read from ACPI VFCT). **Never hand out a
  `build/` plugin** (this board's VBIOS, AMD DMCUB microcode).
- `fbinstall.sh` / `fbuninstall.sh` for the framebuffer (user runs, sudo).
  `kmutil install --update-all` does not work here.
- `make clean` deletes `build/re/`. ASan broken on this toolchain.

## Hard rules

- **Always ask before loading or unloading a kext.** A bad load ends the session.
- The user runs `sudo tools/load.sh`, `unload.sh`, `fbload.sh`,
  `sudo tools/efi.sh …`, `tools/plugin_check.sh`. Claude never runs these and
  never asks for the password.
- **Never install into the EFI or `/Library/Extensions`.** Hand over commands.
- **Never `kmutil unload` the framebuffer kext — it panics.** Reboot.
- Commit before any load. Commit and push any time without asking.
- No deliberate diagnostic panics.
- **Hooks never block (3bnd-af).** A DAL hook holds a spin lock: no IOLock, IOLog, allocation or setProperty under it. Diag and log producers only stage (`rbgpu_diag_set_*`, `rbgpu_log`, drained on the refresh thread); a blob publisher is requested with `rbgpu_pub_request()`, never called.
- Adding an SMU message group is the user's decision; say what it changes.
- **NootedRed / NootRX (ChefKiss OKL v1) forbid AI reading. Do not read.** Read
  NullMoth's LICENCE before its code. 660m-Metal is GPL-2.0: readable, no copy.
- `DYLD_INSERT_LIBRARIES` is set in every shell: launch with
  `env -u DYLD_INSERT_LIBRARIES`.
- Probe: no writes except `MM_INDEX`, never enable decoding/bus mastering,
  never map BAR0's first 16 MB. SMU: allowlisted queries only, stop at first
  non-OK.

## Rules that cost boots (numbers are cited in the journal)

**Routing Apple code**
1. Route only names `nm -m` shows defined. 2. Refuse a branch in first 5 bytes.
3. One RouteRequest per function, else panic. 4. Call `solveSymbol` yourself.
5. Check mangled names against `nm`. 6. Fix moved upstream = remove downstream
patch. 7. vtable call offset = dump offset − 0x10.

**Reading a boot**
8. Read `rbgpu-boot` first; no increase = not armed. 9. `rbgpu-*=0` is a durable
disarm. 10. Capture in the armed boot; NVRAM, periodic. 11. Note is evidence
only with new `b=`. 12. Stale note says nothing. 13. Read the code that sets a
return code before trusting it. 14. Absence is not a result: every path says
something, refusals are codes, check `diag_used` < `diag_max`. 15. Check UUID,
keys, boot-args of every artifact loaded, tools included.

**Instrumenting**
16. Suspect the instrument. 17. Don't narrate substituted values as hardware
results. 18. No table from n=1. 19. Bounds-check pointers (kalloc
`0xffffff80…`, kext `0xffffff7f80…`). 20. Publish `changed` beside `applied`.
21. No DYLD in launchd; test recovery where it is needed. 22. Lilu user patcher
is off on this OS. 23. `ps`, not `pgrep`, inside scripts. 24. Cryptex dyld cache
is read-only. 25. Read the machine, not the manual. 26. A search needs a
positive control; no `timeout` on macOS; NVRAM diag is hex. 27. No vnode work at
plugin init. 28. Match log lines by time and pid; `/usr/bin/log`. 29. Derive
slide from your own solved pointer. 30. Boot-arg parse is exact; never name one
that prefixes another. 31. Publish with `setProperty`, read `ioreg`; values are
periodic, so poll something monotonic. 32. Check table length too. 33.
Establish which boot first. 34. Verify every key and dial the experiment depends
on. 35. Instrument our end first. 36. Log level, predicate, window all drop
answers. 37. Features stay disarmable at runtime. 38. Separately armed halves
check each other. 39. Measure in a configuration that shows the defect. 40.
Boot-arg values are binary ints. 41. Constants are per OS. 42. Don't write
collections you don't own; copy. 43. boot-args: use `efi.sh bootarg add|remove`
(OpenCore overwrites `nvram`). 44. ≥2 boots per side or interleaved A/B. 45.
Human-observed result needs its own control and repeat. 46. Check which Linux
version's method the chip uses, and that it is reached. 47. Is the output wired
and powered to this chip right now? 48. One break-it check per guard; a break
that fires nothing is a result; grep `error:` as well as `FAIL`.

Recurring error: reading a value without first establishing what makes it
meaningful. Read evidence already in hand before designing the next experiment.

## Chip facts

- GC seg0 `0x1260`, seg1 `0xa000`. DMU seg 1 `0xc0`, seg 2 `0x34c0`. BAR5 512 KB.
- Byte address = `(seg + dword) * 4`.
- Carve-out MC `0xF4_00000000` (`FB_LOCATION_BASE 0xF400`); BAR0 offset 0 = GOP
  framebuffer. `mc2pa(mc) = mc - vram_start + vram_base_offset`.
- One SDMA instance. 12 CU. `GB_ADDR_CONFIG` 0x242.
- MMHUB code path `mmhub_v2_3`, DCN `dcn_3_1_2` (`DCN_VERSION_3_1`), DPCS 4.2.0.
- Panel 1920x1080, H_TOTAL 2106, V_TOTAL 1129, 143.83 Hz (DRR moves it).
- PHY0 / DIG0 / pipe 0 are the internal panel. Never aim experiments at them.

## Boot-args

Default behaviour needs none of ours (`rb_defaults.h`).
Rescue: `sudo nvram rbgpu-arm=0` · `-rbgpuno<feature>` · `-rbgpustock` ·
`-rbgpuoff` · sentinel (automatic). Recovery and installer boot stock. Keep
`wdt=-1`.

3bnd-ed, THIS BOARD ONLY (ASUS FA507NU: iGPU 1002:1681, subsystem 1043:14c3;
SMBIOS is spoofed to MacBookPro16,2, so it is not used): the external-display
set is default. The table is `rb_board_on_tokens` in `rb_defaults.h`, gated by
`rbgpu_arg` (plugin) and `argOn` (framebuffer), which share `rb_board_effective`.
`-rbgpunoboard` is the master disarm. Elsewhere those tokens are opt-in as before.
Diagnostics stay opt-in and are never board defaults: `-rbgpudalpoke`,
`-rbgputxlog`, `-rbgpuphyregs`. `-rbgpufbsleep` is opt-in everywhere.

External display set (default on this board; still accepted): `-rbgpudal
-rbgpudalfb rbgpudalenc=dword -rbgpudalremap -rbgpudalsmufast -rbgpudalnowait
-rbgpudalnoremoval -rbgpudalaux2 -rbgpudaldmub -rbgpudmubfw -rbgpudmubwin`.
`-rbgpudalbind` is not in it (opt-in). `-rbgpudalpass` is OFF and is the
user's decision.

- `-rbgpudaldmub`: DAL may write named `DMCUB_*` registers. Holds the sentinel
  until healthy: 180 s after the accelerator attaches, with OTG0's frame counter
  moving at least 300 per 30 s (`rb_health.h`). A hang before that leaves the
  next boot stock. `sudo nvram rbgpu-safe=0` still releases it by hand.
- `-rbgpudmubfw`: loads DMCUB image as PSP set-entry 37. Works (boot 679).
- `-rbgpudmubwin` (needs daldmub): substitutes `0xF4` for the five DMCUB
  window OFFSET_HIGH writes and filters inbox commands
  (`rb_dmubfilter.h`; dial `dmubwdial allow <mask>`). Boot 682: firmware ran the
  commands, internal panel went fully dark, cause unknown. Filter not yet run.
- `-rbgpudmubopt` (3bnd-bb, needs dmubwin): ORs `0x480` into DMCUB_SCRATCH14 (boot options) on every DAL write to it; counters `dmub_opt_*`, `dmub_live_scratch14`. Apple's DAL writes 0.
- `-rbgpudalbind`: monitor attaches to Apple fb1 (dependent index 1 = ATY,Belknap@1).
- `-rbgpudalsolo` (3bnd-cw, needs `-rbgpudalbind`): skips Apple's original `initializeFixedDisplayBinding` for AMD index 0 (ATY,Belknap@0, IOAccelIndex 1), so Belknap@0 stops taking the USB-C link. Gated on the 25G342 hash and the OS row; `solo_*` counters. The index-0 recorder `fdb0_pre_*` / `fdb0_post_*` (conn, cnt, link, why) runs under `-rbgpudalbind` alone and changes nothing. Index 0 is NOT the panel (journal 3bnd-cw).
- `-rbgpunowranglerlog` disarms the 3bnd-ck AppleGPUWrangler reply recorder, which `-rbgpudalbind` arms by default (`RBWrangler` blob, `wr_*` diag; decode `tools/re/wrangler_decode.py`; read `wr_route` first).
- `-rbgpunopipelog` disarms the 3bnd-cu/3bnd-dc pipe records (five routes, `rb_pipelog.h`), which `-rbgpudalbind` or `-rbgputxlog` arms (`RBPipeLog` blob, `pipelog_*` and `pl0..pl3_*` diag, NVRAM `rbgpu-pipelog` = per call `P<idx>/<selfidx>=ret S<idx>=ret U-=ret T-=ret C-=ret`, kinds P init / S setPipeIndex / U uc init / T uc start / C caps; read `pipelog_routed` and `pipelog_why` first; `pipelog_calls` 0 = never called; `kinds` in the blob = routed mask; readout in journal 3bnd-dc).
- `-rbgputxlog` (3bnd-db, opt-in, read-only; it also arms the 3bnd-dc pipe records unless `-rbgpunopipelog`): records each AMD pipe transaction's steps (submit, perform, execute, complete) and the exec return class (`rb_txlog.h`). Readout: `RBTxLog` blob and `txlog_*` diag (read `txlog_why` first; 0 = routed), plus the NVRAM note `rbgpu-txlog` (`nvram rbgpu-txlog`), which is the one that survives a hard reset. `log show` does NOT carry plugin lines (rule 36). Interpretation and predicate: journal 3bnd-db.
- `-rbgpudaldig2` (3bnd-r, needs `rbgpudalenc=`): DAL writes whose final destination is a DIG2_/DP2_ register of 3.1.2 pass (`src/common/rb_dig2_allow.h`). Readouts `RBDIG2Pass`, `RBDIG2Drop`. 3bnd-y `-rbgpunodigen` disarms the DIG2 enable: at a DP2 trigger write (0x57d8/0x57cc) it sets DIG2 DIG_BE_EN bit 0 if clear (`src/common/rb_digen.h`); counters `digen_*`. 3bnd-aa `-rbgpudaltps3` (needs dig2 and enc) clears TPS4 (bit 7 of 0x003/0x2203) in native read replies the DAL sees; counters `tps3_*`. 3bnd-ac `-rbgpunophysnap` disarms the PHY snapshots at the phyid-2 transmitter walks (read-only; `RBPhySnap`, decode `tools/re/physnap_decode.py`; walks need `-rbgpudmubwin`). 3bnd-ad `-rbgpuphyregs` adds the RDPCSTX2 in-band registers (accepted freeze risk; `physnap_xread` breadcrumb).
- `-rbgpudalnopipe0` (3bnd-bm, needs `-rbgpudalpipe`): patches the free-pipe picker c009640 (dcn-generic) so the scan starts at pipe 1; exact 34-byte site+loop match, exactly one, else nothing (`src/common/rb_npz.h`; counters `npz_*`). Replaces the inert 3bnd-bk CC_DC_PIPE_DIS OR (removed).
- `-rbgpunopipesnap` (3bnd-bn, armed with `-rbgpudalpipe` and `-rbgpudaldmub`): read-only pipe-1 register snapshot, blob `RBPipe1Snap` v2 (3bnd-bq: 175 entries, DIG/DP instances 0 and 2; `src/common/rb_pipesnap.h`; decode `tools/re/pipesnap_decode.py`, `--pairs` for 0 vs 2); OTG0 frame is the control. Disarm with `-rbgpunopipesnap`.
- `-rbgpudaldprefclk` (3bnd-bo, needs `-rbgpudalpipe` and `rbgpudalenc=`): DP_DTO1..3_MODULO 730000000 -> 600000000 (this chip's DPREFCLK); DP_DTO0 never touched (`src/common/rb_dprefclk.h`; counters `dpref_*`).
- `-rbgpudalnovsc` (3bnd-bs, needs `-rbgpudaldig2` and `rbgpudalenc=`): clears MSA_MISC bit 0x40 (VSC SDP colorimetry) on DP1..3, the bit that stopped the sink syncing; DP0 never touched (`src/common/rb_novsc.h`; counters `novsc_*`).
- `-rbgpudalpg` (3bnd-bt, needs `-rbgpudalpipe` and `rbgpudalenc=`): DAL DOMAIN2 PG config -> chip DOMAIN1 via DC_IP_REQUEST; DAL DOMAIN1/3 PG config dropped; DAL DOMAIN2/3 PG status read from chip DOMAIN1; DOMAIN0 never touched (`src/common/rb_dalpg.h`; counters `pg_*`).
- `-rbgpudalpoke` (3dpk, needs `-rbgpudalpipe`): runtime dword read/write dial, `build/out/rbpoke r NAME|0xDW ...` or `rbpoke w NAME|0xDW 0xVAL ...` (3bu: many names or pairs per run; waits on `poke_seq`); policy `src/common/rb_poke.h`. Reads: pipe/DIG2/snapshot lists plus the 3bu read table (pipe-0 HUBP/MPCC/CNVC/DSCL/VTG, DCHUBBUB_DET0..3, COMPBUF, ARB watermark, DCN_VM). Writes: pipe/DIG2 lists plus only `DCHUBBUB_DET1_CTRL`, `DCHUBBUB_COMPBUF_CTRL` and (3bnv) the display hub `DCN_VM_CONTEXT0_*` (0x3a19..0x3a1f). Reads add `GCVM_CONTEXT0_*` (graphics hub, names via rbpoke). Never instance 0; AUX and index/data refused.
- `RBVramRead` (3bnd-bz, same arm): read-only VRAM dump through MM_INDEX, 64 KB per request, policy `src/common/rb_vramdump.h`; `tools/rbvram 0xOFF 0xLEN out` (root) and `tools/msipattern` (MSI test pattern).
- `-rbgpu1080` (3bnd-dx/dy, needs `-rbgpupipe1`): index 1 only, 1920x1080 verdict and pipe-1 + follow 1080p stage (`src/common/rb_sws.h`, `rb_pipe1.h`). DET1 and request-size words are the 720p values, INFERRED. Diag `p1_uflow` = HUBP1 underflow status (read only).
- `-rbgpudalfields` (3bnd-bp, needs `-rbgpudalpipe` and `rbgpudalenc=`): DAL 3.0.2 <-> chip 3.1.2 field layouts for ODM1..3 OPTC_DATA_SOURCE_SELECT and HUBPRET1..3 HUBPRET_CONTROL, pipes 1..3 only (`src/common/rb_fields.h`; counters `fld_*`; comparison `tools/re/fields.py`).
- `-rbgpudalpipe` (3bnd-t, needs `-rbgpudaldig2`): also passes pipes 1..3 registers, the per-pipe VUPDATE locks 1..3, DOMAIN1..3, OTG1..3 clocks and OTG1 H/V totals, and DC_IP_REQUEST_CNTL (3bnd-bq: DAL 3.0.2 0x3572 remapped to 0x3553, DOMAIN1 ungate; DOMAIN0 still out) (3bnd-u: pipe-only, WALL(pipe) on every other arm) (`src/common/rb_pipe_allow.h`); never pipe 0 or DOMAIN0. OTG0 block 0x4fea..0x5062 and OTG0_INTERRUPT_DEST 0x3616 are PANEL-walled. AUX2 conversation: `RBAux2First`, `RBAux2Last` (`tools/re/aux_decode.py`). DP training log: `RBTrainFirst`, `RBTrainLast` (decode `tools/re/train_decode.py`); DMCUB command ring: `RBDMUBFLast` (3bnd-w).
- `-rbgpupipe1` (3bnd-dh, needs `-rbgpudalpipe`): pipe-1 bring-up from the refresh thread (`src/common/rb_pipe1.h`, `rbgpu_pipe1_refresh`); only the 28 pipe-1 dwords in `rb_pipe1_dws`; viewport and pitch from OTG1; measured 1280x720 only; never pipe 0. Surface address follow is wired but has NO source yet (journal 3bnd-dh), so it never writes. Diag `p1_*`; `pipe1_armed`. Also `-rbgpupipe1` arms RBSurfRec (3bnd-dh): read-only record of every IOAccelSharedUserClient2::new_resource call (blob `RBSurfRec`, decode `tools/re/surfrec_decode.py`, `--find 0x<lo>`; diag `srec_*`).
- `-rbgpupipe1` also arms RBSurfRec-2 `RBSurfRes` (3bnd-dj): the IOSurface resource record (`src/common/rb_surfres.h`, `tools/re/surfres_decode.py`, `--find 0x<lo>`); gate = OTG1 size; journal 3bnd-dj.
- `-rbgpufollow` (3bnd-dr, needs `-rbgpupipe1`): HUBP1 follows the newest 1280x720 l10r buffer (complete hook on AMDAccelResource::complete); dial `RBGPUFollow` 0/1 or `build/out/followdial off|on|state`; `fo_why` says why not (journal 3bnd-dr).
- `-rbgpuextflip` (3bnd-dm, needs `-rbgpuagdcext` and `-rbgpupipe1`): external (fbIdx != 0) completion override (`src/common/rb_extflip.h`), vbl-paced, watchdog disarms (`rbgpu-extflip`); dial `RBGPUExtFlip`; plane source NOT wired (journal 3bnd-dm).
- `-rbgpudallinkcap` (3dlc, needs `-rbgpudal`): rewrites the four fail-safe link-cap immediates in AMDRadeonX6000Framebuffer from {1 lane, rate 6} to {2 lanes, rate 0x0a}; exactly four matches or nothing (`src/common/rb_dallink.h`). Readouts `dlc_*`.
- `-rbgpudallinkset` (3dls, needs `-rbgpudal`): runtime dial, `sudo build/out/linkset list` then `set <link> <lanes 1|2|4> <rate 0x6|0xa|0x14>` or `clear <link>`; no eDP refusal yet, so `list` first (`src/common/rb_dplinkset.h`, 3bnd-ai).
- `-rbgpudallinkpref` (3dlp, needs `-rbgpudal`): DP / DP MST link preference 2 lanes, rate 0x0a at boot; routes the setter (0xc0c7fd0) and the preferred-or-cap getter (0xc0c8134). eDP and LVDS never touched (`src/common/rb_dlpref.h`, 3bnd-an).
- `-rbgpudigfe` (3bnd-ae, needs `-rbgpudaldig2` and `rbgpudalenc=`): at the DP2 trigger writes, SYMCLKC 0x162 to Linux 0x221 and DIG2_DIG_BE_CNTL 0x5770 bit 10 (`src/common/rb_digfe.h`); readouts `digfe_*`.
- `-rbgpunomodelog` (3bnd-bg, default ON under `-rbgpudal`): disarms the RBModeLog recorder (validateDetailedTiming / addTimingInfo / validateTimingForSafeMode log; `tools/re/modelog_decode.py`).
- `-rbgpumodeallow` (3bi, needs `-rbgpudal`): routes notifyModeValidation and returns 0 for 0xe00002e6 only (`src/common/rb_modeallow.h`); counters `modeallow_*`.
- `-rbgpuagdcext` (3bnd-cq, needs `-rbgpuagdc`): 0x980 lists every `AMDRadeonX6000_AmdRadeonFramebuffer` on this GPU (panel first, then ascending registry ID); 0x711 accepts an index naming a listed entry; readouts `agdc_ext_*` (`src/common/rb_agdc_ext.h`).
- `-rbgpudisplaypipe` (default ON; 3bnd-dd): the 2ct found_framebuffer hook stages the first four calls as
  `fbadopt_1..4` = ms<<16 | count_before<<4 | ret<<1 | passed (`src/common/rb_fbadopt.h`). Bad-boot question
  (journal 3bnd-dd): are the GPUWrangler `fb0..fb5` tokens -1 at accelerator start, and when do the calls land.
- `-rbgpuhevc` hardware HEVC · `-rbgpufbedid` panel EDID · `-rbgpufbnative` ·
  `-rbgpufbhidpi` · `-rbgpuosforce`.
- Other `-rbgpufb*` experiment args: see the long card (git) or grep the journal.
  `dmubbl dig` / `dto` **write with no argument**. `dptrain tps=3/4` degrades the
  sink until reboot.
- Dangerous: `-rbgpuagdcearly` (wedges), `-rbgpufbmatch` (kills accelerator),
  `-rbgpumcreg` (hang; user's decision).

Runtime dials and tunables: grep `setProperties` / `rbgpu*=` in source. Do not
flip the `holdset` default. Diag counters: `ioreg -rl -c RembrandtGPUPeer`
`RBGPUDiag` (decimal; NVRAM copy is hex and truncated).

STOP_FW is refused by `rb_dmub.h`'s allowlist; unblocking needs user approval.

## Closed — don't reopen without new evidence

Page flipping; forcing `UseIOPresentment`; AGDC capabilities; plane count;
gamma; tiling writes; frame-rate ceiling; HPD→PHY register; polling
`checkTimestamps()`; efficiency (moved to `~/Developer/Econized`); hand-driving
DIG2/PHY2 from our own framebuffer (300-310); Apple framebuffer under a private
match category (3ext).

## Open

External display first picture (3bnd-bv) is a mirror of pipe 0's surface; next: MSI desktop found at 0xF4_+low dword but tiled, likely DCC (3bnd-bx); make it linear or uncompressed, bake the pipe-1 fixes into the plugin, then colors, 1080p (now 1280x720), 100 Hz, hotplug; random wedge (unretired GFX work); Dock icon black-line
flicker (screenshot pending); Ventura/Sonoma unmeasured.
