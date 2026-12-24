# Radeonized v2.0.1

A small update to v2.0 for other Rembrandt laptops.

## Changed

- **External display is on by default** on every Rembrandt laptop, not just the
  ASUS FA507NU. `-rbgpuextdisp` is no longer needed. Turn it off with
  `-rbgpunoextdisp`.
- **Radeon 660M is named correctly** (v2.0 showed it as a 680M).

## What to expect from the external display

- Plug in **one** USB-C / DisplayPort monitor before powering on. HDMI ports
  wired directly to the laptop are not supported.
- **720p or 1080p only**, up to 100 Hz. 1440p and higher are not supported yet.
- Seen working on two laptops. It is still experimental: keep a USB stick that
  boots OpenCore without the driver.
- **Mini PCs and other machines without a built-in screen are untested.** If one
  stops booting properly, add `-rbgpunoextdisp` or `-rbgpunoboard`.

If it does not work, please send the output of
`ioreg -rl -c RembrandtGPUPeer | tr ',' '\n' | grep port_`.

## Not working yet

- Unplugging the external display is usually noticed, but on some boots it is
  not until you restart.
- Waking from display sleep can occasionally leave the external monitor dark.
  Sleep and wake the displays again, or replug it.
- Sleep (S0ix). Sleep turns off the external monitor and leaves the laptop panel
  lit on a frozen picture.
- Hardware video encode and decode, so FaceTime screen sharing sends a black
  picture.
- HDMI audio, DRM video in Safari (issue #14), in-between HiDPI scaling (issue
  #13).

## How much was tested

The driver is measured on one machine: ASUS FA507NU, Ryzen 7 7735HS, macOS
26.7.3. macOS 26.7.5's drivers are identical in every function and byte pattern
the driver uses; it has not been booted there.

Everything else is as in v2.0.

## Turning things off

| boot-arg | turns off |
|---|---|
| `-rbgpunoextdisp` | the external display on laptops other than the FA507NU |
| `-rbgpunopatwc` | the speed fix |
| `-rbgpunoibwb` | the restart fix (also turns the speed fix off) |
| `-rbgpunofbcursor` | the laptop's hardware cursor |
| `-rbgpunocurnow` | the external pointer fix |
| `-rbgpunohpd` | hot-plug |
| `-rbgpunoboard` | the whole board-specific set, including the external display |
| `-rbgpuoff` | the whole driver |
