#!/bin/sh
# hangcap.sh - boot-time capture for a boot that hangs after the login screen.
# Run by launchd (tools/hangcap_install.sh). Output: one directory per run,
# /var/tmp/rbgpu-hangcap/<date-time>-<pid>/, one file per command:
#   once, INFO_AT s:  kexts-loaded.txt (kmutil showloaded, filtered; the whole list is in
#                     kexts-loaded.raw), boot-info.txt (kern.boottime, kern.bootargs), uptime.txt
#   per sample NN:    NN-meta, NN-ps, NN-nvram, NN-ioreg-*, NN-count-*, and NN-dmesg.txt
#                     (last 400 lines of dmesg; the whole buffer is in NN-dmesg.raw)
#   per spin at SECS: spin-<secs>s.txt (spindump report), spin-<secs>s.log, and
#                     dmesg-full-<secs>s.txt (the whole kernel message buffer, same moment)
# Every command is a background job with its own kill timer, and nothing waits on
# any of them: an ioreg blocked in the kernel is SIGKILLed at its own timeout (if the
# kernel lets it die) and never delays the other commands or the loop (rule 16: the
# instrument is a suspect). A timeout is written into that command's file, so an
# absent section is never read as a result (rule 14).
unset DYLD_INSERT_LIBRARIES
OUT=/var/tmp/rbgpu-hangcap
# One directory per run, named by the clock. Never derived from kern.boottime:
# the first version did, its pattern matched "usec = 0" instead of "sec", and
# every boot wrote into the same "0" directory, overwriting the hung boot's dumps.
D=$OUT/$(/bin/date +%Y%m%d-%H%M%S)-$$
/bin/mkdir -p "$D" && /bin/chmod 755 "$OUT" "$D"

CMD_T=12      # kill timer for each sample command (s)
SYNC_T=5      # sync this long after each sample starts (s)
INFO_AT=8     # kext list, boot args and uptime, once: s after start
START=12      # first sample, s after start: as soon as the registry has settled
EVERY=8       # then one sample every EVERY s
NSAMP=30
SPIN_AT="20 45 100 180"  # kernel stack captures (and full dmesg), s after start
SPIN_T=120    # kill timer for each spindump (s)

# alive PID: true while PID is running or blocked. A zombie (exited, not yet reaped by
# this shell) is not alive, so a command that finished never gets a false TIMEOUT.
alive() {
  case "$(/bin/ps -o stat= -p "$1" 2>/dev/null)" in ''|Z*) return 1 ;; esac
  return 0
}

# run SECS FILE POST CMD ARGS...
# CMD runs in the background with stdout and stderr appended to FILE. SECS later its own
# timer SIGKILLs CMD if it is still alive, and says so in FILE. Then POST (a shell string,
# may be empty) derives the final file from FILE. Nothing here waits on CMD.
run() {
  t=$1; file=$2; post=$3; shift 3
  "$@" >> "$file" 2>&1 &
  p=$!
  ( /bin/sleep "$t"
    if alive "$p"; then echo "== TIMEOUT: killed pid $p after ${t}s ==" >> "$file"; /bin/kill -9 "$p" 2>/dev/null; fi
    if [ -n "$post" ]; then eval "$post"; fi ) &
}

