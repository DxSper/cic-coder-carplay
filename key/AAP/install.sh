#!/bin/ksh
# Optional UI plugin only. Never provision a head unit, change its DSP,
# replace a plugin or remove another application's files.
set -u
umask 022
USB=${CIC_USB_DIR:-}
[ -n "$USB" ] || exit 80
PAY="$USB/AAP"
DIR=/mnt/hbdebug/aap
PLUG=/mnt/EFS_RO/Hmi/data/ro/Plugins
TARGET="$PLUG/AAP"

ready() {
  [ -d "$PLUG" ] && [ ! -e "$TARGET" ] && [ ! -L "$TARGET" ] || return 1
  for item in AAPlugin.so AAPlugin.xml AAPlugin.manifest libcicaa.so cicaalive dspload aapsplash; do
    [ -f "$PAY/$item" ] && [ -s "$PAY/$item" ] || return 1
  done
  for item in hu.crt hu.key dvd_dm642_aa.bin; do
    [ -f "$DIR/$item" ] && [ -s "$DIR/$item" ] || return 1
  done
  # Only offer the UI for the exact runtime already provisioned on disk.
  for item in libcicaa.so cicaalive dspload; do
    cmp "$PAY/$item" "$DIR/$item" >/dev/null 2>&1 || return 1
  done
  return 0
}

ready || exit 81
case "${1:-}" in
  --check) exit 0 ;;
  --install-ui) ;;
  *) exit 80 ;;
esac

exec >> "$USB/AAINSTALL.TXT" 2>&1 || exit 82
stage="$PLUG/.AAP-new-$$"
restore_ro() {
  sync
  mount -ur /mnt/EFS_RO || { echo "ERROR: read-only remount failed"; exit 86; }
}
mount -uw /mnt/EFS_RO || exit 83
trap 'restore_ro' EXIT
trap 'exit 85' HUP INT TERM
mkdir "$stage" || exit 84
for item in AAPlugin.so AAPlugin.xml AAPlugin.manifest; do
  cp "$PAY/$item" "$stage/$item" &&
    chmod 555 "$stage/$item" &&
    cmp "$PAY/$item" "$stage/$item" || exit 84
done
sync
[ ! -e "$TARGET" ] && [ ! -L "$TARGET" ] && mv "$stage" "$TARGET" || exit 84
for item in AAPlugin.so AAPlugin.xml AAPlugin.manifest; do
  cmp "$PAY/$item" "$TARGET/$item" || exit 85
done
echo "AAPlugin files verified. Restart manually. Phone connection not tested."
exit 0
