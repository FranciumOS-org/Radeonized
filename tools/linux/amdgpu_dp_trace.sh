#!/bin/bash
# amdgpu_dp_trace.sh - record how amdgpu brings a DisplayPort link up.
#
# Run from the Ubuntu live USB, as root, with the USB-C monitor attached:
#     cd "/media/ubuntu/<LABEL>" && sudo bash amdgpu_dp_trace.sh normal
# dp_dump.py must sit beside this script (step 11 imports it for the register
# end state). Output: dp_trace_<label>_<stamp>/ beside this script (or in the
# invoking user's home, or /tmp, if the stick is not writable; reported FAILED).
#
# Steps. Each reports OK, FAILED or INFO; only FAILED counts against the
# verdict. A failed step never stops the rest.
#   1 preflight       tracefs, debugfs, amdgpu loaded, memory note
#   2 trace events    buffer_size_kb (RBG_BUF_KB per cpu, default 32768),
#                     amdgpu_dm:amdgpu_dc_wreg and amdgpu_dc_rreg tracepoints
#                     (kept; they were silent on the first run)
#   3 kprobes         DMUB command submit: the old names (mostly NOT ATTACHED)
#                     and the upstream dc_* names: dc_dmub_srv_cmd_run_list,
#                     dc_wake_and_execute_dmub_cmd, dc_wake_and_execute_dmub_cmd_list.
#                     Each dumps the count and 16 u32 of the first 64-byte cmd.
#                     Register accessors: amdgpu_device_wreg (kprobe) and
#                     amdgpu_device_rreg (kprobe for the register, kretprobe for
#                     the value). reg is a dword offset (byte = reg * 4).
#                     RBG_REG=0 leaves the register probes off.
#   4 function tracer current_tracer=function with set_ftrace_filter limited to
#                     display functions (dcn*, dc_*, dp_*, link_*, dce*, dmub*,
#                     *transmitter*). RBG_FTRACE=0 leaves it off. Restored at stop.
#   5 drm debug       drm.debug 0x104 (KMS + DP) so DPCD/AUX training reaches dmesg
#   6 trace on, then the positive control (RBG_CTRL_WAIT seconds, default 5):
#                     a trace_marker must read back from the trace, and
#                     amdgpu_device_wreg must be hit. The same window gives the
#                     trace rate; if the projected run would overrun the buffer,
#                     the buffer is raised (to at most half of MemAvailable) and,
#                     if still short, the register probes are dropped.
#   7 operator        unplug, wait, replug, wait; trace_marker stamps each edge
#   8 stop            tracing off, events and kprobes disabled and removed,
#                     function tracer reset, drm.debug restored to its old value
#   9 trace           trace.txt, trace_stats.txt (overruns), kprobe_profile.txt
#                     (kernel hit counts), ftrace_top.txt (calls per function),
#                     buffer restored to its old size
#  10 dmesg           dmesg.txt, dmub_dmesg.txt, dp_dmesg.txt (DPCD/AUX/training)
#  11 identity        proc_version.txt, uname.txt, firmware_info_*.txt,
#                     dmub_fw_version.txt, regs.txt (register end state)
#  12 summary         summary.txt and the console; RESULT: OK or FAILED
#
# Signatures (upstream master, checked 2026-12-18):
#   amdgpu_device_rreg(adev, reg, acc_flags)            amdgpu/amdgpu_reg_access.c
#   amdgpu_device_wreg(adev, reg, v, acc_flags)         amdgpu/amdgpu_reg_access.c
#   dc_dmub_srv_cmd_run_list(dc_dmub_srv, count, cmd_list, wait_type)  display/dc/dc_dmub_srv.c
#   dc_wake_and_execute_dmub_cmd(ctx, cmd, wait_type)
#   dc_wake_and_execute_dmub_cmd_list(ctx, count, cmd, wait_type)
#   x86_64 arg registers: %di %si %dx %cx. Kretprobes cannot read entry args.
#
# Writes only tracefs/debugfs control files, drm.debug and the output folder.
# Optional env: RBG_UNPLUG_WAIT, RBG_REPLUG_WAIT (seconds, default 15 and 30),
# RBG_BUF_KB (trace buffer per cpu in KB), RBG_REG (0 = no register probes),
# RBG_FTRACE (0 = no function tracer), RBG_CTRL_WAIT (seconds, default 5).

