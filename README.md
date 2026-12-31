<p align="center">
  <img src="assets/brand/radeonized-icon.png" alt="Radeonized" width="200">
</p>

<p align="center">
  <b>Graphics for the AMD Radeon Rembrandt on macOS.</b><br>
  A kernel extension, a Lilu plugin and a framebuffer for Rembrandt APUs, booted through OpenCore.
</p>

<p align="center">
  <img alt="macOS Sequoia and Tahoe" src="https://img.shields.io/badge/macOS-Sequoia%20%7C%20Tahoe-0B0D12?logo=apple&logoColor=white">
  <img alt="Rembrandt 1002:1681" src="https://img.shields.io/badge/GPU-Radeon%20680M/660M%20(1002%3A1681)-E0242B?logo=amd&logoColor=white">
  <img alt="OpenCore" src="https://img.shields.io/badge/boot-OpenCore-7C5CFF">
  <img alt="License MIT" src="https://img.shields.io/badge/license-MIT-blue">
</p>

<p align="center"><b>English</b></p>

---

## What works

Measured on one machine, an ASUS FA507NU (Ryzen 7 7735HS) on macOS Tahoe 26.7,
with the firmware set to iGPU-only (Eco) mode. Everything is recorded in
`docs/JOURNAL.md`; what changed in the latest release is in
[`docs/RELEASE-v2.0.2.md`](docs/RELEASE-v2.0.2.md).

- **Metal 3 acceleration**, with Apple's compositor on the GPU. Geekbench 7
  Metal about 25k with 3 GB of video memory.
- **The built-in panel**, with brightness, a hardware pointer and the refresh
  rate read from the panel.
- **An external display over USB-C** (FA507NU only): its own desktop, up to
  100 Hz at 1080p. Other laptops: v2.0 needs `-rbgpuextdisp`; it is on by default after v2.0
  (off: `-rbgpunoextdisp`). Seen working on one other laptop.
- **OpenGL apps**, including Minecraft and Steam.
- **It gets out of the way.** Recovery and the installer come up stock, and a
  boot that does not survive 60 seconds makes the next one stock.

## What does not work yet

- **Sleep.** There is no real sleep; the laptop panel stays lit and frozen.
- **The video engine**, so video encode and decode use the processor. FaceTime
  screen sharing sends a black picture.
- **HDMI audio**, DRM video in Safari and scaled HiDPI tiers.
- **The external display** is occasionally not noticed when unplugged, or stays
  dark after display sleep (sleep and wake again, or replug).
- **macOS versions.** Sequoia and Tahoe are claimed; the speed and restart
  fixes act on Tahoe only.
- **Device IDs.** Measured on `1002:1681`; `1002:164d` is matched but unbooted.

## What it needs

- A Ryzen 6000 / 7x35 laptop with a Rembrandt iGPU, booting macOS via OpenCore
- macOS Sequoia (15) or Tahoe (26)
- Lilu in the EFI
- **The firmware set to iGPU-only (Eco) mode.** On a switchable-graphics
  laptop the panel and its backlight can be wired to the discrete GPU, and
  then none of this reaches the screen. It is a firmware setting, not
  something software can work around.
- SIP relaxed enough to load unsigned kexts

## Installing with the app

`app/` is **Radeonize**, a macOS app that does the whole install. See
`app/README.md`.

It checks the Mac is a Rembrandt machine on a supported macOS, takes the release
built into it (or downloads the latest one) and verifies its checksum, lists the
EFI partitions and marks the one holding OpenCore, then installs both kexts by
their two different mechanisms: the plugin into `EFI/OC/Kexts/` with
`config.plist` edited to load it after Lilu, and the framebuffer into
`/Library/Extensions/` with the auxiliary kernel collection rebuilt. The driver
reads this machine's own VBIOS from its ACPI tables at boot.

Every change is backed up first, into
`/Library/Application Support/Radeonize/backups/`, and can be restored from
there. Each write is verified before the app reports success, and rolls back
if verification fails. Root is used only by one small helper script, through
the standard administrator prompt.

Reboot when it finishes.

## Building

You need Xcode (or its Command Line Tools) and three sources that are not in
this repository:

- **MacKernelSDK** headers and libraries, placed at `third_party/MacKernelSDK`.
- **Lilu**, placed at `third_party/Lilu`. Lilu is BSD-3-Clause.
- One Linux header, which `sh tools/fetch_linux_ref.sh` fetches into
  `third_party/linux-ref` pinned to v6.6 and checked against its digest. The
  host tests include it unmodified so they check the power-management code
  against the kernel's own struct definitions rather than a transcription of
  them.

```sh
sh tools/fetch_linux_ref.sh   # the one kernel header the tests include
make kext tools               # build the probe kext and the host tests
make fbkext                   # build the framebuffer kext
make plugin                   # build the Lilu plugin (needs Lilu)
make plugin RELEASE=1         # the same plugin, carrying nobody else's bytes
```

`make kext` runs the host tests first. Never load a kext whose host tests fail.

`RELEASE=1` is what a published binary is built with, and it builds into
`build-release/` so it can never pick up an object file from a development
build. The one thing it leaves out is the board's VBIOS, which is not this
project's to hand on; it picks up the machine's own instead, as the next
section describes. Everything else is identical.

`NOFW=1` additionally leaves out the AMD firmware images that the
experimental PSP path can substitute. Nothing in the shipping configuration
reads them — the path that would is a dry run without `-rbgpupsphw` — but
**do not ship a build made with it yet**:

