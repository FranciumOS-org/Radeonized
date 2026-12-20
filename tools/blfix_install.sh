#!/bin/sh
# 3bnd-em: one restart of corebrightnessd after boot, so the Displays slider reads the real
# panel level (at boot the daemon starts before RBAMDFramebuffer publishes it and caches 100%).
# Run: sudo tools/blfix_install.sh        Remove: sudo tools/blfix_install.sh remove
set -e
L=/Library/LaunchDaemons/org.radeonized.blfix.plist
if [ "$1" = remove ]; then
  launchctl bootout system "$L" 2>/dev/null || true
  rm -f "$L" /usr/local/libexec/rbgpu-blfix.sh; echo removed; exit 0
fi
mkdir -p /usr/local/libexec
cat > /usr/local/libexec/rbgpu-blfix.sh <<'EOS'
#!/bin/sh
# wait up to 120 s for the backlight parameters, then restart the daemon once
i=0
while [ $i -lt 60 ]; do
  /usr/sbin/ioreg -l -w0 -c RBAMDFramebuffer 2>/dev/null | grep -q '"usable-linear-brightness"' && break
  i=$((i+1)); sleep 2
done
sleep 20
/usr/bin/killall corebrightnessd 2>/dev/null
exit 0
EOS
chmod 755 /usr/local/libexec/rbgpu-blfix.sh
cat > "$L" <<'EOP'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>Label</key><string>org.radeonized.blfix</string>
<key>ProgramArguments</key><array><string>/usr/local/libexec/rbgpu-blfix.sh</string></array>
<key>RunAtLoad</key><true/>
</dict></plist>
EOP
chown root:wheel "$L"; chmod 644 "$L"
launchctl bootout system "$L" 2>/dev/null || true
launchctl bootstrap system "$L" && echo installed