set -u
export PATH=/usr/sbin:/usr/bin:/sbin:/bin

LABEL=$(printf '%s' "${1:-run}" | tr -cd 'A-Za-z0-9_-')
[ -n "$LABEL" ] || LABEL=run
UNPLUG_WAIT=${RBG_UNPLUG_WAIT:-15}
REPLUG_WAIT=${RBG_REPLUG_WAIT:-30}
BUF_KB=${RBG_BUF_KB:-32768}
REG_WANT=${RBG_REG:-1}
FTRACE_WANT=${RBG_FTRACE:-1}
CTRL_WAIT=${RBG_CTRL_WAIT:-5}
RUN_SECS=$((UNPLUG_WAIT + REPLUG_WAIT + 60))
EVT_BYTES=48                 # rough bytes per ring-buffer entry, for sizing only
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
BUF_OLD=""
ATTACHED=()
NATT=0
REG_PROBES="rbg_wreg rbg_rreg rbg_rreg_ret"
REG_ON=0                     # 1 while the amdgpu_device_wreg probe is attached
FTRACE_ON=0
RESULTS=()
FAILS=0
STOPPED=0
SAVED=0

# 64-byte union dmub_rb_cmd, as 8 x u64 from the cmd pointer (old probes).
CMD8="c0=+0(%si):x64 c8=+8(%si):x64 c16=+16(%si):x64 c24=+24(%si):x64 c32=+32(%si):x64 c40=+40(%si):x64 c48=+48(%si):x64 c56=+56(%si):x64"

# words16 REG: the first 64-byte command as 16 u32 fetch args, read from REG.
words16() {
  local i out=""
  for ((i = 0; i < 64; i += 4)); do out+=" w$i=+$i($1):x32"; done
  printf '%s' "${out# }"
}
W16_SI=$(words16 %si)
W16_DX=$(words16 %dx)

# kind|name|symbol|fetch args
#   p = kprobe, r = kretprobe. Kretprobes cannot read entry registers, so the
#   register read is a kprobe (args) paired with a kretprobe (return value).
PROBES=(
  "p|rbg_cmd_queue|dmub_srv_cmd_queue|$CMD8"
  "p|rbg_push_front|dmub_rb_push_front|$CMD8"
  "p|rbg_cmd_execute|dmub_srv_cmd_execute|dmub=%di:x64"
  "p|rbg_inbox0_cmd|dmub_srv_send_inbox0_cmd|data=%si:x64"
  "p|rbg_inbox0_ack|dmub_srv_wait_for_inbox0_ack|timeout=%si:x64"
  "p|rbg_run_list|dc_dmub_srv_cmd_run_list|dc=%di:x64 count=%si:u32 wait=%cx:u32 $W16_DX"
  "p|rbg_wake_one|dc_wake_and_execute_dmub_cmd|ctx=%di:x64 wait=%dx:u32 $W16_SI"
  "p|rbg_wake_list|dc_wake_and_execute_dmub_cmd_list|ctx=%di:x64 count=%si:u32 wait=%cx:u32 $W16_DX"
  "p|rbg_wreg|amdgpu_device_wreg|reg=%si:x32 v=%dx:x32 acc=%cx:x32"
  "p|rbg_rreg|amdgpu_device_rreg|reg=%si:x32 acc=%dx:x32"
  'r|rbg_rreg_ret|amdgpu_device_rreg|ret=$retval:x32'
)

# Function tracer scope (display code) and the few names to keep out of it.
FTRACE_FILTERS=('dcn*' 'dc_*' 'dp_*' 'link_*' 'dce*' 'dmub*' '*transmitter*')
FTRACE_NOTRACE=('link_path_walk' '*_rreg*' '*_wreg*')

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

# profile_hits FILE NAME: kernel hit count of one kprobe (kprobe_profile lines
# are "name nhit nmissed"). Prints 0 when the file or the probe is missing.
profile_hits() {
  awk -v n="$2" '$1 == n { print $2; f = 1; exit } END { if (!f) print 0 }' "$1" 2>/dev/null || echo 0
}

