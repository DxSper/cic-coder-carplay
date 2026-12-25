cic-coder-carplay -- read-only probe (helps add support for your CIC HIGH build)

WHAT THIS IS
  A READ-ONLY tool. It reads the running HmiMain to report your build version and whether
  your build is already supported. It writes NOTHING to the car. There is no coding, no
  signature, no writer and no arm marker in this pack -- it cannot change anything.

BEFORE
  Ignition on (engine running or a charger), CIC powered for ~2 min, car stopped.

RUN
  1. Copy the contents of this pack to the ROOT of a FAT32 USB stick.
  2. Insert the stick with the CIC on. The probe runs for ~40 s.
  3. If your build is supported, turn the iDrive knob left/right a few clicks, then push it.
  4. Remove the stick and open DXKNOB.TXT on it.

WHAT TO SEND
  Paste DXKNOB.TXT in the discussion thread. It has your HmiMain build string and, if your
  build isn't supported yet, that is what lets a profile be added. No personal data is in it.

SAFETY
  Opens the HmiMain process and its memory READ-ONLY (lseek + read only). It cannot write to
  the EEPROM or alter HmiMain. Source: src/dxknob_probe.c in the repo -- build it yourself and
  compare against SHA256SUMS in this pack.
