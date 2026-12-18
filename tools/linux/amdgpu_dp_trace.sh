#!/bin/bash
# amdgpu_dp_trace.sh - record how amdgpu brings a DisplayPort link up.
#
# Run from the Ubuntu live USB, as root, with the USB-C monitor attached:
#     cd "/media/ubuntu/<LABEL>" && sudo bash amdgpu_dp_trace.sh normal
# dp_dump.py must sit beside this script (step 9 imports it for the register
# end state). Output: dp_trace_<label>_<stamp>/ beside this script (or in the
# invoking user's home, or /tmp, if the stick is not writable; reported FAILED).
#
# Steps. Each reports OK, FAILED or INFO; only FAILED counts against the
# verdict. A failed step never stops the rest.
#   1 preflight       tracefs, debugfs, amdgpu loaded, memory note
#   2 trace events    buffer_size_kb (RBG_BUF_KB per cpu, default 32768),
#                     amdgpu_dm:amdgpu_dc_wreg, amdgpu_dm:amdgpu_dc_rreg
#   3 kprobes         DMUB command submit; the 64-byte command is dumped as
#                     8 x u64 from the cmd pointer (x86_64: %si = arg 2)
#   4 drm debug       drm.debug 0x104 (KMS + DP) so DPCD/AUX training reaches dmesg
#   5 operator        unplug, wait, replug, wait; trace_marker stamps each edge
#   6 stop            tracing off, events and kprobes disabled and removed,
#                     drm.debug restored to its old value
#   7 trace           trace.txt, trace_stats.txt (overruns), kprobe hit counts
#   8 dmesg           dmesg.txt, dmub_dmesg.txt, dp_dmesg.txt (DPCD/AUX/training)
#   9 identity        proc_version.txt, uname.txt, firmware_info_*.txt,
#                     dmub_fw_version.txt, regs.txt (register end state)
#  10 summary         summary.txt and the console; RESULT: OK or FAILED
#
# Writes only tracefs/debugfs control files, drm.debug and the output folder.
# Optional env: RBG_UNPLUG_WAIT, RBG_REPLUG_WAIT (seconds, default 15 and 30),
# RBG_BUF_KB (trace buffer per cpu in KB).

set -u
export PATH=/usr/sbin:/usr/bin:/sbin:/bin

LABEL=$(printf '%s' "${1:-run}" | tr -cd 'A-Za-z0-9_-')
[ -n "$LABEL" ] || LABEL=run
UNPLUG_WAIT=${RBG_UNPLUG_WAIT:-15}
REPLUG_WAIT=${RBG_REPLUG_WAIT:-30}
BUF_KB=${RBG_BUF_KB:-32768}
DRM_VALUE=0x104
DRM_PARAM=/sys/module/drm/parameters/debug
DRI_DEBUG=/sys/kernel/debug/dri
HERE=$(cd "$(dirname "$0")" 2>/dev/null && pwd -P) || HERE=$PWD
STAMP=$(date +%Y%m%d-%H%M%S)
NAME="dp_trace_${LABEL}_${STAMP}"

OUT=""
TR=""
TRACE_OK=0
ARCH_OK=0
DRM_OLD=""
ATTACHED=()
NATT=0
RESULTS=()
FAILS=0
STOPPED=0
SAVED=0

# DMUB command submit, as in upstream v6.6 drivers/gpu/drm/amd/display/dmub/src/dmub_srv.c.
# dmub_srv_cmd_queue(dmub, cmd) pushes the 64-byte union dmub_rb_cmd; dmub_rb_push_front
# is the same push one level down, but it is likely inlined there, so expect it NOT ATTACHED.
CMD8="c0=+0(%si):x64 c8=+8(%si):x64 c16=+16(%si):x64 c24=+24(%si):x64 c32=+32(%si):x64 c40=+40(%si):x64 c48=+48(%si):x64 c56=+56(%si):x64"
# name|symbol|fetch args
PROBES=(
  "rbg_cmd_queue|dmub_srv_cmd_queue|$CMD8"
  "rbg_push_front|dmub_rb_push_front|$CMD8"
  "rbg_cmd_execute|dmub_srv_cmd_execute|dmub=%di:x64"
  "rbg_inbox0_cmd|dmub_srv_send_inbox0_cmd|data=%si:x64"
  "rbg_inbox0_ack|dmub_srv_wait_for_inbox0_ack|timeout=%si:x64"
)