# written_total: events written since the last reset, from the trace header.
written_total() {
  head -n 8 "$TR/trace" 2>/dev/null | sed -n 's/.*entries-written: *[0-9]*\/\([0-9]*\).*/\1/p' | head -n1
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
  BUF_OLD=$(rd "$TR/buffer_size_kb" | awk '{print $1}')
  if wr "$TR/buffer_size_kb" "$BUF_KB"; then
    record OK "trace buffer" "requested $BUF_KB KB per cpu, now $(rd "$TR/buffer_size_kb" | awk '{print $1}') KB (was ${BUF_OLD:-?})"
  else
    record FAILED "trace buffer" "could not set buffer_size_kb to $BUF_KB"
  fi
  for ev in amdgpu_dc_wreg amdgpu_dc_rreg; do
    if [ "$REG_WANT" = 0 ]; then
      record INFO "event amdgpu_dm:$ev" "off (RBG_REG=0)"
      continue
    fi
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
  local spec kind name sym fetch mod target err n
  if [ "$TRACE_OK" != 1 ]; then record FAILED kprobes "no tracefs"; return; fi
  if [ "$ARCH_OK" != 1 ]; then
    record FAILED kprobes "$(uname -m): fetch args assume x86_64 registers"
    return
  fi
  for spec in "${PROBES[@]}"; do
    IFS='|' read -r kind name sym fetch <<< "$spec"
    case " $REG_PROBES " in
      *" $name "*)
        if [ "$REG_WANT" = 0 ]; then
          record INFO "kprobe $name" "off (RBG_REG=0)"
          continue
        fi
        ;;
    esac
    mod=$(locate "$sym")
    if [ -z "$mod" ]; then
      record INFO "kprobe $name" "NOT ATTACHED: $sym not in /proc/kallsyms (inlined, static, or amdgpu not built with it)"
      continue
    fi
    if [ "$mod" = vmlinux ]; then target=$sym; else target="$mod:$sym"; fi
    printf -- '-:%s\n' "$name" >> "$TR/kprobe_events" 2>/dev/null
    if err=$( { printf '%s:%s %s %s\n' "$kind" "$name" "$target" "$fetch" >> "$TR/kprobe_events"; } 2>&1 ) \
       && wr "$TR/events/kprobes/$name/enable" 1 \
       && [ "$(rd "$TR/events/kprobes/$name/enable")" = 1 ]; then
      ATTACHED+=("$name")
      NATT=$((NATT + 1))
      if [ "$name" = rbg_wreg ]; then REG_ON=1; fi
      record OK "kprobe $name" "ATTACHED on $target ($kind)"
    else
      record INFO "kprobe $name" "NOT ATTACHED on $target: ${err:-enable did not stick}"
    fi
  done
  n=${#PROBES[@]}
  if [ "$NATT" -ge 1 ]; then
    record OK kprobes "$NATT of $n attached: ${ATTACHED[*]}"
  else
    record FAILED kprobes "0 of $n attached (see INFO lines)"
  fi
}

# Display-function function tracer. Patterns that match nothing are reported.
step_ftrace() {
  local pat avail n bad badn
  FTRACE_ON=0
  if [ "$TRACE_OK" != 1 ]; then record FAILED "function tracer" "no tracefs"; return; fi
  if [ "$FTRACE_WANT" = 0 ]; then record INFO "function tracer" "off (RBG_FTRACE=0)"; return; fi
  avail=$(cat "$TR/available_tracers" 2>/dev/null)
  case " $avail " in
    *" function "*) ;;
    *) record FAILED "function tracer" "not in available_tracers (${avail:-none})"; return ;;
  esac
  wr "$TR/tracing_on" 0
  : > "$TR/set_ftrace_filter" 2>/dev/null
  : > "$TR/set_ftrace_notrace" 2>/dev/null
  bad=""
  for pat in "${FTRACE_FILTERS[@]}"; do
    printf '%s\n' "$pat" >> "$TR/set_ftrace_filter" 2>/dev/null || bad+=" $pat"
  done
  badn=""
  for pat in "${FTRACE_NOTRACE[@]}"; do
    printf '%s\n' "$pat" >> "$TR/set_ftrace_notrace" 2>/dev/null || badn+=" $pat"
  done
  n=$(wc -l < "$TR/set_ftrace_filter" 2>/dev/null)
  n=${n:-0}
  if [ "$n" -eq 0 ]; then
    record FAILED "function filter" "no function matched (rejected:${bad:- none})"
    return
  fi
  record OK "function filter" "$n entries; rejected:${bad:- none}; notrace rejected:${badn:- none}"
  if wr "$TR/current_tracer" function && [ "$(rd "$TR/current_tracer")" = function ]; then
    FTRACE_ON=1
    record OK "function tracer" "current_tracer=function"
  else
    record FAILED "function tracer" "current_tracer did not take function"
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

