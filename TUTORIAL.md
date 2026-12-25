# Tutorial — CarPlay on a BMW CIC HIGH (F30 reference flow)

End-to-end: build the stick on a PC, then code + install CarPlay from the car's iDrive menu.
This is the exact flow verified on an F30 (HmiMain `B1107-501-1123S`).

> A failed EEPROM write can brick the CIC. Do this at your own risk, and only on a car you own.

## What you need

- A FAT32 USB stick.
- **Your car's own coding set**, pre-signed for your car:
  `Cod_Master_HMI.orig.bin` / `.mod.bin` (120 bytes), `Signature.orig.bin` / `.mod.bin` (132 bytes).
  These are specific to one car. This repo does **not** generate or sign them, and you must never
  use another car's set.
- An **MFi identity** (`certificate.p7b`, `identity.pk8`). Without it CarPlay installs but won't connect.
- The QNX 6.3.2 SH4 toolchain + two libraries from your own CIC, to build the binaries (see README).

## 1. Build the binaries

```sh
CIC_LIBS=/path/to/your/cic/libs tools/build.sh
```

Produces `out/dxmenu` and `out/remotehmi_writer`. Drop them where `make_key.py` expects them, or
build straight into the template.

## 2. Make the stick

```sh
python tools/make_key.py --coding CODING_DIR --mfi MFI_DIR --out OUT_DIR --arm
```

- `--arm` allows exactly **one** write attempt. Leave it off first if you only want to see the
  menu without any possibility of a write.
- Copy everything in `OUT_DIR` to the **root** of the FAT32 stick.

## 3. In the car

Full steps are in `key/README-INSTALL.txt`. Short version:

1. Ignition on (engine running or charger), CIC on for ~2 min, car stopped, main menu showing.
2. Insert the stick. The **0XSPER CODER** menu appears. Top line must read
   `TURN TO NAVIGATE  PUSH TO SELECT`. If it stays on `SEARCHING KNOB`, your HmiMain build isn't
   mapped — nothing is written; remove the stick.
3. Turn to **APPLY CODING AND INSTALL CARPLAY**, push. Confirm **YES, WRITE**.
4. `CODING DONE - OK`, then CarPlay installs and the CIC restarts once. Don't pull the stick or
   cut the ignition.
5. CarPlay: CD/Multimedia > Apple CarPlay. iPhone by cable, or wireless with an RTL8821CU dongle.

## If something goes wrong

- Red `KEEP IGNITION ON`: leave the stick in, keep ignition on, **push the knob** — the original
  coding is restored.
- `WRITE FAILED - PREVIOUS STATE RESTORED` / `NOT APPLIED` / `DRY-RUN`: nothing changed.
- `RESTORE ORIGINAL CODING` in the menu reverts the coding at any time, even from a disarmed stick.

## Logs to share if you report a problem

On the stick after a run: `CODINGMENU.TXT`, `DXMENU.TXT`, `CPLINSTALL.TXT`. They contain your
HmiMain version and what the writer did — no personal data. Paste them in the discussion thread.
