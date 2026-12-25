cic-coder-carplay -- prebuilt binaries (SH4 / QNX 6.3, CIC HIGH)

Compiled binaries, so you don't need the QNX toolchain. Built from the public source in this
repo (src/); their SHA256 are in SHA256SUMS -- rebuild with tools/build.sh and compare.

  dxknob_probe      READ-ONLY probe: reports your HmiMain build and whether it's supported.
                    Writes nothing to the car.
  dxmenu            the on-screen menu (driven by the iDrive knob).
  remotehmi_writer  the coding writer. Disarmed by default; writes only your car's own
                    pre-signed coding, refuses on mismatch, backs up and can roll back.

THESE BINARIES ARE NOT A PLUG-AND-PLAY STICK BY THEMSELVES.
To code + install CarPlay you still must add yourself:
  - your car's own pre-signed coding set (Cod_Master_HMI.*.bin, Signature.*.bin)
  - the MFi identity (certificate.p7b, identity.pk8)
Assemble a stick with: python tools/make_key.py --coding ... --mfi ... --out ... --arm
See README.md and TUTORIAL.md.

SAFETY: writing a CIC's EEPROM can brick it. At your own risk, on a car you own.
