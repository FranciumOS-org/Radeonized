# Radeonized v2.0

Metal 3 acceleration for the Radeon 680M on macOS, and most of what was broken
around it in v0.1.1.

## New

- **Much faster graphics on AMD installs.** The usual "Fix PAT" CPU patch leaves
  write-combined memory uncached; the driver now repairs that at boot. No config
  edit. On the reference machine, Minecraft went from 32 to 72 FPS looking down
  and from 5 to 35 FPS facing a distant mountain.
- **External display over USB-C** (ASUS FA507NU only): its own desktop, up to
  100 Hz at 1080p, hot-plug both ways.
- **Hardware mouse cursor** on the laptop panel and the external display.
- **OpenGL works**, including Minecraft and Steam with GPU rendering.

## Fixed

- Laptop refresh rate is read from your panel instead of assuming the reference
  board's 144 Hz.
- "About This Mac" shows a GPU name and video memory size read from your chip,
  not the reference board's "680M" and 4 GB.
- GPU restarts caused by blank holes in command buffers once write-combining
  was on.
- Black, noisy lines on the laptop screen during boot.
- Scrambled Steam splash screen.

## Security hardening

Three review passes over the driver:

- The runtime tuning controls now require administrator rights.
- Kernel addresses and raw kernel memory are no longer readable by every user
  through the I/O Registry.
- Out-of-bounds reads, integer overflows and race conditions fixed.
- Dropped private kernel imports that could have stopped the driver loading.

Known and unchanged: to fix rendering bugs, the driver patches Apple's graphics
libraries in the memory of apps as they run, which weakens code signing for
those apps.

## Not working yet

- **Sleep.** There is no real sleep (S0ix). Sleep turns off the external monitor
  and leaves the laptop panel lit on a frozen picture.
- External display on laptops other than the FA507NU.
- HDMI audio.
- DRM video in Safari (issue #14).
- Scaled HiDPI tiers (issue #13).

## How much was tested

One machine: ASUS FA507NU, Ryzen 7 7735HS, macOS 26.7.3, 1080p panel. The speed
fix and the restart fix act on macOS 26 only; other versions are left as they
were.

## Turning things off

Add the boot-arg and restart:

| boot-arg | turns off |
|---|---|
| `-rbgpunopatwc` | the speed fix |
| `-rbgpunoibwb` | the restart fix (also turns the speed fix off) |
| `-rbgpunofbcursor` | the laptop's hardware cursor |
| `-rbgpunocurnow` | the external pointer fix |
| `-rbgpunohpd` | hot-plug |
| `-rbgpunoboard` | everything specific to the FA507NU |
| `-rbgpuoff` | the whole driver |