log() {
  local line
  line="$(date +%H:%M:%S) $*"
  printf '%s\n' "$line"
  if [ -n "$OUT" ]; then printf '%s\n' "$line" >> "$OUT/run.log"; fi
}

# record STATUS NAME DETAIL
record() {
  RESULTS+=("$1|$2|$3")
  if [ "$1" = FAILED ]; then FAILS=$((FAILS + 1)); fi
  log "[$1] $2: $3"
}

rd() { head -n1 "$1" 2>/dev/null; }
wr() { printf '%s\n' "$2" > "$1" 2>/dev/null; }

# Prints the module that owns a kallsyms symbol (amdgpu preferred), or nothing.
locate() {
  awk -v s="$1" '$3 == s {
      m = $4; gsub(/[][]/, "", m); if (m == "") m = "vmlinux"
      if (m == "amdgpu") a = 1; else if (o == "") o = m
    }
    END { if (a) print "amdgpu"; else if (o != "") print o }' /proc/kallsyms 2>/dev/null
}

make_out() {
  local base cand home
  home=$HOME
  if [ -n "${SUDO_USER:-}" ]; then
    home=$(getent passwd "$SUDO_USER" | cut -d: -f6)
    home=${home:-$HOME}
  fi
  for base in "$HERE" "$home" /tmp; do
    cand="$base/$NAME"
    if mkdir -p "$cand" 2>/dev/null && [ -w "$cand" ]; then
      OUT=$cand
      return 0
    fi
  done
  return 1
}

step_preflight() {
  local cand
  mountpoint -q /sys/kernel/debug || mount -t debugfs nodev /sys/kernel/debug 2>/dev/null
  [ -e /sys/kernel/tracing/trace ] || mount -t tracefs nodev /sys/kernel/tracing 2>/dev/null
  for cand in /sys/kernel/tracing /sys/kernel/debug/tracing; do
    if [ -e "$cand/trace" ]; then TR=$cand; break; fi
  done
  if [ -n "$TR" ]; then
    TRACE_OK=1
    record OK tracefs "$TR"
  else
    record FAILED tracefs "no tracefs (tried /sys/kernel/tracing, /sys/kernel/debug/tracing)"
  fi
  if [ "$(uname -m)" = x86_64 ]; then ARCH_OK=1; fi
  record INFO kernel "$(uname -r) on $(uname -m)"
  if [ -d /sys/module/amdgpu ]; then
    record OK amdgpu "module loaded"
  else
    record FAILED amdgpu "module not loaded (booted with nomodeset or another driver?)"
  fi
  local avail ncpu
  avail=$(awk '/^MemAvailable:/ {print int($2 / 1024)}' /proc/meminfo 2>/dev/null)
  ncpu=$(nproc 2>/dev/null || echo 1)
  record INFO memory "MemAvailable ${avail:-?} MB; trace buffer needs about $((BUF_KB * ncpu / 1024)) MB ($ncpu cpus)"
}

step_events() {
  local ev f
  if [ "$TRACE_OK" != 1 ]; then record FAILED "trace buffer" "no tracefs"; return; fi
  wr "$TR/tracing_on" 0
  wr "$TR/current_tracer" nop
  : > "$TR/trace" 2>/dev/null
  if wr "$TR/buffer_size_kb" "$BUF_KB"; then
    record OK "trace buffer" "requested $BUF_KB KB per cpu, now $(rd "$TR/buffer_size_kb") KB"
  else
    record FAILED "trace buffer" "could not set buffer_size_kb to $BUF_KB"
  fi
  for ev in amdgpu_dc_wreg amdgpu_dc_rreg; do
    f="$TR/events/amdgpu_dm/$ev/enable"
    if [ ! -e "$f" ]; then
      record FAILED "event amdgpu_dm:$ev" "not in this kernel (no $f)"
      continue
    fi
    wr "$f" 1
    if [ "$(rd "$f")" = 1 ]; then
      record OK "event amdgpu_dm:$ev" "enabled"
    else
      record FAILED "event amdgpu_dm:$ev" "enable did not stick"
    fi
  done
}

