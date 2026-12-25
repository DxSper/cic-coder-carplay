#!/bin/ksh
# ============================================================================
# stick-menu v7 : autorun du CIC HIGH (F30), lance a l'insertion USB (CIC allume).
#
# Lance UNIQUEMENT le menu dxmenu. Cet autorun n'execute JAMAIS le writer :
# l'EEPROM n'est ecrite que si, a l'ecran, on choisit APPLY puis YES a la molette
# (et si CFW/fsprobe_write.marker est present). RESTORE ORIGINAL remet l'origine.
# Sans action : le menu se ferme seul, rien n'est ecrit.
# Quand le codage est en place (ecrit et relu, ou deja present), installe ensuite CarPlay
# (FullBashes 2027.1.43, carplay/install.sh), qui redemarre le CIC une seule fois.
# ============================================================================
PATH=/bin:/usr/bin:/sbin:/usr/sbin:/opt/bin:/mnt/EFS_RO/opt/bin:/mnt/EFS_RO/bin:/proc/boot
export PATH
umask 022

USB=""
D=${0%/*}      # le CIC n'a pas dirname
for c in "$D" /fs/usb0 /fs/usb1 /mnt/usb0 /HBpersistence; do
  if [ -f "$c/dx/dxmenu" -a -f "$c/CFW/remotehmi_writer" ]; then USB="$c"; break; fi
done
if [ -z "$USB" ]; then exit 0; fi
export CIC_USB_DIR="$USB"
export DXMENU_LOG="$USB"
export DXMENU_CARPLAY=1
LIBP=/usr/lib:/lib:/lib/dll:/proc/boot

LOG="$USB/CODINGMENU.TXT"
echo "=== stick-menu v7 (menu + CarPlay) : USB=$USB ===" >> "$LOG" 2>&1

M=/tmp/dxmenu
rc=none
rm -f "$M" 2>/dev/null
if cp "$USB/dx/dxmenu" "$M" 2>>"$LOG" && chmod 755 "$M" 2>>"$LOG"; then
  # rc=1 : affichage pas encore pret (CIC en cours de demarrage) -> nouvel essai
  n=0
  while [ $n -lt 12 ]; do
    LD_LIBRARY_PATH="$LIBP" "$M" 300 180 </dev/null >>"$LOG" 2>&1
    rc=$?
    if [ $rc -ne 1 ]; then break; fi
    n=$((n+1)); sleep 5
  done
  echo "menu termine rc=$rc essais=$n" >> "$LOG" 2>&1
else
  echo "COPIE du menu impossible, rien lance" >> "$LOG" 2>&1
fi
rm -f "$M" 2>/dev/null
sync 2>/dev/null
# 10 = codage ecrit et relu, 12 = deja code ; tout autre resultat : CarPlay n'est pas installe
case "$rc" in
10|12) echo "CarPlay : installation" >> "$LOG" 2>&1; ksh "$USB/carplay/install.sh" ;;
14)    echo "CarPlay : retrait" >> "$LOG" 2>&1; ksh "$USB/carplay/remove.sh" ;;
esac
echo "fin autorun" >> "$LOG" 2>&1
sync 2>/dev/null
exit 0
