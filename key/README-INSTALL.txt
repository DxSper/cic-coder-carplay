BMW CIC HIGH - 0xSper menu: coding and optional phone apps
==========================================================================

BEFORE
 - Experimental: hold off on writing. A corrupt byte can prevent recovery.
 - Ignition on (engine running or a battery charger), CIC powered for 2 minutes,
   car stopped, display on the main menu.
 - One stick inserted at a time.

1. INSERT THE STICK. The "0XSPER CODER" menu appears (up to 1 minute).
   The top line should read "TURN TO NAVIGATE  PUSH TO SELECT".
   If it stays on "SEARCHING KNOB", do nothing: nothing will be written. Wait for it to
   close, remove the stick and bring it back to the PC.
2. "APPLY CODING" opens a confirmation. It does not install CarPlay.
3. Confirmation page: turn one notch right to "YES, WRITE", push.
   DO NOT remove the stick, DO NOT switch off the ignition.
4. "CODING WRITTEN" means immediate read-back only. After normal completion
   remove the stick, switch ignition fully off and back on, then reinsert.
5. Check CAR NOW. If all six settings are on and the checks pass, the menu
   offers INSTALL CARPLAY. Both prompts start on NO. Only choose YES, CYCLE DONE
   after a full ignition cycle. YES, INSTALL starts installation, not coding.
   The menu cannot prove a power cycle. Wait for the installer to finish and
   the CIC to restart before removing the stick.
6. CarPlay: CD/Multimedia > Apple CarPlay. iPhone on the cable to the USB port, or wireless
   with a Wi-Fi/Bluetooth dongle using the RTL8821CU chip (tested: TP-Link Archer T2UB Nano).

OPTIONAL ANDROID AUTO PACKAGE
   INSTALL ANDROID AUTO adds the UI to an already provisioned unit only.
   INSTALL BOTH runs standard CarPlay first and adds that UI second.
   Restart manually after both finish. If step two fails, CarPlay may
   already be installed. See CODINGMENU.TXT, CPLINSTALL.TXT and AAINSTALL.TXT.
   Disconnect one app before starting the other. Do not run both at once.
   Missing options mean the package or its prerequisites are unavailable.

IF THE SCREEN TURNS RED "KEEP IGNITION ON"
   Keep ignition on and leave the stick in. PUSH requests restoration.
   Check the result. A corrupted write can prevent restoration.

OTHER MESSAGES
   WRITE FAILED - PREVIOUS STATE RESTORED : nothing changed, CarPlay not installed.
   STATE UNKNOWN : keep power on and check the log before any further action.
   If the stick is armed, it is for ONE write attempt (CFW/fsprobe_write.marker is deleted after).
   To re-arm, on the PC: recreate an empty file with that name.

GOING BACK
   RESTORE ORIGINAL CODING requires a matching, unambiguous backup.
   REMOVE CARPLAY is separate. Neither requires an APPLY marker.

LOGS: CODINGMENU.TXT, DXMENU.TXT, CPLINSTALL.TXT ; coding backups in BACKUP/.
