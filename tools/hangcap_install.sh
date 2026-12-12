#!/bin/sh
# sudo tools/hangcap_install.sh [uninstall]
# Installs/removes a LaunchDaemon that runs tools/hangcap.sh at every boot.
# No DYLD_INSERT_LIBRARIES in its environment (rule 21).
[ "$(id -u)" = 0 ] || { echo "run with sudo"; exit 1; }
SRC=$(cd "$(dirname "$0")" && pwd)/hangcap.sh
DST=/usr/local/libexec/rbgpu-hangcap.sh
PL=/Library/LaunchDaemons/com.rembrandtgpu.hangcap.plist
if [ "$1" = uninstall ]; then
  /bin/launchctl bootout system "$PL" 2>/dev/null
  /bin/rm -f "$PL" "$DST"; echo "removed"; exit 0
fi
/bin/mkdir -p /usr/local/libexec
/bin/cp "$SRC" "$DST" && /bin/chmod 755 "$DST" && /usr/sbin/chown root:wheel "$DST"
/bin/cat > "$PL" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>Label</key><string>com.rembrandtgpu.hangcap</string>
  <key>ProgramArguments</key><array><string>$DST</string></array>
  <key>RunAtLoad</key><true/>
  <key>StandardErrorPath</key><string>/var/tmp/rbgpu-hangcap.err</string>
</dict></plist>
PLIST
/usr/sbin/chown root:wheel "$PL"; /bin/chmod 644 "$PL"
/bin/launchctl bootout system "$PL" 2>/dev/null
/bin/launchctl bootstrap system "$PL" && echo "installed: captures to /var/tmp/rbgpu-hangcap/<date-time>-<pid>/NN-<name>.txt at every boot"
