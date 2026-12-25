# Boot-args reference (moved out of CLAUDE.md)

Per-argument notes. Newest behaviour: docs/JOURNAL.md (grep the tag).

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
- `RBVramFloor` (3bnd-et, runtime, RAM only): bytes, the read floor for RBVramRead; clamped to 4..16 MB, default 16 MB (0 or unaligned = default); effective value in `RBVramFloorEff`; `tools/rbvram --floor 0x700000 0x700000 0x1000 out` (root).
- `-rbgpu1080` (3bnd-dx/dy, needs `-rbgpupipe1`): index 1 only, 1920x1080 verdict and pipe-1 + follow 1080p stage (`src/common/rb_sws.h`, `rb_pipe1.h`). DET1 and request-size words are the 720p values, INFERRED. Diag `p1_uflow` = HUBP1 underflow status (read only).
- `-rbgpudalfields` (3bnd-bp, needs `-rbgpudalpipe` and `rbgpudalenc=`): DAL 3.0.2 <-> chip 3.1.2 field layouts for ODM1..3 OPTC_DATA_SOURCE_SELECT and HUBPRET1..3 HUBPRET_CONTROL, pipes 1..3 only (`src/common/rb_fields.h`; counters `fld_*`; comparison `tools/re/fields.py`).
- `-rbgpudalpipe` (3bnd-t, needs `-rbgpudaldig2`): also passes pipes 1..3 registers, the per-pipe VUPDATE locks 1..3, DOMAIN1..3, OTG1..3 clocks and OTG1 H/V totals, and DC_IP_REQUEST_CNTL (3bnd-bq: DAL 3.0.2 0x3572 remapped to 0x3553, DOMAIN1 ungate; DOMAIN0 still out) (3bnd-u: pipe-only, WALL(pipe) on every other arm) (`src/common/rb_pipe_allow.h`); never pipe 0 or DOMAIN0. OTG0 block 0x4fea..0x5062 and OTG0_INTERRUPT_DEST 0x3616 are PANEL-walled. AUX2 conversation: `RBAux2First`, `RBAux2Last` (`tools/re/aux_decode.py`). DP training log: `RBTrainFirst`, `RBTrainLast` (decode `tools/re/train_decode.py`); DMCUB command ring: `RBDMUBFLast` (3bnd-w).
- `-rbgpupipe1` (3bnd-dh, needs `-rbgpudalpipe`): pipe-1 bring-up from the refresh thread (`src/common/rb_pipe1.h`, `rbgpu_pipe1_refresh`); only the 28 pipe-1 dwords in `rb_pipe1_dws`; viewport and pitch from OTG1; measured 1280x720 only; never pipe 0. Surface address follow is wired but has NO source yet (journal 3bnd-dh), so it never writes. Diag `p1_*`; `pipe1_armed`. Also `-rbgpupipe1` arms RBSurfRec (3bnd-dh): read-only record of every IOAccelSharedUserClient2::new_resource call (blob `RBSurfRec`, decode `tools/re/surfrec_decode.py`, `--find 0x<lo>`; diag `srec_*`).
- `-rbgpupipe1` also arms RBSurfRec-2 `RBSurfRes` (3bnd-dj): the IOSurface resource record (`src/common/rb_surfres.h`, `tools/re/surfres_decode.py`, `--find 0x<lo>`); gate = OTG1 size; journal 3bnd-dj.
- `-rbgpupipe1` also arms RBLayers (3bnd-ey): read-only record of every IOSurface resource of any size ('BGRA' or 'l10r', bounds in `src/common/rb_layers.h`), each with its resolved VRAM address (blob `RBLayers`, withheld without `-rbgpudbgptr`; decode `tools/re/layers_decode.py`). Diag `ly_*` (`ly_seen`, `ly_refused_*`, `ly_resolved`, `ly_sz_<w>x<h>`). Completes are noted only with `-rbgpufollow` (the complete hook). No new boot arg; no register written.
- `-rbgpufollow` (3bnd-dr, needs `-rbgpupipe1`): HUBP1 follows the newest 1280x720 l10r buffer (complete hook on AMDAccelResource::complete); dial `RBGPUFollow` 0/1 or `build/out/followdial off|on|state`; `fo_why` says why not (journal 3bnd-dr). Dial `RBGPUFollowFlip` 0/1 (default 1, 3bnd-ev): ORs the vertical flip 0x600 into the HUBP1 format word (0x608 BGRA, 0x60a l10r, the WindowServer surface is bottom-up); `build/out/followdial flip on|off`; readouts `fo_flip`, `fo_fmt_hubp`, `fo_fmt_dpp`.
- `-rbgpuextflip` (3bnd-dm, needs `-rbgpuagdcext` and `-rbgpupipe1`): external (fbIdx != 0) completion override (`src/common/rb_extflip.h`), vbl-paced, watchdog disarms (`rbgpu-extflip`); dial `RBGPUExtFlip`; plane source NOT wired (journal 3bnd-dm).
- `-rbgpudallinkcap` (3dlc, needs `-rbgpudal`): rewrites the four fail-safe link-cap immediates in AMDRadeonX6000Framebuffer from {1 lane, rate 6} to {2 lanes, rate 0x0a}; exactly four matches or nothing (`src/common/rb_dallink.h`). Readouts `dlc_*`.
- `-rbgpudallinkset` (3dls, needs `-rbgpudal`): runtime dial, `sudo build/out/linkset list` then `set <link> <lanes 1|2|4> <rate 0x6|0xa|0x14>` or `clear <link>`; no eDP refusal yet, so `list` first (`src/common/rb_dplinkset.h`, 3bnd-ai).
- `-rbgpudallinkpref` (3dlp, needs `-rbgpudal`): DP / DP MST link preference 2 lanes, rate 0x0a at boot; routes the setter (0xc0c7fd0) and the preferred-or-cap getter (0xc0c8134). eDP and LVDS never touched (`src/common/rb_dlpref.h`, 3bnd-an).
- `-rbgpudalhbr2` (3bnd-fk, needs `-rbgpudallinkpref`, on by default on this board): the preference asks for HBR2 (0x14) instead of HBR (0x0a). Needed for 1080p above 60 Hz. Board default since 3bnd-fl; disarm with `-rbgpunodalhbr2` if the external stays dark.
- `-rbgpuirq` (3bnd-fv, on by default on this board): once the DAL register path, the ring hooks and a live scheduler are there, turns GPU job interrupts on (`ihring on`); without it finished jobs are only seen by the 1.7 ms poll. Disarm with `-rbgpunoirq`. Diag `irqboot_armed/rc/ticks/mode`; `ihring off` still works at runtime.
- `-rbgpunoextvbl` — 3bnd-fm: start with the external flips on the old 20 ms timer (capped at 50 fps) instead of OTG1 scanout pacing. Live dial `RBGPUExtPace` (0/1).
- `-rbgpudigfe` (3bnd-ae, needs `-rbgpudaldig2` and `rbgpudalenc=`): at the DP2 trigger writes, SYMCLKC 0x162 to Linux 0x221 and DIG2_DIG_BE_CNTL 0x5770 bit 10 (`src/common/rb_digfe.h`); readouts `digfe_*`.
- `-rbgpunomodelog` (3bnd-bg, default ON under `-rbgpudal`): disarms the RBModeLog recorder (validateDetailedTiming / addTimingInfo / validateTimingForSafeMode log; `tools/re/modelog_decode.py`).
- `-rbgpumodeallow` (3bi, needs `-rbgpudal`): routes notifyModeValidation and returns 0 for 0xe00002e6 only (`src/common/rb_modeallow.h`); counters `modeallow_*`.
- `-rbgpuagdcext` (3bnd-cq, needs `-rbgpuagdc`): 0x980 lists every `AMDRadeonX6000_AmdRadeonFramebuffer` on this GPU (panel first, then ascending registry ID); 0x711 accepts an index naming a listed entry; readouts `agdc_ext_*` (`src/common/rb_agdc_ext.h`).
- `-rbgpudisplaypipe` (default ON; 3bnd-dd): the 2ct found_framebuffer hook stages the first four calls as
  `fbadopt_1..4` = ms<<16 | count_before<<4 | ret<<1 | passed (`src/common/rb_fbadopt.h`). Bad-boot question
  (journal 3bnd-dd): are the GPUWrangler `fb0..fb5` tokens -1 at accelerator start, and when do the calls land.
