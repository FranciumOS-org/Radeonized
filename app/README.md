# Radeonize

A small macOS app that installs [Radeonized](https://github.com/FranciumOS-org/Radeonized)
(Radeon 680M / Rembrandt, `1002:1681`) on Intel Macs running OpenCore.

## What it does

1. **Checks the Mac:** Intel only, a Rembrandt GPU on the PCI bus, macOS Sequoia (15) or Tahoe (26). Warns when an NVIDIA GPU is active, which means hybrid mode.
2. **Gets the release:** from the release built into the app when there is one (no network), or otherwise by downloading the latest GitHub release. Either way the zip is checked against its `.sha256` before anything is unpacked.
3. **Lists EFI partitions** (mounted or not, internal or USB, SSD or HDD) and marks the one with OpenCore.
4. **Installs two kexts, by two mechanisms:**
   - `RembrandtGPU.kext` → `EFI/OC/Kexts/`, after Lilu, with `config.plist` edited (same as `tools/efi.sh`).
   - `RBAMDFramebuffer.kext` → `/Library/Extensions/`, then the auxiliary kernel collection rebuilt with `kmutil` (same as `tools/fbinstall.sh`).
5. **Backs up before every change** into `~/Library/Application Support/Radeonize/backups/`, and restores from there.
6. **Builds a diagnostics report** you can read and edit before sending. Nothing is sent without a click.

## Build

```sh
./scripts/make-app.sh      # → build/Radeonize.app (ad-hoc signed, Intel, online only)
./scripts/make-dmg.sh      # → build/Radeonize-<version>.dmg, the app and an Applications link
```

Requires the Command Line Tools (`swift build`). No Xcode project is needed. The version is
`RADEONIZE_VERSION` in `make-app.sh` (default `0.1.0`); `make-dmg.sh` reads it back from the
built app, so the image name cannot drift from the app.

## Offline installer

Some Macs have no Ethernet or Wi-Fi while they are being set up, and the app is carried over
on a USB stick. An app built with a release inside installs with no network at all.

**Build it.** Put the release zip and its `.sha256` where you can reach them, then:

```sh
./scripts/make-dmg.sh --offline ../Radeonized-0.1.1.zip    # → build/Radeonize-0.1.0-offline.dmg
./scripts/make-app.sh --bundle-release ../Radeonized-0.1.1.zip   # → build/Radeonize.app only
```

`RADEONIZE_RELEASE_ZIP=<zip>` does the same as the flag. Without it the build is online only,
exactly as before. The offline image is named with `-offline`, so the two cannot be mixed up.

**What the build refuses.** `make-app.sh` checks the zip before it compiles anything, and stops
with exit status 1 and a reason for each of these: a `.sha256` that is missing, or does not
match the zip; a zip that does not contain both `RembrandtGPU.kext` and `RBAMDFramebuffer.kext`;
and any video BIOS in the zip. The last covers an `ATY,bin_image` key, a property-list data
blob of 4 KB or more, the `ATOMBIOS` signature inside either kext, and any `.rom` or `vfct.aml`
file. The checks are in `scripts/check-release-zip.py`.

**What it carries.** The image holds the app and the Applications link, as the online image
does. Inside the app, `Contents/Resources/offline/` holds the zip, its `.sha256`, and a
`manifest.json` with the tag, the zip name and the SHA-256. The app is signed after those files
are added, so the signature covers them.

**How it behaves.** An app with a release inside is offline-first. At launch it checks the
embedded zip against both its own `.sha256` and the manifest, unpacks it the same way a download
is unpacked (into `~/Library/Application Support/Radeonize/releases/<tag>/`), and shows
*Using the release built into this app (vX.Y.Z)*. It opens no network connection on its own.
The only control that goes online is **Check online for a newer release**, which runs the
download path. The diagnostics report is still built and sent only when you ask.

**Check the checksum by hand.** Open the app's contents (right-click, Show Package Contents, or
`cd` into `Radeonize.app/Contents/Resources/offline`), then:

```sh
shasum -a 256 -c Radeonized-0.1.1.zip.sha256    # prints "Radeonized-0.1.1.zip: OK"
grep sha256 manifest.json                        # the same 64 hex digits
```

**No video BIOS in the release.** The offline installer carries the release's own files and
nothing else. The release has no video BIOS, and the driver reads the machine's own ACPI `VFCT`
table at boot, as described above. The build refuses a zip that carries one. A development
`build/` plugin is never a release and must not be handed out.