> **Open defect: the accelerator races HWLibs, and the margin is ~3 ms.**
> HWServices starts two children asynchronously — HWLibs, by IOKit matching,
> and the accelerator, internally — and the accelerator's `createHWInterface`
> needs a patch this plugin applies to HWLibs once it is loaded. Three
> archived good boots win that race by 2.5, 2.6 and 3.6 ms. Dropping the
> firmware images shrinks the plugin from 1818032 bytes to 455088 and moves
> the margin to **−67.8 ms**: three consecutive boots came up unaccelerated,
> with the patch landing 68 ms after the accelerator had given up. The
> firmware bytes are therefore ballast that happens to win a race, and the
> race is the real defect. It should be ordered explicitly rather than won on
> timing, because a faster or slower disk decides it.

## The VBIOS

Apple's graphics stack wants the card's video BIOS as an `ATY,bin_image`
property, and on an APU there is no ROM to read it from — the image lives in
an ACPI table called VFCT, which is why a released build ships without one
and picks up the machine's own instead.

The app does this step by itself. By hand, it is:

```sh
sudo tools/efi.sh sysreport-on     # ask OpenCore to dump the ACPI tables, then reboot
sudo tools/efi.sh vbios            # pull the image out of the VFCT table
python3 tools/vbios_plist.py build-release/out/RembrandtGPU.kext firmware/680m-vbios.rom
python3 tools/vbios_plist.py build-release/out/RembrandtGPU.kext --check
```

That writes the image into the kext's own `Info.plist`, where IOKit hands it
to the driver on the next boot. A development build already has one compiled
in, and the bundle's copy wins over it, so either can be swapped for the
other without rebuilding. The peer logs which of the two it used, and says so
plainly when it has neither.

## Installing manually

Installing changes the EFI and the system kernel collection. Read
`docs/RULES.md` first.

```sh
sudo tools/efi.sh install     # add the plugin to the OpenCore EFI
sudo tools/fbinstall.sh       # rebuild the auxiliary kernel collection with the framebuffer
```

Reboot after each step. Both print the UUID they installed — check it against
what was just built, because an install that silently did nothing looks
exactly like one that worked. `sudo tools/efi.sh status` shows what is in the
EFI right now, and `tools/efi.sh restore` and the app's Restore button put
back the configuration saved before a change.

## If a boot goes wrong

In rough order of bluntness, as boot-args or NVRAM keys:

| | what it does |
| --- | --- |
| *(nothing)* | a boot that dies inside 60 s makes the next one stock by itself |
| `sudo nvram rbgpu-arm=0` | acceleration off next boot |
| `-rbgpustock` | every feature off, plugin otherwise alive |
| `-rbgpuoff` | the plugin loads and does nothing — the documented rescue |

Recovery always boots stock, so it stays available as a way back.

## Layout

- `src/kext/` — `RembrandtProbe`, a read-only probe of the GPU.
- `src/fbkext/` — `RBAMDFramebuffer`, the framebuffer kext for the built-in panel.
- `src/plugin/` — `RembrandtGPU`, the Lilu plugin that boots from the OpenCore EFI.
- `src/common/` — shared C code used by the kexts, the plugin and the host tests.
- `tools/` — build helpers, install scripts (`efi.sh`, `fbinstall.sh`) and probes.
- `tests/data/` — the IP discovery table read off the GPU, which two of the
  host tests check the code's register segments against.
- `app/` — Radeonize, a macOS app that checks the Mac and installs the kexts.
- `docs/PLAN.md`, `docs/JOURNAL.md`, `docs/RULES.md` — the plan, the measured
  record, and the engineering rules the code follows.

Every register offset in the code cites the Linux header it was taken from.

## License

Code in this repository is MIT licensed. See `LICENSE`. That covers the code
and nothing else, and the build is arranged so that it does not have to cover
anything else:

- **Lilu** and **MacKernelSDK** are fetched separately and keep their own
  licenses. Lilu is BSD-3-Clause.
- The one **Linux** header the tests include is GPL-2.0-only, is fetched by
  `tools/fetch_linux_ref.sh` rather than copied in here, and is used by the
  host tests only. Register offsets quoted in comments cite the kernel header
  they came from.
- The **VBIOS** belongs to the board vendor. A released build carries none;
  it uses the image already present in the machine it is installed on.
- The **AMD firmware images** from linux-firmware are embedded **whole and
  byte-exact** by `src/plugin/fw_blobs.S` and sliced at runtime by
  `src/common/rb_fwhdr.h`, so every byte the binary carries is a verbatim copy
  of an upstream file. They are fetched by `sh tools/fetch_amd_fw.sh`, verified
  by digest, and are **not** in this repository. They keep
  AMD's own license, reproduced verbatim in
  [`third_party/LICENSE.amdgpu`](third_party/LICENSE.amdgpu) as that license
  requires, with the summary and the notices in
  [`third_party/README.md`](third_party/README.md). It permits installing,
  reproducing, copying and distributing the microcode **in binary form only**,
  free of license fees, on three conditions: no reverse engineering,
  decompilation or disassembly of the microcode, and reproduction of the
  copyright notice, permission notice and disclaimers in the accompanying
  materials — which is what those two files are. It sets **no condition about
  distributing the files unmodified**; an earlier version of this section said
  otherwise and was wrong. Nothing here disassembles the microcode: the images
  are moved as opaque bytes, and `LICENSE.amdgpu` is copied into the built
  bundle's `Contents/Resources/` so it travels with the binary rather than only
  with this repository.
  `NOFW=1` builds without them, but **that build is not expected to
  accelerate**: boot 542 measured `yc_swapped 12`, so the images are consumed
  twelve times on an accelerated boot and are functionally required.