step_kprobes() {
  local spec name sym fetch mod target err
  if [ "$TRACE_OK" != 1 ]; then record FAILED kprobes "no tracefs"; return; fi
  if [ "$ARCH_OK" != 1 ]; then
    record FAILED kprobes "$(uname -m): fetch args assume x86_64 registers"
    return
  fi
  for spec in "${PROBES[@]}"; do
    IFS='|' read -r name sym fetch <<< "$spec"
    mod=$(locate "$sym")
    if [ -z "$mod" ]; then
      record INFO "kprobe $name" "NOT ATTACHED: $sym not in /proc/kallsyms (inlined, or amdgpu not built with it)"
      continue
    fi
    if [ "$mod" = vmlinux ]; then target=$sym; else target="$mod:$sym"; fi
    printf -- '-:%s\n' "$name" >> "$TR/kprobe_events" 2>/dev/null
    if err=$( { printf 'p:%s %s %s\n' "$name" "$target" "$fetch" >> "$TR/kprobe_events"; } 2>&1 ) \
       && wr "$TR/events/kprobes/$name/enable" 1 \
       && [ "$(rd "$TR/events/kprobes/$name/enable")" = 1 ]; then
      ATTACHED+=("$name")
      NATT=$((NATT + 1))
      record OK "kprobe $name" "ATTACHED on $target"
    else
      record INFO "kprobe $name" "NOT ATTACHED on $target: ${err:-enable did not stick}"
    fi
  done
  if [ "$NATT" -ge 1 ]; then
    record OK kprobes "$NATT of ${#PROBES[@]} attached: ${ATTACHED[*]}"
  else
    record FAILED kprobes "0 of ${#PROBES[@]} attached (see INFO lines)"
  fi
}

step_drm() {
  local got
  if [ ! -w "$DRM_PARAM" ]; then
    record FAILED "drm.debug" "no writable $DRM_PARAM"
    return
  fi
  DRM_OLD=$(rd "$DRM_PARAM")
  wr "$DRM_PARAM" "$DRM_VALUE"
  got=$(rd "$DRM_PARAM")
  if [ -n "$got" ] && [ "$((got))" -eq "$((DRM_VALUE))" ]; then
    record OK "drm.debug" "$DRM_OLD -> $got (0x104 = KMS + DP)"
  else
    record FAILED "drm.debug" "wanted $DRM_VALUE, read back '${got:-nothing}'"
  fi
}

start_trace() {
  if [ "$TRACE_OK" != 1 ]; then record FAILED "trace on" "no tracefs"; return; fi
  if wr "$TR/tracing_on" 1 && [ "$(rd "$TR/tracing_on")" = 1 ]; then
    record OK "trace on" "recording from $(date +%T)"
  else
    record FAILED "trace on" "tracing_on did not take"
  fi
}

mark() {
  log "marker: $1"
  if [ "$TRACE_OK" = 1 ]; then
    printf 'rbg-marker %s %s\n' "$1" "$(date +%T.%N)" > "$TR/trace_marker" 2>/dev/null
  fi
}

wait_secs() {
  local i
  for ((i = $1; i > 0; i--)); do
    printf '\r  waiting %3ds ' "$i"
    sleep 1
  done
  printf '\r  waiting done      \n'
}

ask() {
  printf '\n>>> %s\n>>> ' "$1"
  read -r _ || return 1
  return 0
}

step_operator() {
  if ! ask "UNPLUG the USB-C monitor now. Press Enter once it is unplugged."; then
    record FAILED "operator unplug" "no Enter received (stdin closed?)"
    mark stop
    return
  fi
  mark unplug
  record OK "operator unplug" "Enter at $(date +%T)"
  wait_secs "$UNPLUG_WAIT"
  if ! ask "REPLUG the USB-C monitor now. Press Enter once the picture is back."; then
    record FAILED "operator replug" "no Enter received (stdin closed?)"
    mark stop
    return
  fi
  mark replug
  record OK "operator replug" "Enter at $(date +%T)"
  wait_secs "$REPLUG_WAIT"
  mark stop
}

