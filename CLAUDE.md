# RembrandtGPU — notes for Claude

**Reference card. Keep it short. Findings go in `docs/JOURNAL.md`** (grep by tag,
never read whole; newest entries = current state). Also `docs/PLAN.md`,
`docs/RULES.md`. The long version of this card: `git show e1f15750:CLAUDE.md`.
Older deleted docs: `git show d8fc2b70^:docs/EXTERNAL-DISPLAY.md` (etc).

Goal: acceleration for Radeon 680M (Rembrandt, `1002:1681`, GC 10.3.3,
DCN 3.1.2) on macOS. ASUS TUF A15 FA507NU, Ryzen 7 7735HS, macOS 26.7.3
(25G342) — check `sw_vers`. OpenCore. Offsets and addresses are per OS.

**Works:** armed boot = accelerated (Metal 3, HWLibs race ordered, internal panel
on `RBAMDFramebuffer`, WebGL MSAA fixed, GL swizzle cave). Arming is default
(`src/common/rb_defaults.h`); sentinel `rbgpu-safe` makes a boot that dies
within 60 s come up stock (an orderly restart with the panel scanning does
not count, 3bnd-ho).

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

Per-arg reference: `docs/BOOTARGS.md` (grep the arg). Default behaviour needs none of ours (`rb_defaults.h`).
Rescue: `sudo nvram rbgpu-arm=0` · `-rbgpuno<feature>` · `-rbgpustock` · `-rbgpuoff` · sentinel (automatic; clears after 180 s healthy). Recovery and installer boot stock. Keep `wdt=-1`. Edit boot-args only with `efi.sh bootarg add|remove`.

This board only (ASUS FA507NU, iGPU 1002:1681 subsys 1043:14c3; SMBIOS is spoofed): the external-display set is default (`rb_board_on_tokens` in `rb_defaults.h`); `-rbgpunoboard` is the master disarm. Opt-in everywhere: diagnostics (`-rbgpudalpoke`, `-rbgputxlog`, `-rbgpuphyregs`), `-rbgpufbsleep`, `-rbgpudbgptr` (releases RBSurfRes). `-rbgpudalpass` is OFF and the user's decision. `-rbgpufollow` / `-rbgpupipe1`: pipe-1 follower, dials `build/out/followdial`.
Dangerous: `-rbgpuagdcearly` (wedges), `-rbgpufbmatch` (kills accelerator), `-rbgpumcreg` (hang; user's decision).
Runtime dials: grep `setProperties` / `rbgpu*=`. Diag counters: `ioreg -rl -c RembrandtGPUPeer` `RBGPUDiag` (decimal; NVRAM copy is hex and truncated). STOP_FW is refused by `rb_dmub.h`; unblocking needs user approval.

## Closed — don't reopen without new evidence

Page flipping; forcing `UseIOPresentment`; AGDC capabilities; plane count;
gamma; tiling writes; frame-rate ceiling; HPD→PHY register; polling
`checkTimestamps()`; efficiency (moved to `~/Developer/Econized`); hand-driving
DIG2/PHY2 from our own framebuffer (300-310); Apple framebuffer under a private
match category (3ext).

## Open

External display first picture (3bnd-bv) is a mirror of pipe 0's surface; next: MSI desktop found at 0xF4_+low dword but tiled, likely DCC (3bnd-bx); make it linear or uncompressed, bake the pipe-1 fixes into the plugin, then colors, 1080p (follower picks a wrong 1080p buffer, journal 3bnd-eo/ep), sleep-wake with the in-plugin PAT fix (3bnd-gv); port detection (3bnd-gu); random wedge (unretired GFX work); Dock icon black-line
flicker (screenshot pending); Ventura/Sonoma unmeasured.
