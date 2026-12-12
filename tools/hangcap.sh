#!/bin/sh
# hangcap.sh - boot-time capture for a boot that hangs after the login screen.
# Run by launchd (tools/hangcap_install.sh). Every dump is a background job that is
# killed after 12 s, so a wedged ioreg cannot stop the loop (rule 16: the
# instrument is a suspect). Output: /var/tmp/rbgpu-hangcap/<boot sec>/NN.txt
unset DYLD_INSERT_LIBRARIES
OUT=/var/tmp/rbgpu-hangcap
# One directory per run, named by the clock. Never derived from kern.boottime:
# the first version did, its pattern matched "usec = 0" instead of "sec", and
# every boot wrote into the same "0" directory, overwriting the hung boot's dumps.
D=$OUT/$(/bin/date +%Y%m%d-%H%M%S)-$$
/bin/mkdir -p "$D" && /bin/chmod 755 "$OUT" "$D"
dump() {
  f=$D/$1.txt
  {
    echo "== $(/bin/date +%H:%M:%S) sample $1 =="; /usr/sbin/sysctl -n kern.boottime
    /usr/sbin/ioreg -rl -c RembrandtGPUPeer
    echo "== RBAMDFramebuffer =="; /usr/sbin/ioreg -rl -c RBAMDFramebuffer
    echo "== Navi21 controller =="; /usr/sbin/ioreg -rl -c AMDRadeonX6000_AmdRadeonControllerNavi21
    echo "== Apple FB / wrangler counts =="
    for c in AMDRadeonX6000_AmdRadeonFramebuffer AmdGpuWrangler IOFramebuffer; do
      printf '%s ' "$c"; /usr/sbin/ioreg -rc "$c" | /usr/bin/grep -c '+-o'
    done
    echo "== nvram rbgpu =="; /usr/sbin/nvram -p | /usr/bin/grep '^rbgpu' | /usr/bin/cut -c1-600
    echo "== WindowServer / loginwindow =="; /bin/ps -axo pid=,stat=,etime=,command= | /usr/bin/grep -E 'WindowServer|loginwindow' | /usr/bin/grep -v grep
  } > "$f" 2>&1 &
  pid=$!
  ( /bin/sleep 5; /bin/sync ) &
  ( /bin/sleep 12; /bin/kill -9 $pid 2>/dev/null ) &
}
# first sample as soon as the registry has settled, then every 8 s for ~4 minutes; sync after each so a forced
# power-off does not lose them
/bin/sleep 12
n=0
while [ $n -lt 30 ]; do
  dump $(printf '%02d' $n)
  n=$((n+1))
  /bin/sleep 8
done
