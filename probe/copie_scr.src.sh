#!/bin/ksh
# Autorun for the READ-ONLY probe pack. Runs only dxknob_probe, which reads HmiMain and
# writes DXKNOB.TXT. It writes NOTHING to the car: no coding, no signature, no marker here.
PATH=/bin:/usr/bin:/sbin:/usr/sbin:/opt/bin:/mnt/EFS_RO/opt/bin:/mnt/EFS_RO/bin:/proc/boot
export PATH
umask 022
USB=""
D=${0%/*}
for c in "$D" /fs/usb0 /fs/usb1 /mnt/usb0 /HBpersistence; do
  if [ -f "$c/probe/dxknob_probe" ]; then USB="$c"; break; fi
done
if [ -z "$USB" ]; then exit 0; fi
LOG="$USB/DXKNOB.TXT"
echo "=== dxknob probe pack: USB=$USB ===" >> "$LOG" 2>&1
P=/tmp/dxknob_probe
if cp "$USB/probe/dxknob_probe" "$P" 2>>"$LOG" && chmod 755 "$P" 2>>"$LOG"; then
  # the probe writes DXKNOB.TXT itself via DXKNOB_LOG; keep its stdout off the log to avoid duplicates
  DXKNOB_LOG="$USB" "$P" 40 0x80 </dev/null >/dev/null 2>>"$LOG"
else
  echo "copy of probe failed, nothing run" >> "$LOG" 2>&1
fi
rm -f "$P" 2>/dev/null
sync 2>/dev/null
exit 0
