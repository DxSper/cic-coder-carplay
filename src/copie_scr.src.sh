#!/bin/ksh
# ============================================================================
# stick-menu v9 : autorun du CIC HIGH, lance a l'insertion USB (CIC allume).
#
# Lance UNIQUEMENT le menu dxmenu. Cet autorun n'execute JAMAIS le writer :
# l'EEPROM n'est ecrite que si, a l'ecran, on choisit APPLY puis YES a la molette
# (et si CFW/fsprobe_write.marker est present). RESTORE ORIGINAL remet l'origine.
# Sans action : le menu se ferme seul, rien n'est ecrit.
# Le codage ne lance jamais l'installation. Seul INSTALL CARPLAY confirme le fait.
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
export DXMENU_DIRECT_INSTALL=1
LIBP=/usr/lib:/lib:/lib/dll:/proc/boot

LOG="$USB/CODINGMENU.TXT"
# A failed redirection prevents ksh from starting the menu at all.
if ! echo "=== stick-menu v9 (coding / install) : USB=$USB ===" >> "$LOG" 2>/dev/null; then
  LOG=/dev/null
fi

# Optional, separately prepared AA package. Never run the standalone
# copie_scr.sh: it owns the whole stick and can remove unrelated settings.
aa_ready() {
  [ -s "$USB/AAP/AAPlugin.so" ] && [ -s "$USB/AAP/install.sh" ] &&
    ksh "$USB/AAP/install.sh" --check
}
DXMENU_ANDROID_AUTO=0
if aa_ready; then DXMENU_ANDROID_AUTO=1; fi
export DXMENU_ANDROID_AUTO
DXMENU_BOTH=0
if [ "$DXMENU_ANDROID_AUTO" = 1 ] && [ -f "$USB/carplay/install.sh" ] && [ -s "$USB/carplay/install.sh" ]; then
  DXMENU_BOTH=1
fi
export DXMENU_BOTH
export CIC_DEFER_REBOOT=0

# The optional HUD build shares a runtime between both choices. Do not
# confuse the standard stick's arrows preference with a HUD-capable build.
hud_ready() {
  [ -s "$USB/HUD/hudview.on" ] && [ -s "$USB/HUD/arrows.on" ] || return 1
  [ -f "$USB/CPL/libcicplay.so" ] || return 1
  # CIC ksh has ls but no wc or stat. This is a layout check, not integrity.
  set -- $(ls -ln "$USB/CPL/libcicplay.so" 2>/dev/null)
  case "${5:-}" in
    2552364) [ "$(cat "$USB/HUD/hudview.on")" = "8 7 8 160" ] ;;
    2588188)
      # Only the offline harness opts in. A normal insertion must not
      # advertise this unvalidated build, even with both switches present.
      [ "${CIC_BENCH_HUD:-0}" = 1 ] &&
        [ "$(cat "$USB/HUD/hudview.on")" = 0 ] &&
        [ "$(cat "$USB/HUD/arrows.on")" = 1 ] ;;
    *) return 1 ;;
  esac
}
DXMENU_HUD=0
if hud_ready; then DXMENU_HUD=1; fi
if [ "${CIC_BENCH_HUD:-0}" = 1 ]; then
  # Probe only: never launch a menu, installer or writer from this check.
  echo "HUD bench: detected=$DXMENU_HUD" >> "$LOG"
  [ "$DXMENU_HUD" = 1 ] || exit 1
  exit 0
fi
export DXMENU_HUD

M=/tmp/dxmenu
rc=none
rm -f "$M" 2>/dev/null
trap 'rm -f "$M" 2>/dev/null' EXIT
if cp "$USB/dx/dxmenu" "$M" 2>>"$LOG" && chmod 755 "$M" 2>>"$LOG"; then
  # Never summarize an earlier insertion. Keep support output optional.
  fresh_log=0
  if [ -s "$USB/dx/support.sh" ] && rm -f /tmp/DXMENU.LOG "$USB/DXSUPPORT.TXT" 2>/dev/null; then
    fresh_log=1
  fi
  # rc=1 : affichage pas encore pret (CIC en cours de demarrage) -> nouvel essai
  n=0
  while [ $n -lt 12 ]; do
    LD_LIBRARY_PATH="$LIBP" "$M" 300 180 </dev/null >>"$LOG" 2>&1
    rc=$?
    if [ $rc -ne 1 ]; then break; fi
    n=$((n+1)); sleep 5
  done
  echo "menu termine rc=$rc essais=$n" >> "$LOG" 2>&1
  if [ "$fresh_log" = 1 ] && [ -s /tmp/DXMENU.LOG ]; then
    if summary=$(ksh "$USB/dx/support.sh" /tmp/DXMENU.LOG 2>/dev/null); then
      echo "$summary" > "$USB/DXSUPPORT.TXT" 2>/dev/null
      # Explicit opt-in, after the menu has closed. Never alter its exit code.
      case "$rc:$summary" in
        '0:unknown_cafd=015_015_015 '*)
          if [ -f "$USB/NATIVE.ON" ] &&
             native=$(ksh "$USB/dx/support.sh" --native-hmi 2>/dev/null); then
            echo "$native" >> "$USB/DXSUPPORT.TXT" 2>/dev/null
          fi ;;
      esac
    fi
  fi