- `-rbgpu1440` 2560x1440 on the external up to 100 Hz (needs the 1080p set; 3bnd-ht, not booted on a 1440p sink) ·
- `-rbgpuvcnfw` answer HWLibs' lookup of `ativvaxy_vcn3_1.dat` with AMD's VCN 3.1 image (3bnd-hq, experiment) ·
  `-rbgpuvcnalloc` run Apple's real encode-channel allocation inside the 2cc stub (experiment) ·
- `-rbgpuvcnpower` power the video engine up at SMU bringup (dial `followdial vcnpower on|off` does it live)
- `-rbgpuvcnstatic` plain video-engine start: HWLibs `EnableVCNSecureLoad` read as 0, only if the power-up was answered OK (`vcnstatic_applied`)
- `-rbgpummhub` move Apple's video-hub (MMHUB) register table to this chip's 2.3 layout (`rb_mmhub.h`); experiment, can affect display
- `-rbgpuhevc` hardware HEVC (experiment; also sets `IOGVACodec` on the accelerator and patches two bytes in Apple's video libraries, `rb_venc.h`, 25G342 only) · `-rbgpufbedid` panel EDID · `-rbgpufbnative` ·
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

- `-rbgpunoztile` (3bnd-ge): the linear force (2ld/2lf) rewrites depth, stencil
  and multisample surfaces to linear again. That is the broken old behaviour
  (GL window depth/MSAA buffers fail to present); here as the disarm.

- `-rbgpufbcursor` (3bnd-gj, framebuffer; a default since 3bnd-gr, off:
  `-rbgpunofbcursor`): hardware cursor on the internal panel. Its video memory
  sits above the boot picture (8 MB at 1080p), reserved by the plugin. Live:
  `sudo build/out/fbcursor off|on`.

- `-rbgpunocurhi` (3bnd-gn): leave the DAL's cursor address-high word as
  written (0x1, not video memory here: the external pointer is a white square).

- `-rbgpunocurnow` (3bnd-gp/gq): apply the external pointer only on the display's
  refresh interrupt, as Apple does (it stutters here). Live: `fbcursor now on|off`.

- `-rbgpuibwb` (3bnd-gs; a default, off: `-rbgpunoibwb`): Metal's command-buffer
  pools in cached memory instead of write-combined (one byte, per app, when it
  opens the GPU). Check: `build/out/ibwhere` reads its command buffer at
  GB/s, not ~140 MB/s.

- `-rbgpupatwc` (3bnd-gt; a default, off: `-rbgpunopatwc`): restores
  write-combining on AMD installs whose "Fix PAT" CPU patch makes it uncached,
  without editing config.plist. diag `pat_state` 1 applied, 2 config already
  fixed, 3 no such patch, 4 symbol, 5 write refused, 6 off/other OS, 7 ran but
  PAT entry 6 is still not write-combining.

- `-rbgpuhpd` (3bnd-gu; a default, off: `-rbgpunohpd`): passes Apple's writes to
  HPD2's interrupt control, so plugging and unplugging the external monitor is
  reported while running. Without it they are dropped (`RBDIG2Drop`, 0x53e5).

- `-rbgpunoextdisp` (3bnd-hm): the external-display set is on by default on
  every Rembrandt board (v2.0 needed `-rbgpuextdisp`); this turns it off on a
  board other than the FA507NU. Elsewhere it goes on the port
  `rbgpu_port_latch()` picks (one monitor, plugged in at boot). `rbgpuport=1..4` forces a port (PHY B..E),
  `-rbgpunoport` stops any choice. diag `port_hpd_sense`, `port_hpd_en`,
  `port_pick_rc` (0 ok, else `RB_PORTPICK_E_*`), `port_pick`, `port_used` (7 none).