# sample NN: every command of one sample, none waited on.
# ps, nvram, dmesg and the counts are filtered from a raw file, not piped from the command,
# so the timer kills the command that can block (a pipe's last stage is not it). A timeout
# line lands at the end of the raw file, so the tail keeps it.
sample() {
  n=$1
  f=$D/$n
  ( /bin/sleep "$SYNC_T"; /bin/sync ) &
  echo "== $(/bin/date +%H:%M:%S) sample $n ==" > "$f-meta.txt"
  run "$CMD_T" "$f-meta.txt" "" /usr/sbin/sysctl -n kern.boottime
  run "$CMD_T" "$f-ps.raw" \
    "/usr/bin/grep -E 'WindowServer|loginwindow|ioreg|^== TIMEOUT' \"$f-ps.raw\" > \"$f-ps.txt\"" \
    /bin/ps -axo pid=,stat=,etime=,command=
  run "$CMD_T" "$f-nvram.raw" \
    "/usr/bin/grep -E '^rbgpu|^== TIMEOUT' \"$f-nvram.raw\" | /usr/bin/cut -c1-600 > \"$f-nvram.txt\"" \
    /usr/sbin/nvram -p
  run "$CMD_T" "$f-dmesg.raw" \
    "/usr/bin/tail -n 400 \"$f-dmesg.raw\" > \"$f-dmesg.txt\"" \
    /sbin/dmesg
  run "$CMD_T" "$f-ioreg-RembrandtGPUPeer.txt" "" /usr/sbin/ioreg -rl -c RembrandtGPUPeer
  run "$CMD_T" "$f-ioreg-RBAMDFramebuffer.txt" "" /usr/sbin/ioreg -rl -c RBAMDFramebuffer
  run "$CMD_T" "$f-ioreg-Navi21.txt" "" /usr/sbin/ioreg -rl -c AMDRadeonX6000_AmdRadeonControllerNavi21
  for c in AMDRadeonX6000_AmdRadeonFramebuffer AmdGpuWrangler IOFramebuffer; do
    run "$CMD_T" "$f-count-$c.raw" \
      "/usr/bin/grep -c '+-o' \"$f-count-$c.raw\" > \"$f-count-$c.txt\"; /usr/bin/grep -q '^== TIMEOUT' \"$f-count-$c.raw\" && echo 'TIMEOUT: count is partial' >> \"$f-count-$c.txt\"" \
      /usr/sbin/ioreg -rc "$c"
  done
}

# kextinfo: once, INFO_AT s after start. The kext list is filtered from a raw file, as the
# samples are; an empty filter is written as such, so an absent match is not read as a result.
kextinfo() {
  run "$CMD_T" "$D/kexts-loaded.raw" \
    "/usr/bin/grep -iE 'rembrandt|radeon|amd|lilu|iographics|^== TIMEOUT' \"$D/kexts-loaded.raw\" > \"$D/kexts-loaded.txt\"; [ -s \"$D/kexts-loaded.txt\" ] || echo 'no matching lines: see kexts-loaded.raw' >> \"$D/kexts-loaded.txt\"" \
    /usr/bin/kmutil showloaded --no-kernel-components
  run "$CMD_T" "$D/boot-info.txt" "" /usr/sbin/sysctl kern.boottime kern.bootargs
  run "$CMD_T" "$D/uptime.txt" "" /usr/bin/uptime
}

# spin SECS: system-wide kernel and user stacks, 3 s, 10 ms interval. -o names the report
# file (spindump has no -file option: its usage and man page give -o path). The sync runs
# when spindump has exited, found by polling, so it is not a wait. The full kernel message
# buffer is taken first, at the same moment, into its own file.
spin() {
  run "$CMD_T" "$D/dmesg-full-$1s.txt" "/bin/sync" /sbin/dmesg
  o=$D/spin-$1s
  /usr/sbin/spindump -noTarget 3 10 -o "$o.txt" > "$o.log" 2>&1 &
  p=$!
  ( /bin/sleep "$SPIN_T"; if alive "$p"; then echo "== TIMEOUT: killed pid $p after ${SPIN_T}s ==" >> "$o.log"; /bin/kill -9 "$p" 2>/dev/null; fi ) &
  ( i=0; while alive "$p" && [ $i -lt $((SPIN_T + 10)) ]; do /bin/sleep 1; i=$((i + 1)); done; /bin/sync ) &
}

for s in $SPIN_AT; do ( /bin/sleep "$s"; spin "$s" ) & done
( /bin/sleep "$INFO_AT"; kextinfo ) &
/bin/sleep "$START"
n=0
while [ $n -lt $NSAMP ]; do
  sample "$(printf '%02d' $n)"
  n=$((n + 1))
  /bin/sleep "$EVERY"
done
# after the loop, a sleep, not a wait. Every spin starts before the loop ends (START + NSAMP
# * EVERY s), and a spin's timers end SPIN_T + 11 s after it starts, so SPIN_T + 11 s covers
# the last spindump, and the last sample's timers (CMD_T) too. Then flush what they wrote.
/bin/sleep $((SPIN_T + 11))
/bin/sync
