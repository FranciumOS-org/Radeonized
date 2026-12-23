# Radeonized v2.0 - install notes

Read `RELEASE-v2.0.md` first: what is new, what does not work, and how to try an
external display on another laptop.

| Bundle | UUID | Goes to |
|---|---|---|
| `RembrandtGPU.kext` | `7F23B18B-2019-355A-B14C-38C8199B4F56` | OpenCore `EFI/OC/Kexts`, right after `Lilu.kext` |
| `RBAMDFramebuffer.kext` | `0AD6DE4E-FD26-316B-832D-59664C46C27C` | `/Library/Extensions`, then rebuild the auxiliary kext collection |

Replace **both**. Keep a way to boot without them.

Requires OpenCore with `Lilu.kext` before the plugin, and SIP relaxed enough to
load unsigned kexts (`csr-active-config` 0x0A67 on the reference machine), and
the firmware set to integrated graphics only.

Both binaries ran together on the reference machine (ASUS FA507NU, macOS
26.7.3) with no `-rbgpu*` boot-args: accelerated, Metal 3, internal panel at
144 Hz, external monitor at 100 Hz. The video BIOS is read from the machine's
own ACPI table at boot; none is included.

## Did it work?

    ioreg -rl -c RembrandtGPUPeer     # in RBGPUDiag: armed 1, arm_why 0, vbios_src 3
    kextstat | grep -i rembrandt      # both UUIDs above

A boot that dies within 60 s makes the next boot come up without acceleration.

## If `vbios_src` is not 3

    python3 tools/vbios_plist.py RembrandtGPU.kext VFCT.aml

`VFCT.aml` comes from one boot of a DEBUG OpenCore with SysReport on.

## Turning it off

    sudo nvram rbgpu-arm=0    # acceleration off next boot (undo: nvram -d rbgpu-arm)
    -rbgpustock               # every default off
    -rbgpuoff                 # the plugin does nothing

Recovery and the macOS installer boot without it on their own.

## Licensing

`LICENSE.amdgpu` covers the AMD firmware inside `RembrandtGPU.kext`; see
`THIRD-PARTY.md`.
