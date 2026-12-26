# Tutorial — CarPlay on a BMW CIC HIGH

End-to-end: build the stick on a PC, then code + install CarPlay from the car's iDrive menu.
See [Safety](README.md#safety) for the coding checks and current packaging limitations.

> A failed EEPROM write can brick the CIC. Do this at your own risk, and only on a car you own.

## What you need

- A FAT32 USB stick.
- No vehicle coding files. APPLY reads the CIC and preserves settings outside the six target fields.
- The template includes an experimental MFi identity not issued to us. Missing prerequisites
  can block APPLY before installation.
- The QNX 6.3.2 SH4 toolchain + two libraries from your own CIC, to build the binaries (see README).

## 1. Build the binaries

```sh
CIC_LIBS=/path/to/your/cic/libs tools/build.sh
```

With both libraries available, the build copies `out/dxmenu` and `out/remotehmi_writer`
into the USB template and verifies both copies. No manual copying is needed.

## 2. Make the stick

```sh
python tools/make_key.py --out OUT_DIR --arm
```

- `--arm` makes APPLY eligible for one coding attempt. It is not consent. The
  confirmation defaults to NO; only **YES, WRITE** on the knob confirms APPLY.
- Copy everything in `OUT_DIR` to the **root** of the FAT32 stick.

## 3. In the car

Full steps are in `key/README-INSTALL.txt`. Short version:

1. Ignition on (engine running or charger), CIC on for ~2 min, car stopped, main menu showing.
2. Insert the stick. The **0XSPER CODER** menu appears. Top line must read
   `TURN TO NAVIGATE  PUSH TO SELECT`. `SEARCHING KNOB` means the controller has
   not yet been detected. It does not identify the cause.
3. Turn to **APPLY CODING AND INSTALL CARPLAY**, push. Confirm **YES, WRITE**.
4. `CODING DONE - OK`, then CarPlay installs and the CIC restarts once. Don't pull the stick or
   cut the ignition.
5. CarPlay: CD/Multimedia > Apple CarPlay. iPhone by cable, or wireless with an RTL8821CU dongle.

## If something goes wrong

- Red `KEEP IGNITION ON`: leave the stick in, keep ignition on. A push requests
  recovery. Check the result; recovery can fail.
- `WRITE FAILED - PREVIOUS STATE RESTORED` / `NOT APPLIED` / `DRY-RUN`: nothing changed.
- `RESTORE ORIGINAL CODING` does not need the APPLY marker. It requires a matching,
  unambiguous backup and its own confirmation.

## Logs to share if you report a problem

On the stick after a run: `CODINGMENU.TXT`, `DXMENU.TXT`, `CPLINSTALL.TXT`. They contain your
HmiMain version and what the writer did. Redact identifiers before sharing excerpts.