stop_capture() {
  local ev name
  if [ "$STOPPED" = 1 ]; then return 0; fi
  STOPPED=1
  if [ "$TRACE_OK" = 1 ]; then
    if wr "$TR/tracing_on" 0; then
      record OK "trace off" "tracing_on=0"
    else
      record FAILED "trace off" "could not write tracing_on"
    fi
    for ev in amdgpu_dc_wreg amdgpu_dc_rreg; do
      if [ -e "$TR/events/amdgpu_dm/$ev/enable" ]; then wr "$TR/events/amdgpu_dm/$ev/enable" 0; fi
    done
    for name in ${ATTACHED[@]+"${ATTACHED[@]}"}; do
      wr "$TR/events/kprobes/$name/enable" 0
      printf -- '-:%s\n' "$name" >> "$TR/kprobe_events" 2>/dev/null
    done
  fi
  if [ -n "$DRM_OLD" ]; then
    if wr "$DRM_PARAM" "$DRM_OLD"; then
      record OK "drm.debug" "restored to $DRM_OLD"
    else
      record FAILED "drm.debug" "could not restore $DRM_OLD"
    fi
  fi
}

save_all() {
  local lines n ev name f rc
  if [ "$SAVED" = 1 ]; then return 0; fi
  SAVED=1
  if [ -z "$OUT" ]; then
    record FAILED save "no output folder"
    return 1
  fi

  # (7) trace
  if [ "$TRACE_OK" = 1 ]; then
    cat "$TR/trace" > "$OUT/trace.txt" 2>/dev/null
    lines=$(wc -l < "$OUT/trace.txt" 2>/dev/null)
    if [ "${lines:-0}" -gt 0 ]; then
      record OK "trace.txt" "$lines lines"
    else
      record FAILED "trace.txt" "empty trace buffer"
    fi
    {
      for f in "$TR"/per_cpu/cpu*/stats; do
        [ -e "$f" ] || continue
        echo "== $f"
        cat "$f"
      done
    } > "$OUT/trace_stats.txt" 2>/dev/null
    n=$(awk '/^overrun:/ {s += $2} END {print s + 0}' "$OUT/trace_stats.txt" 2>/dev/null)
    record INFO "trace overruns" "${n:-0} events overwritten (if >0, the start of the buffer is lost; raise RBG_BUF_KB)"
    cat "$TR/kprobe_events" > "$OUT/kprobe_events.txt" 2>/dev/null
    for ev in amdgpu_dc_wreg amdgpu_dc_rreg; do
      n=$(grep -c "$ev:" "$OUT/trace.txt" 2>/dev/null)
      record INFO "hits amdgpu_dm:$ev" "${n:-0} trace lines"
    done
    for name in ${ATTACHED[@]+"${ATTACHED[@]}"}; do
      n=$(grep -c "$name:" "$OUT/trace.txt" 2>/dev/null)
      record INFO "hits $name" "${n:-0} trace lines"
    done
  fi

  # (8) dmesg
  if dmesg > "$OUT/dmesg.txt" 2> "$OUT/dmesg.err"; then
    rm -f "$OUT/dmesg.err"
    record OK dmesg "$(wc -l < "$OUT/dmesg.txt") lines"
    grep -iE 'dmub|dmcub' "$OUT/dmesg.txt" > "$OUT/dmub_dmesg.txt" 2>/dev/null
    grep -iE 'dpcd|aux|training|link.rate|lane' "$OUT/dmesg.txt" > "$OUT/dp_dmesg.txt" 2>/dev/null
    record INFO "dmesg DMUB lines" "$(wc -l < "$OUT/dmub_dmesg.txt") lines; first: $(head -n1 "$OUT/dmub_dmesg.txt" | cut -c1-100)"
    record INFO "dmesg DP lines" "$(wc -l < "$OUT/dp_dmesg.txt") DPCD/AUX/training lines"
  else
    record FAILED dmesg "dmesg failed: $(head -n1 "$OUT/dmesg.err" 2>/dev/null)"
  fi

  # (9) identity, DMUB firmware, register end state
  if cat /proc/version > "$OUT/proc_version.txt" 2>/dev/null && [ -s "$OUT/proc_version.txt" ]; then
    record OK proc_version "$(cut -c1-70 "$OUT/proc_version.txt")"
  else
    record FAILED proc_version "could not read /proc/version"
  fi
  uname -a > "$OUT/uname.txt" 2>/dev/null

  n=0
  for f in "$DRI_DEBUG"/*/amdgpu_firmware_info; do
    [ -e "$f" ] || continue
    n=$((n + 1))
    cp "$f" "$OUT/firmware_info_$(basename "$(dirname "$f")").txt" 2>/dev/null
  done
  grep -ihE 'dmcub|dmub' "$OUT"/firmware_info_*.txt > "$OUT/dmub_fw_version.txt" 2>/dev/null
  if [ -s "$OUT/dmub_fw_version.txt" ]; then
    record OK "DMUB firmware version" "$(head -n1 "$OUT/dmub_fw_version.txt" | cut -c1-100)"
  else
    record FAILED "DMUB firmware version" "no DMCUB/DMUB line in $DRI_DEBUG/*/amdgpu_firmware_info ($n file(s) copied)"
  fi

  if [ -e "$HERE/dp_dump.py" ]; then
    python3 -c 'import sys; sys.dont_write_bytecode = True; sys.path.insert(0, sys.argv[1]); import dp_dump; dp_dump.dump_registers(sys.argv[2])' \
      "$HERE" "$OUT" > "$OUT/regs_stdout.txt" 2>&1
    rc=$?
    n=$(grep -v '^#' "$OUT/regs.txt" 2>/dev/null | grep -c .)
    if [ "${n:-0}" -gt 0 ]; then
      record OK "register end state" "$n registers in regs.txt"
    else
      record FAILED "register end state" "no regs.txt (python rc $rc; see regs_stdout.txt)"
    fi
  else
    record FAILED "register end state" "dp_dump.py is not beside this script; copy it to the stick"
  fi
  return 0
}

