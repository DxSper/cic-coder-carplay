BMW CIC HIGH - 0xSper menu: write the CarPlay coding, then install CarPlay
==========================================================================

BEFORE
 - Ignition on (engine running or a battery charger), CIC powered for 2 minutes,
   car stopped, display on the main menu.
 - One stick inserted at a time.

1. INSERT THE STICK. The "0XSPER CODER" menu appears (up to 1 minute).
   The top line should read "TURN TO NAVIGATE  PUSH TO SELECT".
   If it stays on "SEARCHING KNOB", do nothing: nothing will be written. Wait for it to
   close, remove the stick and bring it back to the PC.
2. Turn to "APPLY CODING AND INSTALL CARPLAY", push.
3. Confirmation page: turn one notch right to "YES, WRITE", push.
   DO NOT remove the stick, DO NOT switch off the ignition.
4. "CODING DONE - OK", then the CarPlay install starts on its own (progress bar).
   The CIC RESTARTS BY ITSELF once. Wait.
5. After the restart the menu may return: check the "CAR NOW" column, everything should be
   ON (= the coding stuck). Choose CANCEL, then remove the stick.
6. CarPlay: CD/Multimedia > Apple CarPlay. iPhone on the cable to the USB port, or wireless
   with a Wi-Fi/Bluetooth dongle using the RTL8821CU chip (tested: TP-Link Archer T2UB Nano).

IF THE SCREEN TURNS RED "KEEP IGNITION ON"
   Do not switch off the ignition, leave the stick in, PUSH the knob: the original is restored.

OTHER MESSAGES
   WRITE FAILED - PREVIOUS STATE RESTORED : nothing changed, CarPlay not installed.
   NOT APPLIED / DRY-RUN / ERROR          : nothing was written.
   If the stick is armed, it is for ONE write attempt (CFW/fsprobe_write.marker is deleted after).
   To re-arm, on the PC: recreate an empty file with that name.

GOING BACK (always available from the menu, even with a disarmed stick)
   RESTORE ORIGINAL CODING : restores the original coding. REMOVE CARPLAY : uninstalls CarPlay.

LOGS: CODINGMENU.TXT, DXMENU.TXT, CPLINSTALL.TXT ; coding backups in BACKUP/.
