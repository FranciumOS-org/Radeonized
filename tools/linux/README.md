# tools/linux: dp_dump.py
Read-only amdgpu DP reference dump; run on a Linux live USB with the USB-C monitor lit.
Run twice: `sudo python3 dp_dump.py normal` (plug normal), then `sudo python3 dp_dump.py flipped` (flipped plug).
When asked, unplug and replug the monitor, then press Enter once the picture is back.
Output: `dp_dump_LABEL_TIME/` and a `.tar.gz` next to the script (or in your home if read-only).
`python3 dp_dump.py --list` prints the register table without hardware.

## amdgpu_dp_trace.sh: how amdgpu brings the link up
Root bash on the Ubuntu live USB, monitor attached: `cd "/media/ubuntu/<LABEL>" && sudo bash amdgpu_dp_trace.sh normal`.
Records tracefs `amdgpu_dm` DC register events, kprobes on `amdgpu_device_wreg`/`rreg` (kretprobe for the read value) and on the DMUB submit path (`dc_dmub_srv_cmd_run_list`, `dc_wake_and_execute_dmub_cmd[_list]`, 16 u32 of the command), a display-scoped function tracer, drm.debug 0x104, a positive control (marker and wreg hits in the first 5 s), and one unplug/replug prompt. `RBG_REG=0`, `RBG_FTRACE=0` and `RBG_CTRL_WAIT=N` adjust it. Keep `dp_dump.py` beside it on the stick (register end state). Output: `dp_trace_LABEL_STAMP/` beside the script; `summary.txt` gives OK/FAILED per step.