# Stream events out while recording: reading "trace" afterwards returned only
# the first 464346 of 3319813 entries.
STREAM_PID=""
STREAM_FILE=/tmp/rbg_trace_stream.$$
start_stream() {
  [ "$TRACE_OK" = 1 ] || return 0
  cat "$TR/trace_pipe" > "$STREAM_FILE" 2>/dev/null &
  STREAM_PID=$!
}

start_trace() {
  if [ "$TRACE_OK" != 1 ]; then record FAILED "trace on" "no tracefs"; return; fi
  if wr "$TR/tracing_on" 1 && [ "$(rd "$TR/tracing_on")" = 1 ]; then
    record OK "trace on" "recording from $(date +%T)"
  else
    record FAILED "trace on" "tracing_on did not take"
  fi
}

# Positive controls, run right after tracing starts.
#  a) the trace path: a marker written now must read back from the trace file
#     (the first run recorded 0 entries, with no marker)
#  b) the wreg probe: amdgpu_device_wreg must be hit during the window
#  c) the rate of the same window sizes the buffer and, if needed, drops the
#     register probes
drop_reg_probes() {
  local name ev
  for name in $REG_PROBES; do
    if [ -e "$TR/events/kprobes/$name/enable" ]; then wr "$TR/events/kprobes/$name/enable" 0; fi
  done
  for ev in amdgpu_dc_wreg amdgpu_dc_rreg; do
    if [ -e "$TR/events/amdgpu_dm/$ev/enable" ]; then wr "$TR/events/amdgpu_dm/$ev/enable" 0; fi
  done
  REG_ON=0
}