else
  echo "COPIE du menu impossible, rien lance" >> "$LOG" 2>&1
fi
sync 2>/dev/null

# The result must remain visible even if the USB log is no longer writable.
# Never retry an installer or reopen the interactive menu from this path.
show_status() {
  LD_LIBRARY_PATH="$LIBP" "$M" --status "$1" </dev/null >/dev/null 2>&1
}
app_error() {
  echo "$2" >> "$LOG" 2>/dev/null
  show_status "$1"
  sync 2>/dev/null
  exit 1
}
run_app() {
  [ -f "$1" ] && [ -s "$1" ] || app_error not-started "Missing script: $1"
  ksh "$@" || {
    app_rc=$?
    case "$app_rc" in
      80|81|82|83|84|85|86) app_error failed "$1 failed rc=$app_rc" ;;
      *) app_error unknown "$1 result unknown rc=$app_rc" ;;
    esac
  }
}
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
CIC MENU - TROUBLESHOOTING
Check CODINGMENU.TXT and DXMENU.TXT locally for the exact result.
For support, share only the release version and relevant error lines.
Remove VINs, serial numbers, personal paths and device identifiers first.
Keep BACKUP, MFI and full diagnostic logs private.
EOF
  sync 2>/dev/null
}

# Codes du menu, distincts des codes du writer. 15 est une alarme, jamais une installation.
case "$rc" in
0)     echo "Menu closed. No installation." >> "$LOG" ;;
10)    echo "Coding read back. Persistence not verified. No installation." >> "$LOG" ;;
11)    echo "Original coding restored. No installation." >> "$LOG" ;;
12)    echo "Already coded. No installation." >> "$LOG" ;;
15)    echo "INCOHERENT - KEEP IGNITION ON. No installation." >> "$LOG"
       sync 2>/dev/null
       exit 1 ;;
16|18|19) CIC_CPL_MODE=default
       if [ "$rc" = 19 ]; then
         [ "$DXMENU_BOTH" = 1 ] && aa_ready || app_error not-started "Both: Android Auto unavailable"
         export CIC_DEFER_REBOOT=1
       fi
       if [ "$DXMENU_HUD" = 1 ]; then
         hud_ready || app_error not-started "HUD package changed"
         CIC_CPL_MODE=standard
       fi
       if [ "$rc" = 18 ]; then
         [ "$DXMENU_HUD" = 1 ] || app_error not-started "HUD unavailable"
         CIC_CPL_MODE=hud
       fi
       export CIC_CPL_MODE
       echo "CarPlay : installation mode=$CIC_CPL_MODE" >> "$LOG" 2>&1
       run_app "$USB/carplay/install.sh"
       if [ "$rc" = 19 ]; then
         echo "Both: CarPlay finished; Android Auto UI pending" >> "$LOG"
         aa_ready || app_error failed "Partial installation: CarPlay finished, Android Auto unavailable"
         run_app "$USB/AAP/install.sh" --install-ui
         echo "Both: files copied; manual restart required" >> "$LOG"
         show_status aa-installed
       fi ;;
17)    if [ "$DXMENU_ANDROID_AUTO" != 1 ] || ! aa_ready; then
         app_error not-started "Android Auto: package or provisioning unavailable"
       fi
       echo "Android Auto: installation requested" >> "$LOG"
       run_app "$USB/AAP/install.sh" --install-ui
       show_status aa-installed ;;
14)    echo "CarPlay : retrait" >> "$LOG" 2>&1
       run_app "$USB/carplay/remove.sh" ;;
*)     echo "Menu rc=$rc. No installation. See diagnostics." >> "$LOG" 2>&1
       collect_logs
       exit 1 ;;
esac
echo "fin autorun" >> "$LOG" 2>&1
sync 2>/dev/null
exit 0
