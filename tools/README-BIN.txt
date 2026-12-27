cic-coder-carplay -- prebuilt binaries (SH4 / QNX 6.3, CIC HIGH)

Compiled binaries, so you don't need the QNX toolchain. Built from the public source in this
repo (src/); their SHA256 are in SHA256SUMS -- rebuild with tools/build.sh and compare.

  dxknob_probe      READ-ONLY probe: reports your HmiMain build and whether it's supported.
                    Writes nothing to the car.
  dxmenu            the on-screen menu (driven by the iDrive knob).
  remotehmi_writer  the coding writer. APPLY edits six settings in the block read
                    from the CIC, preserving unrelated settings.

THESE BINARIES ARE NOT A PLUG-AND-PLAY STICK BY THEMSELVES.
The stick template includes the menu and installer. No car-specific coding files
are required. Arming makes APPLY eligible; only YES on the knob confirms it.
See the release guide in README.md and the build notes in CONTRIBUTING.md.

SAFETY: writing a CIC's EEPROM can brick it. At your own risk, on a car you own.
