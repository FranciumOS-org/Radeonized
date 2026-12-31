# Radeonized v2.0.2

Fixes for two ways other Rembrandt laptops ended up without a usable desktop.

## Fixed

- **2560×1600 panels stuck on the boot picture** (#16). The screen kept showing
  the last boot frame while only the pointer moved.
- **No Metal on some slow cold boots** (#20). The accelerator was started after
  20 seconds even if Apple's firmware library was not ready; it now waits up to
  2 minutes.
- **A restart or shut down within 3 minutes of logging in** no longer makes the
  next boot start unaccelerated. If the screen is broken and you want the next
  boot unaccelerated, hold the power button instead.
- `rbgpuvblhz=` was ignored; it now applies.

## Added, not yet confirmed

- **OpenGL fix for Sequoia 15.8.5** (#11). Built from Apple's driver, not yet
  booted on any Sequoia machine.
- **1440p on an external monitor**, only with `-rbgpu1440` in boot-args. Never
  run on a 1440p screen. Remove it if the monitor stays black.

## Update

Replace **both** kexts; see `README-INSTALL.md`. Everything in
[v2.0.1](RELEASE-v2.0.1.md) and [v2.0](RELEASE-v2.0.md) still applies.
