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
# Diagnostic pour un build/caisse hors liste : rien n'est ecrit, on collecte tout
# ce qui permet d'ajouter le build. Les blocs du coding de la voiture sont deja
# sauvegardes par le writer dans BACKUP/<epoch>/*.car.bin.
collect_logs() {
  mkdir -p "$USB/LOGS" 2>/dev/null
  L="$USB/LOGS/CICINFO.TXT"
  {
    echo "== uname";              uname -a 2>&1
    echo "== df";                 df 2>&1
    echo "== pidin";              pidin 2>&1
    echo "== pidin HmiMain mem";  pidin -p HmiMain mem 2>&1
    echo "== /lib/dll";           ls /lib/dll 2>&1
    echo "== plugins";            ls /mnt/EFS_RO/Hmi/data/ro/Plugins 2>&1
    echo "== eeprom coding";      ls /dev/eeprom/Coding 2>&1
    echo "== stick BACKUP";       ls "$USB/BACKUP" 2>&1
  } > "$L" 2>&1
  cat > "$USB/SEND-LOGS.txt" <<'EOF'
CARPLAY NOT APPLIED - SEND THESE FILES
======================================
This CIC build is not in the supported list yet. Nothing was written to your CIC.

Send these files from the stick (no personal data, only head-unit info + coding):
  LOGS/CICINFO.TXT
  CODINGMENU.TXT
  DXMENU.TXT
  BACKUP/  (the newest folder)

We use them to add your build. Your CIC is unchanged.
EOF
  sync 2>/dev/null
}

# 10 = codage ecrit et relu, 12 = deja code ; 14 = retrait ; sinon : refus/echec
case "$rc" in
10|12) echo "CarPlay : installation" >> "$LOG" 2>&1
       ksh "$USB/carplay/install.sh" || {
         install_rc=$?
         echo "CarPlay : installation incomplete rc=$install_rc" >> "$LOG" 2>&1
         sync 2>/dev/null
         exit 1
       } ;;
14)    echo "CarPlay : retrait" >> "$LOG" 2>&1; ksh "$USB/carplay/remove.sh" ;;
*)     echo "rc=$rc : rien d'ecrit, collecte des logs" >> "$LOG" 2>&1; collect_logs ;;
esac
echo "fin autorun" >> "$LOG" 2>&1
sync 2>/dev/null
exit 0
