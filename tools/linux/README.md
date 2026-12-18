# tools/linux: dp_dump.py
Read-only amdgpu DP reference dump; run on a Linux live USB with the USB-C monitor lit.
Run twice: `sudo python3 dp_dump.py normal` (plug normal), then `sudo python3 dp_dump.py flipped` (flipped plug).
When asked, unplug and replug the monitor, then press Enter once the picture is back.
Output: `dp_dump_LABEL_TIME/` and a `.tar.gz` next to the script (or in your home if read-only).
`python3 dp_dump.py --list` prints the register table without hardware.