step_control() {
  local n w0 w1 t0 el wh rh rate ncpu cur cap need avail_kb maxkb want
  if [ "$TRACE_OK" != 1 ]; then record FAILED "positive control" "no tracefs"; return; fi

  printf 'rbg-marker control %s\n' "$(date +%T.%N)" > "$TR/trace_marker" 2>/dev/null
  n=$(grep -c 'rbg-marker control' "$TR/trace" 2>/dev/null)
  if [ "${n:-0}" -ge 1 ]; then
    record OK "trace path" "marker read back from the trace (tracing_on=$(rd "$TR/tracing_on"))"
  else
    record FAILED "trace path" "marker not in the trace (tracing_on=$(rd "$TR/tracing_on")): the buffer is not recording"
  fi

  w0=$(written_total)
  w0=${w0:-0}
  t0=$(date +%s.%N)
  el=0
  while awk -v e="$el" -v w="$CTRL_WAIT" 'BEGIN { exit !(e < w) }'; do
    sleep 0.2
    el=$(awk -v a="$t0" -v b="$(date +%s.%N)" 'BEGIN { printf "%.1f", b - a }')
  done
  w1=$(written_total)
  w1=${w1:-0}
  wh=$(profile_hits "$TR/kprobe_profile" rbg_wreg)
  rh=$(profile_hits "$TR/kprobe_profile" rbg_rreg)
  wh=${wh:-0}
  rh=${rh:-0}

  if [ "$REG_WANT" = 0 ]; then
    record INFO "positive control" "wreg check skipped (RBG_REG=0)"
  elif [ "$REG_ON" != 1 ]; then
    record FAILED "positive control" "rbg_wreg not attached (see kprobe lines); no register check"
  elif [ "$wh" -gt 0 ]; then
    record OK "positive control" "amdgpu_device_wreg hit $wh times in ${el}s (rbg_rreg $rh)"
  else
    record FAILED "positive control" "amdgpu_device_wreg not hit in ${el}s (rbg_rreg $rh): attached, but no MMIO write in the window"
  fi

  rate=$(awk -v a="$w0" -v b="$w1" -v e="$el" 'BEGIN { if (e > 0) printf "%d", (b - a) / e; else print 0 }')
  record INFO "trace rate" "$rate events/s over ${el}s, all enabled tracers"

  ncpu=$(nproc 2>/dev/null || echo 1)
  need=$(awk -v r="$rate" -v s="$RUN_SECS" 'BEGIN { printf "%d", r * s }')
  cur=$(rd "$TR/buffer_size_kb" | awk '{print $1}')
  cur=${cur:-0}
  cap=$(awk -v kb="$cur" -v c="$ncpu" -v b="$EVT_BYTES" 'BEGIN { printf "%d", kb * 1024 * c / b }')
  record INFO "trace capacity" "$cap events ($cur KB x $ncpu cpus); projected $need events for a ${RUN_SECS}s run"

  if [ "$need" -gt "$cap" ]; then
    avail_kb=$(awk '/^MemAvailable:/ { print $2 }' /proc/meminfo 2>/dev/null)
    avail_kb=${avail_kb:-0}
    maxkb=$(awk -v a="$avail_kb" -v c="$ncpu" 'BEGIN { printf "%d", a / 2 / c }')
    want=$(awk -v need="$need" -v c="$ncpu" -v b="$EVT_BYTES" 'BEGIN { printf "%d", need * b / c / 1024 * 1.25 }')
    if [ "$want" -gt "$maxkb" ]; then want=$maxkb; fi
    if [ "$want" -gt "$cur" ] && wr "$TR/buffer_size_kb" "$want"; then
      cur=$(rd "$TR/buffer_size_kb" | awk '{print $1}')
      cap=$(awk -v kb="$cur" -v c="$ncpu" -v b="$EVT_BYTES" 'BEGIN { printf "%d", kb * 1024 * c / b }')
      record OK "trace buffer raised" "$cur KB per cpu, capacity $cap events (cap $maxkb KB; the control events were cleared)"
    else
      record INFO "trace buffer raised" "not raised (want $want KB, cap $maxkb KB, now $cur KB)"
    fi
  fi
  if [ "$need" -gt "$cap" ]; then
    if [ "$REG_ON" = 1 ] || [ "$REG_WANT" = 1 ]; then
      drop_reg_probes
      record INFO "register probes dropped" "projected $need > capacity $cap; rbg_wreg, rbg_rreg, rbg_rreg_ret, amdgpu_dc_wreg/rreg disabled (rate measured with them on)"
    else
      record INFO "buffer overrun risk" "projected $need > capacity $cap with register probes off; expect overruns"
    fi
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
  printf '\n*** SAVING. Do NOT press Ctrl-C. Wait for "RESULT:" (a minute or two). ***\n\n'
  # Snapshot the kernel hit counts before the probes are removed.
  if [ -n "$OUT" ] && [ "$TRACE_OK" = 1 ]; then
    cat "$TR/kprobe_profile" > "$OUT/kprobe_profile.txt" 2>/dev/null
  fi
  if [ "$TRACE_OK" = 1 ]; then
    if wr "$TR/tracing_on" 0; then
      record OK "trace off" "tracing_on=0"
    else
      record FAILED "trace off" "could not write tracing_on"
    fi
    # Save first: changing current_tracer below empties the ring buffer.
    if [ -n "$OUT" ]; then
      if [ -n "$STREAM_PID" ]; then
        sleep 3
        kill "$STREAM_PID" 2>/dev/null
        wait "$STREAM_PID" 2>/dev/null
        cp "$STREAM_FILE" "$OUT/trace.txt" 2>/dev/null && rm -f "$STREAM_FILE"
      else
        cat "$TR/trace" > "$OUT/trace.txt" 2>/dev/null
      fi
      cat "$TR"/per_cpu/cpu*/stats > "$OUT/trace_stats.txt" 2>/dev/null
    fi
    for ev in amdgpu_dc_wreg amdgpu_dc_rreg; do
      if [ -e "$TR/events/amdgpu_dm/$ev/enable" ]; then wr "$TR/events/amdgpu_dm/$ev/enable" 0; fi
    done
    for name in ${ATTACHED[@]+"${ATTACHED[@]}"}; do
      wr "$TR/events/kprobes/$name/enable" 0
      printf -- '-:%s\n' "$name" >> "$TR/kprobe_events" 2>/dev/null
    done
    if [ "$FTRACE_ON" = 1 ]; then
      wr "$TR/current_tracer" nop
      : > "$TR/set_ftrace_filter" 2>/dev/null
      : > "$TR/set_ftrace_notrace" 2>/dev/null
      if [ "$(rd "$TR/current_tracer")" = nop ]; then
        record OK "function tracer" "restored to nop, filters cleared"
      else
        record FAILED "function tracer" "could not restore nop"
      fi
      FTRACE_ON=0
    fi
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
  local lines n ev name f rc h calls distinct top cur
  if [ "$SAVED" = 1 ]; then return 0; fi
  SAVED=1
  if [ -z "$OUT" ]; then
    record FAILED save "no output folder"
    return 1
  fi

  # (9) trace
  if [ "$TRACE_OK" = 1 ]; then
    lines=$(wc -l < "$OUT/trace.txt" 2>/dev/null)
    if [ "${lines:-0}" -gt 0 ]; then
      record OK "trace.txt" "$lines lines"
    else
      record FAILED "trace.txt" "empty trace buffer"
    fi
    n=$(awk '/^overrun:/ {s += $2} END {print s + 0}' "$OUT/trace_stats.txt" 2>/dev/null)
    record INFO "trace overruns" "${n:-0} events overwritten (if >0, the start of the buffer is lost; raise RBG_BUF_KB)"
    cat "$TR/kprobe_events" > "$OUT/kprobe_events.txt" 2>/dev/null
    for ev in amdgpu_dc_wreg amdgpu_dc_rreg; do
      n=$(grep -c "$ev:" "$OUT/trace.txt" 2>/dev/null)
      record INFO "hits amdgpu_dm:$ev" "${n:-0} trace lines"
    done
    for name in ${ATTACHED[@]+"${ATTACHED[@]}"}; do
      n=$(grep -c "$name:" "$OUT/trace.txt" 2>/dev/null)
      h=$(profile_hits "$OUT/kprobe_profile.txt" "$name")
      record INFO "hits $name" "${h:-0} kernel count, ${n:-0} trace lines"
    done

    calls=$(grep -c ': [^ ]* <-' "$OUT/trace.txt" 2>/dev/null)
    sed -n 's/.*: \([^ ]*\) <-.*/\1/p' "$OUT/trace.txt" | sort | uniq -c | sort -rn > "$OUT/ftrace_top.txt" 2>/dev/null
    distinct=$(wc -l < "$OUT/ftrace_top.txt" 2>/dev/null)
    top=$(head -n 5 "$OUT/ftrace_top.txt" 2>/dev/null | awk '{ printf "%s%s(%s)", (NR > 1 ? ", " : ""), $2, $1 }')
    record INFO "function calls" "${calls:-0} calls, ${distinct:-0} distinct${top:+; top: $top}"

    if [ -n "$BUF_OLD" ]; then
      cur=$(rd "$TR/buffer_size_kb" | awk '{print $1}')
      if [ "${cur:-}" != "$BUF_OLD" ] && wr "$TR/buffer_size_kb" "$BUF_OLD"; then
        record INFO "trace buffer restored" "$BUF_OLD KB per cpu (was ${cur:-?})"
      fi
    fi
  fi

  # (10) dmesg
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

  # (11) identity, DMUB firmware, register end state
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
  step_ftrace
  step_drm
  start_trace
  step_control
  start_stream
  step_operator
  finish

  if [ "$FAILS" -eq 0 ]; then exit 0; fi
  exit 1
}

main
