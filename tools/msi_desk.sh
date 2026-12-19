#!/bin/sh
# 3bnd-bx: after pipe1_up.sh, scan the MSI's own desktop (VRAM +0x08380000,
# 1280x720) as 64KB_R_X. Run from the repo root with sudo active.
sh tools/pipe1_up.sh >/dev/null 2>&1
sudo -n build/out/rbpoke w 0x3b8f 0x84001011 0x3b82 0x21002 0x3b83 0x9b \
  0x3b8d 0x055d0303 0x3ba3 0x4ff 0x3b86 0x02d00500 \
  0x3ba7 0xf4 0x3ba6 0x08380000 0x3b8f 0x1010 2>&1 | grep -E 'REFUS|reply'
sudo -n build/out/rbpoke r 0x3b8f 0x3bc1 | grep value