summary() {
  local entry st rest name detail verdict text
  text=""
  for entry in ${RESULTS[@]+"${RESULTS[@]}"}; do
    st=${entry%%|*}
    rest=${entry#*|}
    name=${rest%%|*}
    detail=${rest#*|}
    text+=$(printf '%-7s %-24s %s' "$st" "$name" "$detail")$'\n'
  done
  if [ "$FAILS" -eq 0 ]; then verdict=OK; else verdict="FAILED ($FAILS step(s); see FAILED lines)"; fi
  text+="RESULT: $verdict"$'\n'
  text+="folder: ${OUT:-none}"$'\n'
  printf '\n==== summary: %s (label %s) ====\n%s' "$NAME" "$LABEL" "$text"
  if [ -n "$OUT" ]; then printf 'amdgpu_dp_trace %s\n%s' "$NAME" "$text" > "$OUT/summary.txt"; fi
}

finish() {
  stop_capture
  save_all
  summary
}

main() {
  if [ "$(id -u)" -ne 0 ]; then
    echo "[FAILED] preflight: not root. Run: sudo bash $0 $LABEL"
    exit 1
  fi
  if make_out; then
    if [ "$OUT" = "$HERE/$NAME" ]; then
      record OK output "$OUT"
    else
      record FAILED output "stick not writable; saving to $OUT instead"
    fi
  else
    record FAILED output "no writable folder (stick, home or /tmp)"
  fi
  trap 'record INFO interrupt "signal received; stopping and saving"; finish; exit 130' INT TERM

  step_preflight
  step_events
  step_kprobes
  step_drm
  start_trace
  step_operator
  finish

  if [ "$FAILS" -eq 0 ]; then exit 0; fi
  exit 1
}

main