**Test it without a network.** `Radeonize.app/Contents/MacOS/Radeonize --selftest-offline` runs
the built-in check with no window, prints the tag and the two kext paths, and exits. To show that
it needs no network, run it under a sandbox that denies sockets:

```sh
sandbox-exec -p '(version 1)(allow default)(deny network*)' \
    build/Radeonize.app/Contents/MacOS/Radeonize --selftest-offline
```

## Privileged steps

Every change to the EFI or the kernel collection runs `radeonize-helper.sh` as root through
the standard macOS administrator prompt. The helper is the only root code path. It:

- saves the state it is about to replace,
- writes,
- verifies (the EFI config lints; the UUID of the framebuffer is inside the live collection),
- rolls back if verification fails.

## The VBIOS step is gone

A released `RembrandtGPU.kext` carries no video BIOS: the image belongs to the board
vendor, so the driver uses the one already on the machine it runs on. Since 3vb-e it
**reads that image itself, in the kernel, at boot** - out of the machine's own ACPI
`VFCT` table, via `AppleACPIPlatformExpert`'s table cache. The installer does nothing
for it: no SysReport, no dumped `.aml`, no `Info.plist` injection and no extra reboot.
`Core/VFCT.swift` and the `sysreport` / `vfct-dump` helper verbs implemented that old
route and have been deleted.

Confirmed on boots 552, 553 and 554 of the reference machine, the last of those with a
release build that had no baked image to fall back on. After a first boot, the
diagnostics report carries the verdict:

- `vbios_src` - 3 means the image came from ACPI, 1 means a manually injected override,
  absent means none was published at all.
- `acpivbios` - 0 means the ACPI route succeeded; any other value is its refusal code.
- `acpivb_how` - 0 means this macOS version is not one the route is measured on, so it
  declined on purpose rather than dereferencing a guess.

If a board ever turns up whose firmware publishes no usable `VFCT`, the manual override
still exists outside the app: `tools/vbios_plist.py <kext> VFCT.aml` in the source tree,
documented in the release's `README-INSTALL.md`.

## Before you ship

- Reports go to `https://reports.jetpixel.space/report`, set in
  `Sources/Radeonize/Core/DiagnosticsReport.swift` and matched by the custom-domain route in
  `worker/wrangler.toml`. The private viewer is `https://reports.jetpixel.space/admin`.
- Deploy `worker/` (`npx wrangler r2 bucket create radeonize-reports`, then `npx wrangler deploy`).
  **`/admin*` must be behind Cloudflare Access before the domain resolves** - the worker serves
  that path with no authentication of its own, so until Access is in front of it anyone who
  guesses the URL can read every submitted report. Only `/report` is meant to be public.
- Until the worker is deployed at that hostname, uploading a report fails; the report itself is
  still shown in the app and can be pasted into an issue by hand.
- The kexts are released from the repository root, not from here: `Radeonized-<tag>.zip`
  containing `RembrandtGPU.kext`, `RBAMDFramebuffer.kext`, `README-INSTALL.md`,
  `LICENSE.amdgpu` and `tools/`.
- **A release needs `Radeonized-<tag>.zip.sha256` beside the zip**, or `ReleaseFetcher`
  stops with "has no .zip with a matching .sha256" before downloading anything - v0.1.0
  shipped without it and the app refused the release it was built for. `shasum -a 256
  Radeonized-<tag>.zip > Radeonized-<tag>.zip.sha256` is the whole step. The fetcher pins
  the sidecar to the zip's own name, so shipping a `.dmg.sha256` as well is safe.

## Not tested on hardware yet

This build compiles and the helper's EFI config edit was checked on a sample plist. The
install and restore paths have **not** been run on a real EFI or kernel collection. Test them
on a machine you can recover, with a known-good OpenCore boot entry available.

## Requirements on a tester's Mac

The installed app needs only what ships with macOS. It does not need Xcode or the
Command Line Tools: the UUID is read in Swift (`MachOUUID.swift`), and the config edit
uses `plutil`. Building the app from source still needs the Command Line Tools.

## Security notes

- The helper runs as root from inside the app bundle, through the standard
  administrator prompt. Anyone who can write to the bundle can run code as root.
  That is acceptable for a beta; ship it signed before wider distribution.
- Release downloads are checked against the `.sha256` published with them. That
  protects against corruption and tampering in transit, not against a compromised
  release.
- Install and restore change the EFI and the system kernel collection. The UUID of the
  framebuffer is checked inside the collection after the write, and the copied kexts
  are compared byte-for-byte with what was staged.
